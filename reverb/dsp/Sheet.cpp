#include "Sheet.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace openwork::reverb
{
namespace
{
constexpr std::array<double, Sheet::strands> lengthsMs { 3.1, 4.3, 7.9, 11.3, 21.7, 29.3, 137, 149, 61, 83, 113, 97 };
constexpr std::array<double, 2> metres { 0.42, 0.48 }, turnsPerSecond { 0.61, 0.83 };
constexpr double stiffness = 0.77, lowest = 90;
constexpr size_t first = 4, one = 6, second = 8, two = 10;
}

// Bending waves: high notes travel faster

void Sheet::Bend::prepare (double rate, double length)
{
    pole.clear();
    const double reach = length / (2 * std::sqrt (stiffness)) * rate;
    double total = 0;
    for (double hz = lowest; hz < rate * 0.45; hz *= 1.01)
    {
        const double w = 2 * std::numbers::pi * hz / rate;
        total += reach / std::sqrt (2 * std::numbers::pi * hz) * w * 0.01 / std::numbers::pi;
        while ((double) pole.size() + 0.5 < total) pole.push_back ((float) ((1 - std::tan (w / 2)) / (1 + std::tan (w / 2))));
    }
    state.assign (pole.size(), 0);
}

void Sheet::Bend::process (std::array<float, chunk>& x, int count)
{
    for (size_t i = 0; i < pole.size(); ++i)
    {
        const float p = pole[i];
        float s = state[i];
        for (int n = 0; n < count; ++n)
        {
            const float v = x[(size_t) n], y = s - p * v;
            s = v + p * y;
            x[(size_t) n] = y;
        }
        state[i] = s;
    }
}

// Delays

void Sheet::Line::prepare (double samples, int extra)
{
    delay = std::max (chunk + 1, (int) std::lround (samples));
    while (! prime (delay)) ++delay;
    size = 64;
    while (size < delay + extra + 2 * chunk) size *= 2;
    data.assign ((size_t) size, 0);
    at = 0;
}

float Sheet::Line::pass (float x, float g, float heard)
{
    const float y = heard - g * x;
    push (x + g * y);
    return y;
}

// Setting up

void Sheet::prepare (double r, int place)
{
    rate = r;
    Random odd { (uint64_t) place * 6007 };
    const auto near = [&] { return place > 0 ? 0.94 + 0.12 * odd.uniform() : 1.0; };
    for (size_t c = 0; c < 2; ++c) bend[c].prepare (rate, metres[c] * near());
    for (size_t i = 0; i < strands; ++i) all[i].prepare (lengthsMs[i] * near() * 0.001 * rate, (int) (0.003 * rate) + 4);
    constexpr std::array<double, 7> places { 0.055, 0.67, 0.71, 0.53, 0.43, 0.13, 0.33 };
    constexpr std::array<size_t, 7> lines { one, one, second, two, one, second, two };
    for (size_t c = 0; c < 2; ++c)
        for (size_t i = 0; i < 7; ++i) tap[7 * c + i] = std::max (1, (int) (places[i] * all[lines[i] + (i < 4 ? 1 - c : c)].delay));
    Random random { 60913 + 100003 * (uint64_t) place };
    twist.prepare (random);
    slow = (float) (1 - std::exp (-2 * std::numbers::pi * 8000 / rate));
    reset();
}

void Sheet::wipe (size_t strand)
{
    std::fill (all[strand].data.begin(), all[strand].data.end(), 0.0f);
    if (strand > 0) return;
    filter.reset();
    twist.reset();
    dull = {};
    for (auto& b : bend) std::fill (b.state.begin(), b.state.end(), 0.0f);
    held = heldMove = 0;
    still = 1;
    phase = {};
    offset = {};
    move = {};
}

void Sheet::reset() { for (size_t i = 0; i < strands; ++i) wipe (i); }

void Sheet::absorb (const Decay& decay, double middle, bool now)
{
    for (size_t i = 0; i < 4; ++i) fade[i] = (float) std::pow (10, -3 * all[i].delay / (middle * rate));
    for (size_t i = 0; i < 8; ++i) filter.aim (decay, i, all[first + i].delay);
    filter.begin (now);
}

void Sheet::balance (const Balance& b, bool now)
{
    near.aim (b.near, now);
    early.aim (b.spread[0], now);
    level.aim (b.level, now);
    own.aim (b.own, now);
    cross.aim (b.cross, now);
    air.aim (b.air, now);
}

// Sound

void Sheet::step (double depth, double speed, bool frozen, double freely)
{
    twist.step (frozen ? freely : 0, rate);
    filter.step();
    still += ((frozen ? 0.0f : 1.0f) - still) * (float) (1 - std::exp (-chunk / (0.25 * rate)));
    if (still < 1e-4f) still = 0;
    for (size_t c = 0; c < 2; ++c)
    {
        phase[c] += turnsPerSecond[c] * speed * chunk / rate;
        phase[c] -= std::floor (phase[c]);
        move[c] = ((float) (depth * rate * std::sin (2 * std::numbers::pi * phase[c])) * still - offset[c]) / chunk;
    }
    for (auto* v : { &near, &early, &level, &own, &cross, &air }) v->step();
    held = std::clamp (held, 0.0f, 1.0f);
    heldMove = (std::clamp (held + (frozen ? 1.0f : -1.0f) * (float) (chunk / (0.04 * rate)), 0.0f, 1.0f) - held) / chunk;
}

void Sheet::process (const float* left, const float* right, float* toLeft, float* toRight, int count)
{
    std::array<std::array<float, chunk>, 2> in;
    std::array<std::array<float, chunk>, 8> ends;
    const bool holding = held > 0 || heldMove > 0;
    for (int n = 0; n < count; ++n)
    {
        const auto t = (size_t) n;
        own.now += own.move;
        cross.now += cross.move;
        in[0][t] = left[n] * own.now + right[n] * cross.now;
        in[1][t] = right[n] * own.now + left[n] * cross.now;
        for (size_t c = 0; c < 2; ++c)
        {
            const auto& moving = all[first + c];
            const float away = offset[c] + move[c] * (float) (n + 1), whole = std::floor (away);
            const int k = moving.delay + (int) whole - n;
            ends[c][t] = between (moving.back (k - 1), moving.back (k), moving.back (k + 1), moving.back (k + 2), away - whole);
        }
        for (size_t i = 2; i < 8; ++i) ends[i][t] = all[first + i].back (all[first + i].delay - n);
    }
    for (size_t c = 0; c < 2; ++c)
    {
        bend[c].process (in[c], count);
        offset[c] += move[c] * (float) count;
    }
    const auto kept = ends;
    filter.process (ends, count);

    if (holding)
        for (size_t i = 0; i < 8; ++i)
            for (int n = 0; n < count; ++n) ends[i][(size_t) n] += (held + heldMove * (float) (n + 1)) * (kept[i][(size_t) n] - ends[i][(size_t) n]);
    if (twist.busy()) twist.turn (ends, count);

    for (int n = 0; n < count; ++n)
    {
        const auto t = (size_t) n;
        near.now += near.move;
        early.now += early.move;
        level.now += level.move;
        air.now += air.move;
        held += heldMove;
        std::array<float, 2> x { in[0][t], in[1][t] };
        if (holding)
            for (auto& v : x) v *= 1 - held;
        for (size_t c = 0; c < 2; ++c)
        {
            auto &p = all[c], &q = all[2 + c];
            x[c] = q.pass (p.pass (x[c], 0.7f, fade[c] * p.back (p.delay)), 0.6f, fade[2 + c] * q.back (q.delay));
        }
        for (size_t c = 0; c < 2; ++c)
        {
            all[one + c].push (all[first + c].pass (x[c] + ends[7 - c][t], -0.7f, ends[c][t]));
            all[two + c].push (all[second + c].pass (ends[2 + c][t], 0.5f, ends[4 + c][t]));
        }
        const auto out = [&] (size_t c)
        {
            const size_t o = 1 - c;
            const int* k = tap.data() + 7 * c;
            const float first = early.now * (all[one + o].back (k[0]) - all[second + c].back (k[5])) + near.now * x[c];
            dull[c] += slow * (first - dull[c]);
            return dull[c] + air.now * (first - dull[c]) + all[one + o].back (k[1]) - all[second + o].back (k[2]) + all[two + o].back (k[3]) - all[one + c].back (k[4]) - all[two + c].back (k[6]);
        };
        toLeft[n] = level.now * out (0);
        toRight[n] = level.now * out (1);
    }
}
}
