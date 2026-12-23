#include "Tank.h"
#include "Absorb.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>
#include <numeric>

namespace openwork::reverb
{
namespace
{
constexpr std::array<double, 5> onsetMs { 3, 7, 47, 88, 118 };
constexpr double scatterMs = 9, totalSeconds = 3.2, stretch = 2.6;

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

std::array<double, lines> stratified (Random& random)
{
    std::array<double, lines> u;
    for (int i = 0; i < lines; ++i) u[(size_t) i] = (i + random.uniform()) / lines;
    for (int i = lines - 1; i > 0; --i) std::swap (u[(size_t) i], u[(size_t) (random.next() % (uint64_t) (i + 1))]);
    return u;
}

bool prime (int n)
{
    for (int d = 2; d * d <= n; ++d)
        if (n % d == 0) return false;
    return n > 1;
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

double Tank::Bank::mean() const { return std::accumulate (delay.begin(), delay.end(), 0.0) / lines; }

// Movement

void Tank::Rotor::step (double depth, double turns)
{
    for (size_t i = 0; i < pairs; ++i)
    {
        double angle = 0;
        for (size_t q = 0; q < 2; ++q)
        {
            phase[q][i] += speed[q][i] * turns;
            phase[q][i] -= std::floor (phase[q][i]);
            angle += (q == 0 ? 0.65 : 0.35) * std::sin (2 * std::numbers::pi * phase[q][i]);
        }
        angle *= depth * std::numbers::pi;
        dc[i] = ((float) std::cos (angle) - c[i]) / chunk;
        ds[i] = ((float) std::sin (angle) - s[i]) / chunk;
    }
}

void Tank::Rotor::turn (Rows& rows, int count)
{
    for (size_t i = 0; i < pairs; ++i)
    {
        float *a = rows[i].data(), *b = rows[i + pairs].data();
        for (int n = 0; n < count; ++n)
        {
            const float p = c[i] + dc[i] * (float) (n + 1), q = s[i] + ds[i] * (float) (n + 1), x = a[n], y = b[n];
            a[n] = p * x - q * y;
            b[n] = q * x + p * y;
        }
        c[i] += dc[i] * (float) count;
        s[i] += ds[i] * (float) count;
    }
}

// Absorption

void Tank::filter (Filter& f, const float* g, const float* k, Rows& rows, int count)
{
    alignas (32) Frames x, y;
    for (int n = 0; n < count; ++n)
        for (size_t i = 0; i < lines; ++i)
        {
            x[(size_t) n][i] = rows[i][(size_t) n];
            y[(size_t) n][i] = rows[i][(size_t) n] * f.now[weights - 1][i];
        }
    for (size_t q = 0; q < sections; ++q) absorbLines ({ g[q], k[q], f.s1[q].data(), f.s2[q].data(), f.now[q].data(), f.now[sections + q].data() }, x[0].data(), y[0].data(), count);
    for (int n = 0; n < count; ++n)
        for (size_t i = 0; i < lines; ++i) rows[i][(size_t) n] = y[(size_t) n][i];
}

int Tank::longest (double rate) { return (int) (0.172 * rate); }

void Tank::absorb (const Decay& decay, double middle, bool now)
{
    g = decay.g;
    k = decay.k;
    const double extra = scatter[0].mean() + scatter[1].mean();
    for (size_t f = 0; f < filters.size(); ++f)
    {
        const bool last = f == filtered;
        const auto& bank = last ? loop : onset[plain + f];
        for (size_t i = 0; i < lines; ++i)
        {
            const auto w = decay.at (bank.delay[i] + (last ? extra : 0));
            for (size_t a = 0; a < weights; ++a) filters[f].goal[a][i] = (float) w[a];
        }
        for (size_t a = 0; a < weights; ++a)
            for (size_t i = 0; i < lines; ++i) filters[f].move[a][i] = (filters[f].goal[a][i] - filters[f].now[a][i]) / ramp;
        if (now) filters[f].now = filters[f].goal;
    }
    for (size_t p = 0; p < plain; ++p)
        for (size_t i = 0; i < lines; ++i) plainGain[p][i] = (float) std::pow (10, -3 * onset[p].delay[i] / (middle * rate));
    passed = 0;
    for (size_t i = 0; i < lines; ++i) passed += std::pow (10, -6 * (loop.delay[i] + extra) / (middle * rate)) / lines;
    ramping = now ? 0 : ramp;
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
        const auto u = stratified (random);
        for (size_t i = 0; i < lines; ++i) bank.delay[i] = std::max (1, (int) std::lround (u[i] * most * 0.001 * rate));
        bank.prepare();
    };
    for (size_t s = 0; s < stages; ++s) place (onset[s], onsetMs[s]);
    for (size_t s = 0; s < scatters; ++s) place (scatter[s], scatterMs * (double) (s + 1) / scatters);

    const auto u = stratified (random);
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
    for (auto* rotor : { &feedRotor, &loopRotor })
        for (size_t q = 0; q < 2; ++q)
            for (size_t i = 0; i < Rotor::pairs; ++i)
            {
                rotor->phase[q][i] = random.uniform();
                rotor->speed[q][i] = (q == 0 ? 0.6 : 1.3) * (0.7 + 0.6 * random.uniform());
            }
    reset();
}

void Tank::reset()
{
    for (auto& b : onset) std::fill (b.data.begin(), b.data.end(), 0.0f);
    for (auto& b : scatter) std::fill (b.data.begin(), b.data.end(), 0.0f);
    std::fill (loop.data.begin(), loop.data.end(), 0.0f);
    for (auto& f : filters) { f.s1 = {}; f.s2 = {}; if (ramping > 0) f.now = f.goal; }
    ramping = 0;
    held = heldMove = 0;
    for (auto* rotor : { &feedRotor, &loopRotor }) { rotor->c.fill (1); rotor->s.fill (0); rotor->dc.fill (0); rotor->ds.fill (0); }
}

// Sound

void Tank::step (double depth, double turns, bool frozen)
{
    for (auto* rotor : { &feedRotor, &loopRotor }) rotor->step (depth, turns);
    if (ramping > 0)
    {
        --ramping;
        for (auto& f : filters)
        {
            if (ramping == 0) { f.now = f.goal; continue; }
            for (size_t a = 0; a < weights; ++a)
                for (size_t i = 0; i < lines; ++i) f.now[a][i] += f.move[a][i];
        }
    }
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
        else filter (filters[s - plain], g.data(), k.data(), feed, count);
        if (s == 0) continue;
        auto& t = spread[s - 1];
        for (size_t i = 0; i < lines; ++i)
            for (int n = 0; n < count; ++n) sent[i][(size_t) n] += (t.now + t.move * (float) (n + 1)) * feed[i][(size_t) n];
        t.now += t.move * (float) count;
    }
    mix (sent, count);
    feedRotor.turn (sent, count);

    loop.read (round, count);
    alignas (32) Rows kept;
    if (holding) kept = round;
    filter (filters[filtered], g.data(), k.data(), round, count);

    if (holding)
        for (size_t i = 0; i < lines; ++i)
            for (int n = 0; n < count; ++n) round[i][(size_t) n] += hold[(size_t) n] * (kept[i][(size_t) n] - round[i][(size_t) n]);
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
