#pragma once
#include "Matched.h"
#include "Motion.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace openwork::reverb
{
// Turns the reverb down only at the frequencies of the original sound

class Room
{
public:
    static constexpr size_t bands = 9;

    void prepare (double r)
    {
        rate = r;
        for (size_t b = 0; b < bands; ++b)
        {
            const double hz = hertz (b);
            pass[b] = { std::tan (std::numbers::pi * std::min (hz, 0.45 * rate) / rate), 1 / 1.6, 0, 1 / 1.6, 0 };
            average[b] = 1 - std::exp (-1 / ((0.01 + 1.5 / hz) * rate));
        }
        down = 1 - std::exp (-chunk / (0.016 * rate));
        up = 1 - std::exp (-chunk / (0.107 * rate));
        reset();
    }

    void reset()
    {
        heard = {};
        again = {};
        cut = {};
        power = {};
        level = {};
        now.fill (1);
        move = {};
        most = 0;
    }

    static double hertz (size_t b) { return 50 * std::pow (2, (double) b); }
    bool busy() const { return most > 0; }
    double reduction (size_t b) const { return level[b]; }

    double heardAt (size_t b) const { return std::max (power[0][b], power[1][b]); }
    using Loud = std::array<double, bands>;

    void step (double depth, const Loud* all = nullptr)
    {
        if (depth <= 0 && most <= 0) return;
        double top = depth;
        for (size_t b = 0; b < bands; ++b)
        {
            const double loud = 10 * std::log10 (2 * (all != nullptr ? (*all)[b] : heardAt (b)) + 1e-20), want = depth * std::max (0.0, loud + 44.5) / 36.7;
            level[b] += (want > level[b] ? down : up) * (want - level[b]);
            top = std::max (top, level[b]);
            move[b] = (std::pow (10, -0.9 * level[b] / 20) - now[b]) / chunk;
        }
        most = top;
        if (depth <= 0 && most < 1e-3) reset();
    }

    void listen (double left, double right)
    {
        const std::array<double, 2> in { left, right };
        for (size_t c = 0; c < 2; ++c)
            for (size_t b = 0; b < bands; ++b)
            {
                const double v = again[c][b].tick (heard[c][b].tick (in[c], pass[b]), pass[b]);
                power[c][b] += average[b] * (v * v - power[c][b]);
            }
    }

    void process (double* left, double* right, int count)
    {
        const std::array<double*, 2> io { left, right };
        for (size_t b = 0; b < bands; ++b)
        {
            for (size_t c = 0; c < 2; ++c)
                for (int n = 0; n < count; ++n) io[c][n] += (now[b] + move[b] * (n + 1) - 1) * cut[c][b].tick (io[c][n], pass[b]);
            now[b] += move[b] * count;
        }
    }

private:
    double rate = 48000, down = 1, up = 1, most = 0;
    std::array<SvfCoefficients, bands> pass {};
    std::array<double, bands> average {}, level {}, now {}, move {};
    std::array<std::array<double, bands>, 2> power {};
    std::array<std::array<SvfState, bands>, 2> heard {}, again {}, cut {};
};
}
