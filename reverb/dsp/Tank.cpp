#include "Tank.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>
#include <numeric>

namespace openwork::reverb
{
namespace
{
constexpr std::array<double, 5> onsetMs { 1.5, 3.5, 23.5, 44, 59 };
constexpr double scatterMs = 4.5, totalSeconds = 1.6, stretch = 2.6;

OPENWORK_WIDE void mix (Rows& rows, int count)
{
    for (int gap = lines / 2; gap > 0; gap /= 2)
        for (int i = 0; i < lines; ++i)
            if ((i & gap) == 0)
            {
                float *a = rows[(size_t) i].data(), *b = rows[(size_t) (i + gap)].data();
                for (int n = 0; n < count; ++n)
                {
                    const float x = a[n], y = b[n];
                    a[n] = x + y;
                    b[n] = x - y;
                }
            }
    for (auto& row : rows)
        for (int n = 0; n < count; ++n) row[(size_t) n] *= 0.17677669529663687f;
}

void fetch (const float* p)
{
#if defined(__GNUC__)
    __builtin_prefetch (p);
#else
    (void) p;
#endif
}
}

// Delays

void Tank::Bank::prepare()
{
    size = 64;
    while (size < *std::max_element (delay.begin(), delay.end()) + 2 * chunk) size *= 2;
    stride = (size_t) (size + chunk + 80);
    data.assign (stride * lines, 0);
    at = 0;
}

void Tank::Bank::write (const Rows& rows, int count)
{
    const int first = std::min (count, size - at);
    for (int i = 0; i < lines; ++i)
    {
        float* line = data.data() + stride * (size_t) i;
        const float* from = rows[(size_t) i].data();
        fetch (line + at + 3 * chunk);
        fetch (line + at + 3 * chunk + 16);
        std::copy_n (from, first, line + at);
        std::copy_n (from + first, count - first, line);
        if (at < chunk) std::copy_n (from, std::min (first, chunk - at), line + size + at);
        if (first < count) std::copy_n (from + first, count - first, line + size);
    }
}

void Tank::Bank::read (Rows& rows, int count) const
{
    for (int i = 0; i < lines; ++i)
    {
        const float* from = data.data() + stride * (size_t) i + ((at - delay[(size_t) i]) & (size - 1));
        std::copy_n (from, count, rows[(size_t) i].data());
        fetch (from + 3 * chunk);
        fetch (from + 3 * chunk + 16);
    }
}

OPENWORK_WIDE void Tank::Bank::slide (Rows& rows, int count, size_t many, const float* from, const float* move) const
{
    for (size_t line = 0; line < many; ++line)
    {
        const float* x = data.data() + stride * line;
        float* out = rows[line].data();
        const float a = from[line], d = move[line], low = std::floor (std::min (a + d, a + d * (float) count)), high = std::floor (std::max (a + d, a + d * (float) count));
        const int start = (at - delay[line] - (int) low - 2) & (size - 1);
        if (low == high && start + count + 3 <= size)
        {
            const float* near = x + start;
            for (int n = 0; n < count; ++n) out[n] = between (near[n + 3], near[n + 2], near[n + 1], near[n], a + d * (float) (n + 1) - low);
            continue;
        }
        for (int n = 0; n < count; ++n)
        {
            const float away = a + d * (float) (n + 1), whole = std::floor (away), t = away - whole;
            const int first = at + n - delay[line] - (int) whole;
            const auto get = [&] (int k) { return x[(first - k) & (size - 1)]; };
            out[n] = between (get (-1), get (0), get (1), get (2), t);
        }
    }
}

double Tank::Bank::mean() const { return std::accumulate (delay.begin(), delay.end(), 0.0) / lines; }

// Absorption

int Tank::longest (double rate) { return (int) (0.172 * rate); }

void Tank::absorb (const Decay& decay, double middle, bool now)
{
    const double extra = scatter[0].mean() + scatter[1].mean();
    for (size_t f = 0; f < filters.size(); ++f)
    {
        const bool last = f == filtered;
        const auto& bank = last ? loop : onset[plain + f];
        for (size_t i = 0; i < lines; ++i) filters[f].aim (decay, i, bank.delay[i] + (last ? extra : 0));
        filters[f].begin (now);
    }
    for (size_t p = 0; p < plain; ++p)
        for (size_t i = 0; i < lines; ++i) plainGain[p][i] = (float) std::pow (10, -3 * onset[p].delay[i] / (middle * rate));
    passed = 0;
    for (size_t i = 0; i < lines; ++i) passed += std::pow (10, -6 * (loop.delay[i] + extra) / (middle * rate)) / lines;
}

void Tank::balance (const Balance& b, bool now)
{
    for (size_t t = 0; t < taps; ++t) spread[t].aim (b.spread[t], now);
    near.aim (b.near, now);
    level.aim (b.level, now);
    own.aim (b.own, now);
    cross.aim (b.cross, now);
}

// Setting up

void Tank::prepare (double r, uint64_t seed)
{
    rate = r;
    Random random { seed };
    const auto place = [&] (Bank& bank, double most)
    {
        const auto u = stratified<lines> (random);
        for (size_t i = 0; i < lines; ++i) bank.delay[i] = std::max (1, (int) std::lround (u[i] * most * 0.001 * rate));
        bank.prepare();
    };
    for (size_t s = 0; s < stages; ++s) place (onset[s], onsetMs[s]);
    for (size_t s = 0; s < scatters; ++s) place (scatter[s], scatterMs * (double) (s + 1) / scatters);

    const auto u = stratified<lines> (random);
    std::array<double, lines> share;
    double sum = 0;
    for (size_t i = 0; i < lines; ++i) sum += share[i] = std::pow (stretch, u[i]);
    const double room = totalSeconds * rate - lines * (scatter[0].mean() + scatter[1].mean());
    std::vector<int> used;
    for (size_t i = 0; i < lines; ++i)
    {
        int d = std::max (chunk + 1, (int) std::lround (share[i] / sum * room));
        while (! prime (d) || std::find (used.begin(), used.end(), d) != used.end()) ++d;
        used.push_back (d);
        loop.delay[i] = d;
    }
    loop.prepare();

    for (size_t i = 0; i < lines; ++i)
    {
        in[i] = i % 2 == 0 ? 0.25f * random.sign() : 0;
        inCross[i] = i % 2 == 1 ? 0.25f * random.sign() : 0;
        out[i] = random.sign();
        flip[i] = random.sign();
    }
    for (auto* rotor : { &feedRotor, &loopRotor }) rotor->wander.prepare (random, 0.6, 1.3);
    wander.prepare (random, 0.5, 1.2);
    twist.prepare (random);
    reset();
}

void Tank::wipe (size_t line)
{
    const auto clear = [line] (Bank& b) { std::fill_n (b.data.begin() + (std::ptrdiff_t) (b.stride * line), b.stride, 0.0f); };
    for (auto& b : onset) clear (b);
    for (auto& b : scatter) clear (b);
    clear (loop);
    if (line > 0) return;
    for (auto& f : filters) f.reset();
    held = heldMove = 0;
    offset = {};
    move = {};
    still = 1;
    for (auto* rotor : { &feedRotor, &loopRotor }) rotor->reset();
    twist.reset();
}

void Tank::reset() { for (size_t i = 0; i < lines; ++i) wipe (i); }

// Sound

void Tank::step (double depth, double turns, bool frozen, double drift, double freely)
{
    drifting = drift > 0;
    if (drifting)
    {
        still += ((frozen ? 0.0f : 1.0f) - still) * (float) (1 - std::exp (-chunk / (0.25 * rate)));
        if (still < 1e-4f) still = 0;
        std::array<double, movers> far;
        wander.all (turns, far);
        for (size_t i = 0; i < movers; ++i) move[i] = ((float) (far[i] * drift * rate) * still - offset[i]) / chunk;
    }
    for (auto* rotor : { &feedRotor, &loopRotor }) rotor->step (depth, turns);
    twist.step (frozen ? freely : 0, rate);
    for (auto& f : filters) f.step();
    for (auto& t : spread) t.step();
    for (auto* v : { &near, &level, &own, &cross }) v->step();
    held = std::clamp (held, 0.0f, 1.0f);
    const float want = std::clamp (held + (frozen ? 1.0f : -1.0f) * (float) (chunk / (0.04 * rate)), 0.0f, 1.0f);
    heldMove = (want - held) / chunk;
}

OPENWORK_WIDE void Tank::process (const float* mine, const float* other, float* dest, int count)
{
    alignas (32) Rows feed, round;
    std::array<float, chunk> a, b, hold;
    const bool holding = held > 0 || heldMove > 0;
    for (int n = 0; n < count; ++n)
    {
        const auto t = (size_t) n;
        own.now += own.move;
        cross.now += cross.move;
        held += heldMove;
        hold[t] = held;
        const float open = holding ? 1 - held : 1;
        a[t] = mine[n] * own.now * open;
        b[t] = other[n] * cross.now * open;
    }
    for (size_t i = 0; i < lines; ++i)
        for (int n = 0; n < count; ++n) feed[i][(size_t) n] = in[i] * a[(size_t) n] + inCross[i] * b[(size_t) n];

    alignas (32) Rows sent {};
    for (size_t s = 0; s < stages; ++s)
    {
        mix (feed, count);
        onset[s].pass (feed, count);
        if (s < plain)
            for (size_t i = 0; i < lines; ++i)
                for (int n = 0; n < count; ++n) feed[i][(size_t) n] *= plainGain[s][i];
        else filters[s - plain].process (feed, count);
        if (s == 0) continue;
        auto& t = spread[s - 1];
        for (size_t i = 0; i < lines; ++i)
            for (int n = 0; n < count; ++n) sent[i][(size_t) n] += (t.now + t.move * (float) (n + 1)) * feed[i][(size_t) n];
        t.now += t.move * (float) count;
    }
    mix (sent, count);
    feedRotor.turn (sent, count);

    loop.read (round, count);
    if (drifting)
    {
        loop.slide (round, count, movers, offset.data(), move.data());
        for (size_t i = 0; i < movers; ++i) offset[i] += move[i] * (float) count;
    }
    alignas (32) Rows kept;
    if (holding) kept = round;
    filters[filtered].process (round, count);

    if (holding)
        for (size_t i = 0; i < lines; ++i)
            for (int n = 0; n < count; ++n) round[i][(size_t) n] += hold[(size_t) n] * (kept[i][(size_t) n] - round[i][(size_t) n]);
    if (twist.busy()) twist.turn (round, count);
    loopRotor.turn (round, count);

    alignas (32) std::array<float, chunk> first {}, later {};
    for (size_t i = 0; i < lines; ++i)
        for (int n = 0; n < count; ++n) later[(size_t) n] += out[i] * round[i][(size_t) n];
    if (holding)
        for (int n = 0; n < count; ++n) later[(size_t) n] *= 1 + hold[(size_t) n] * ((float) std::sqrt (passed) - 1);
    for (size_t i = 0; i < lines; ++i)
        for (int n = 0; n < count; ++n) first[(size_t) n] += out[i] * sent[i][(size_t) n];
    for (int n = 0; n < count; ++n)
    {
        near.now += near.move;
        level.now += level.move;
        dest[n] = level.now * (near.now * first[(size_t) n] + later[(size_t) n]);
    }

    for (size_t i = 0; i < lines; ++i)
        for (int n = 0; n < count; ++n) round[i][(size_t) n] *= flip[i];
    for (auto& s : scatter) { mix (round, count); s.pass (round, count); }
    mix (round, count);
    for (size_t i = 0; i < lines; ++i)
        for (int n = 0; n < count; ++n) round[i][(size_t) n] += sent[i][(size_t) n];
    loop.write (round, count);
    loop.advance (count);
}
}
