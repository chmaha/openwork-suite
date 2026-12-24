#pragma once
#include "Matched.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace openwork::eq
{
inline double lowMonoGain (double hz, double at) { const double x = std::pow (hz / at, 4); return x / (1 + x); }

class LowMono
{
public:
    void prepare (double sampleRate) { rate = sampleRate; reset(); }

    void reset()
    {
        states = {};
        mix = 0;
        now = 0;
    }

    void process (double* left, double* right, int count, double hz)
    {
        const bool on = hz > 0;
        if (! on && mix == 0) return;
        if (on && mix == 0)
        {
            states = {};
            now = hz;
        }
        const double fade = 1 / (0.02 * rate), glide = 1 - std::exp (-step / (0.02 * rate));
        for (int at = 0; at < count; at += step)
        {
            if (on) now *= std::pow (hz / now, glide);
            const double g = std::tan (std::numbers::pi * std::min (0.45, now / rate)), k = std::numbers::sqrt2;
            const SvfCoefficients cut { g, k, 1, -k, -1 }, turn { g, k, 1, -2 * k, 0 };
            for (int i = at; i < std::min (at + step, count); ++i)
            {
                mix = std::clamp (mix + (on ? fade : -fade), 0.0, 1.0);
                const double m = (left[i] + right[i]) / 2, s = (left[i] - right[i]) / 2;
                const double a = m + mix * (states[0].tick (m, turn) - m), b = s + mix * (states[2].tick (states[1].tick (s, cut), cut) - s);
                left[i] = a + b;
                right[i] = a - b;
            }
        }
    }

private:
    static constexpr int step = 16;
    double rate = 48000, mix = 0, now = 0;
    std::array<SvfState, 3> states;
};
}
