#pragma once
#include "Limiter.h"
#include "Matched.h"
#include <array>
#include <numbers>

// Plays one range of the finished sound, after everything that measures it

class Solo
{
public:
    static constexpr int ranges = openwork::limiter::Settings::ranges, most = 16;

    void prepare (double r)
    {
        rate = r;
        ease = 1 - std::exp (-1 / (0.003 * rate));
        gains = {};
        gains[ranges] = 1;
        state = {};
    }

    bool process (double* const* audio, int channels, int count, int wanted, const std::array<double, ranges - 1>& edges)
    {
        if (wanted < 0 && gains[ranges] > 0.9999)
        {
            gains = {};
            gains[ranges] = 1;
            return false;
        }
        std::array<openwork::SvfCoefficients, ranges - 1> lows, highs;
        double last = 0;
        for (size_t e = 0; e < lows.size(); ++e)
        {
            last = std::min (std::max (edges[e], 1.2 * last), 0.45 * rate);
            const double g = std::tan (std::numbers::pi * last / rate), k = std::numbers::sqrt2;
            lows[e] = { g, k, 0, 0, 1 };
            highs[e] = { g, k, 1, -k, -1 };
        }
        const size_t goal = wanted < 0 ? ranges : (size_t) wanted;
        for (size_t r = 0; r < ranges; ++r)
        {
            runs[r] = r == goal || gains[r] > 1e-5;
            if (! runs[r]) { gains[r] = 0; for (auto& c : state[r]) c = {}; }
        }
        for (int i = 0; i < count; ++i)
        {
            for (size_t r = 0; r < gains.size(); ++r) gains[r] += ease * ((r == goal ? 1 : 0) - gains[r]);
            for (size_t c = 0; c < (size_t) std::min (channels, most); ++c)
            {
                const double x = audio[c][i];
                double sum = gains[ranges] * x;
                for (size_t r = 0; r < ranges; ++r)
                {
                    if (! runs[r]) continue;
                    auto& s = state[r][c];
                    double v = x;
                    if (r > 0) v = s[1].tick (s[0].tick (v, highs[r - 1]), highs[r - 1]);
                    if (r + 1 < ranges) v = s[3].tick (s[2].tick (v, lows[r]), lows[r]);
                    sum += gains[r] * v;
                }
                audio[c][i] = sum;
            }
        }
        return true;
    }

private:
    double rate = 48000, ease = 1;
    std::array<double, ranges + 1> gains {};
    std::array<bool, ranges> runs {};
    std::array<std::array<std::array<openwork::SvfState, 4>, most>, ranges> state {};
};
