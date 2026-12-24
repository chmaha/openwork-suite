#include "Drift.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace openwork::reverb
{
namespace
{
constexpr std::array<double, 2> spreadMs { 23, 41 };
constexpr double shortestMs = 47, longestMs = 139;
constexpr std::array<int, 11> residues { 0, 1, -1, 1, 1, 1, -1, -1, -1, 1, -1 };

constexpr auto matrix = []
{
    std::array<std::array<float, Drift::strands>, Drift::strands> m {};
    for (size_t r = 0; r < Drift::strands; ++r)
        for (size_t c = 0; c < Drift::strands; ++c)
        {
            const int v = r == 0 ? 1 : c == 0 ? -1 : r == c ? 1 : residues[(c + 11 - r) % 11];
            m[r][c] = (float) v * 0.28867513459481287f;
        }
    return m;
}();
}

OPENWORK_WIDE void Drift::mix (Rows& rows, int count)
{
    const Rows from = rows;
    for (size_t r = 0; r < strands; ++r)
    {
        std::array<float, chunk> sum {};
        for (size_t c = 0; c < strands; ++c)
            for (int n = 0; n < count; ++n) sum[(size_t) n] += matrix[r][c] * from[c][(size_t) n];
        rows[r] = sum;
    }
}

// Delays

void Drift::Bank::prepare (int extra)
{
    size = 64;
    while (size < *std::max_element (delay.begin(), delay.end()) + extra + 2 * chunk) size *= 2;
    for (auto& d : data) d.assign ((size_t) size, 0);
    at = 0;
}

void Drift::Bank::write (const Rows& rows, int count)
{
    for (size_t i = 0; i < strands; ++i)
        for (int n = 0; n < count; ++n) data[i][(size_t) ((at + n) & (size - 1))] = rows[i][(size_t) n];
}

void Drift::Bank::read (Rows& rows, int count) const
{
    for (size_t i = 0; i < strands; ++i)
        for (int n = 0; n < count; ++n) rows[i][(size_t) n] = data[i][(size_t) ((at + n - delay[i]) & (size - 1))];
}

void Drift::Bank::drift (Rows& rows, const std::array<float, strands>& from, const std::array<float, strands>& move, int count) const
{
    for (size_t i = 0; i < strands; ++i)
        for (int n = 0; n < count; ++n)
        {
            const float away = from[i] + move[i] * (float) (n + 1), whole = std::floor (away), t = away - whole;
            const int first = at + n - delay[i] - (int) whole;
            const auto x = [&] (int k) { return data[i][(size_t) ((first - k) & (size - 1))]; };
            rows[i][(size_t) n] = between (x (-1), x (0), x (1), x (2), t);
        }
}

// Setting up

void Drift::prepare (double r, uint64_t seed)
{
    rate = r;
    Random random { seed };
    for (size_t s = 0; s < 2; ++s)
    {
        const auto u = stratified<strands> (random);
        for (size_t i = 0; i < strands; ++i) spread[s].delay[i] = std::max (1, (int) std::lround (u[i] * spreadMs[s] * 0.001 * rate));
        spread[s].prepare (0);
    }
    const auto u = stratified<strands> (random);
    for (size_t i = 0; i < strands; ++i)
    {
        int d = (int) std::lround (shortestMs * std::pow (longestMs / shortestMs, u[i]) * 0.001 * rate);
        while (! prime (d)) ++d;
        loop.delay[i] = d;
    }
    loop.prepare ((int) (0.01 * rate));
    for (size_t i = 0; i < strands; ++i)
    {
        in[i] = 0.408248f * random.sign();
        outLeft[i] = random.sign();
        outRight[i] = outLeft[i] * (i % 2 == 0 ? 1.0f : -1.0f);
    }
    wander.prepare (random, 0.45, 1.1);
    rotor.wander.prepare (random, 0.6, 1.3);
    twist.prepare (random);
    reset();
}

void Drift::wipe (size_t strand)
{
    for (auto& b : spread) std::fill (b.data[strand].begin(), b.data[strand].end(), 0.0f);
    std::fill (loop.data[strand].begin(), loop.data[strand].end(), 0.0f);
    if (strand > 0) return;
    filter.reset();
    rotor.reset();
    twist.reset();
    held = heldMove = 0;
    still = 1;
    offset = {};
    move = {};
}

void Drift::reset() { for (size_t i = 0; i < strands; ++i) wipe (i); }

void Drift::absorb (const Decay& decay, double middle, bool now)
{
    passed = 0;
    for (size_t i = 0; i < strands; ++i)
    {
        filter.aim (decay, i, loop.delay[i]);
        passed += std::pow (10, -6 * loop.delay[i] / (middle * rate)) / strands;
        for (size_t s = 0; s < 2; ++s) fade[s][i] = (float) std::pow (10, -3 * spread[s].delay[i] / (middle * rate));
    }
    filter.begin (now);
}

void Drift::balance (const Balance& b, bool now)
{
    for (size_t t = 0; t < 2; ++t) blend[t].aim (b.spread[t], now);
    near.aim (b.near, now);
    level.aim (b.level, now);
    own.aim (b.own, now);
    cross.aim (b.cross, now);
}

// Sound

void Drift::step (double depth, double turns, bool frozen, double freely)
{
    twist.step (frozen ? freely : 0, rate);
    filter.step();
    rotor.step (std::min (0.5, 40 * depth), turns);
    still += ((frozen ? 0.0f : 1.0f) - still) * (float) (1 - std::exp (-chunk / (0.25 * rate)));
    if (still < 1e-4f) still = 0;
    for (size_t i = 0; i < strands; ++i)
    {
        move[i] = ((float) (wander.next (i, turns) * depth * rate) * still - offset[i]) / chunk;
    }
    for (auto& b : blend) b.step();
    for (auto* v : { &near, &level, &own, &cross }) v->step();
    held = std::clamp (held, 0.0f, 1.0f);
    heldMove = (std::clamp (held + (frozen ? 1.0f : -1.0f) * (float) (chunk / (0.04 * rate)), 0.0f, 1.0f) - held) / chunk;
}

void Drift::process (const float* left, const float* right, float* toLeft, float* toRight, int count)
{
    Rows feed, round, sent;
    std::array<float, chunk> hold;
    const bool holding = held > 0 || heldMove > 0;
    for (int n = 0; n < count; ++n)
    {
        const auto t = (size_t) n;
        own.now += own.move;
        cross.now += cross.move;
        held += heldMove;
        hold[t] = held;
        const float open = holding ? 1 - held : 1, l = (left[n] * own.now + right[n] * cross.now) * open, r = (right[n] * own.now + left[n] * cross.now) * open;
        for (size_t i = 0; i < strands; ++i) feed[i][t] = in[i] * (i % 2 == 0 ? l : r);
    }
    for (size_t s = 0; s < 2; ++s)
    {
        if (s == 1) mix (feed, count);
        spread[s].write (feed, count);
        spread[s].read (feed, count);
        spread[s].at = (spread[s].at + count) & (spread[s].size - 1);
        for (size_t i = 0; i < strands; ++i)
            for (int n = 0; n < count; ++n)
            {
                const auto t = (size_t) n;
                feed[i][t] *= fade[s][i];
                sent[i][t] = (s == 0 ? 0 : sent[i][t]) + (blend[s].now + blend[s].move * (float) (n + 1)) * feed[i][t];
            }
        blend[s].now += blend[s].move * (float) count;
    }
    mix (sent, count);

    loop.drift (round, offset, move, count);
    for (size_t i = 0; i < strands; ++i) offset[i] += move[i] * (float) count;
    const Rows kept = round;
    filter.process (round, count);
    if (holding)
        for (size_t i = 0; i < strands; ++i)
            for (int n = 0; n < count; ++n) round[i][(size_t) n] += hold[(size_t) n] * (kept[i][(size_t) n] - round[i][(size_t) n]);
    if (twist.busy()) twist.turn (round, count);
    rotor.turn (round, count);

    const float loud = (float) std::sqrt (passed + near.now * near.now * (1 - passed));
    for (int n = 0; n < count; ++n)
    {
        const auto t = (size_t) n;
        near.now += near.move;
        level.now += level.move;
        const float later = holding ? 1 + hold[t] * (loud - 1) : 1;
        float l = 0, r = 0;
        for (size_t i = 0; i < strands; ++i)
        {
            const float v = near.now * sent[i][t] + later * round[i][t];
            l += outLeft[i] * v;
            r += outRight[i] * v;
        }
        toLeft[n] = level.now * l;
        toRight[n] = level.now * r;
    }
    mix (round, count);
    for (size_t i = 0; i < strands; ++i)
        for (int n = 0; n < count; ++n) round[i][(size_t) n] += sent[i][(size_t) n];
    loop.write (round, count);
    loop.at = (loop.at + count) & (loop.size - 1);
}
}
