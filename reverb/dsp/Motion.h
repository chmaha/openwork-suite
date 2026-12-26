#pragma once
#include "Absorb.h"
#include "Random.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <utility>

namespace openwork::reverb
{
template <size_t lines>
std::array<double, lines> stratified (Random& random)
{
    std::array<double, lines> u;
    for (size_t i = 0; i < lines; ++i) u[i] = ((double) i + random.uniform()) / lines;
    for (size_t i = lines - 1; i > 0; --i) std::swap (u[i], u[(size_t) (random.next() % (uint64_t) (i + 1))]);
    return u;
}

inline bool prime (int n)
{
    for (int d = 2; d * d <= n; ++d)
        if (n % d == 0) return false;
    return n > 1;
}

inline float between (float a, float b, float c, float d, float t)
{
    return b * (1 - t) * (1 + t) * (2 - t) / 2 + c * t * (1 + t) * (2 - t) / 2 - a * t * (1 - t) * (2 - t) / 6 - d * t * (1 - t) * (1 + t) / 6;
}

struct Glide
{
    float now = 0, goal = 0, move = 0;
    void aim (double v, bool jump) { goal = (float) v; if (jump) now = goal; }
    void step() { move = (goal - now) * (0.12f / chunk); }
};

// Sines of whole turns, many at once, to about 1e-13

OPENWORK_WIDE inline void sines (const double* turns, double* out, size_t count)
{
    constexpr double whole = 6755399441055744.0;
    for (size_t i = 0; i < count; ++i)
    {
        const double t = turns[i] - ((turns[i] + whole) - whole), far = std::copysign (0.5, t) - t, x = 2 * std::numbers::pi * (std::abs (t) > 0.25 ? far : t), q = x * x;
        out[i] = x * (1 + q * (-1.0 / 6 + q * (1.0 / 120 + q * (-1.0 / 5040 + q * (1.0 / 362880 + q * (-1.0 / 39916800 + q * (1.0 / 6227020800 + q * (-1.0 / 1307674368000 + q * (1.0 / 355687428096000)))))))));
    }
}

template <size_t count>
struct Wander
{
    std::array<std::array<double, count>, 2> phase {}, speed {};
    void prepare (Random& random, double first, double second)
    {
        for (size_t q = 0; q < 2; ++q)
            for (size_t i = 0; i < count; ++i)
            {
                phase[q][i] = random.uniform();
                speed[q][i] = (q == 0 ? first : second) * (0.7 + 0.6 * random.uniform());
            }
    }
    void all (double turns, std::array<double, count>& out)
    {
        std::array<double, count> one, two;
        for (size_t q = 0; q < 2; ++q)
            for (size_t i = 0; i < count; ++i)
            {
                phase[q][i] += speed[q][i] * turns;
                phase[q][i] -= std::floor (phase[q][i]);
            }
        sines (phase[0].data(), one.data(), count);
        sines (phase[1].data(), two.data(), count);
        for (size_t i = 0; i < count; ++i) out[i] = 0.65 * one[i] + 0.35 * two[i];
    }
    double next (size_t i, double turns)
    {
        double v = 0;
        for (size_t q = 0; q < 2; ++q)
        {
            phase[q][i] += speed[q][i] * turns;
            phase[q][i] -= std::floor (phase[q][i]);
            v += (q == 0 ? 0.65 : 0.35) * std::sin (2 * std::numbers::pi * phase[q][i]);
        }
        return v;
    }
};

template <size_t lines>
struct Rotor
{
    static constexpr size_t pairs = lines / 2;
    Wander<pairs> wander;
    alignas (32) std::array<float, pairs> c {}, s {}, dc {}, ds {};

    void reset() { c.fill (1); s.fill (0); dc.fill (0); ds.fill (0); }

    void step (double depth, double turns)
    {
        std::array<double, pairs> part, ahead, x, y;
        wander.all (turns, part);
        for (size_t i = 0; i < pairs; ++i)
        {
            part[i] *= depth / 2;
            ahead[i] = part[i] + 0.25;
        }
        sines (ahead.data(), x.data(), pairs);
        sines (part.data(), y.data(), pairs);
        for (size_t i = 0; i < pairs; ++i)
        {
            dc[i] = ((float) x[i] - c[i]) / chunk;
            ds[i] = ((float) y[i] - s[i]) / chunk;
        }
    }

    void turn (std::array<std::array<float, chunk>, lines>& rows, int count)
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
};

// Movement without any loss: a chain of rotations between the sound and one stored sample

template <size_t lines>
struct Twist
{
    static constexpr size_t turns = 2;
    Wander<turns * lines> wander;
    std::array<float, turns * lines> c {}, s {}, dc {}, ds {}, kept {};
    double amount = 0;

    bool busy() const { return amount > 0; }
    void prepare (Random& random) { wander.prepare (random, 0.5, 1.1); reset(); }
    void reset() { c.fill (1); s.fill (0); dc.fill (0); ds.fill (0); kept.fill (0); amount = 0; }

    void step (double depth, double rate)
    {
        if (depth <= 0 && amount <= 0) return;
        amount += (depth - amount) * (1 - std::exp (-chunk / (0.25 * rate)));
        if (depth <= 0 && amount < 1e-3) { reset(); return; }
        const double pace = (0.4 + 4 * amount * amount) * chunk / rate;
        for (size_t i = 0; i < c.size(); ++i)
        {
            const double angle = std::numbers::pi * 0.95 * std::pow (std::min (amount, 1.0), 0.25) * (0.5 + 0.5 * wander.next (i, pace));
            dc[i] = ((float) std::cos (angle) - c[i]) / chunk;
            ds[i] = ((float) std::sin (angle) - s[i]) / chunk;
        }
    }

    template <size_t rows> void turn (std::array<std::array<float, chunk>, rows>& x, int count)
    {
        for (size_t i = 0; i < c.size(); ++i)
        {
            auto& row = x[i % lines];
            float hold = kept[i];
            for (int n = 0; n < count; ++n)
            {
                float p = c[i] + dc[i] * (float) (n + 1), q = s[i] + ds[i] * (float) (n + 1);
                const float even = 1.5f - 0.5f * (p * p + q * q), v = row[(size_t) n];
                p *= even;
                q *= even;
                row[(size_t) n] = p * v + q * hold;
                hold = q * v - p * hold;
            }
            kept[i] = hold;
            c[i] += dc[i] * (float) count;
            s[i] += ds[i] * (float) count;
        }
    }
};
}
