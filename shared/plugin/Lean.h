#pragma once
#include "Speakers.h"
#include <array>
#include <cmath>

// Left against right and middle against sides, for every pair of speakers

class Lean
{
public:
    void set (double across, double sides)
    {
        const double left = 1 - std::max (0.0, across), right = 1 + std::min (0.0, across), middle = 1 - std::max (0.0, sides), side = 1 + std::min (0.0, sides);
        const double same = (middle + side) / 2, other = (middle - side) / 2;
        goal = { left * same, left * other, right * other, right * same };
        if (std::exchange (fresh, false)) now = goal;
    }
    void begin (double pace) { ease = pace; fresh = true; }
    void pass (const Speakers& speakers, double* const* audio, int count)
    {
        if (now == goal && now == std::array<double, 4> { 1, 0, 0, 1 }) return;
        for (int n = 0; n < count; ++n)
        {
            for (size_t k = 0; k < 4; ++k) now[k] = std::abs (goal[k] - now[k]) < 1.0e-6 ? goal[k] : now[k] + ease * (goal[k] - now[k]);
            for (const auto& p : speakers.pairs)
            {
                if (p.single()) continue;
                const double l = audio[p.a][n], r = audio[p.b][n];
                audio[p.a][n] = now[0] * l + now[1] * r;
                audio[p.b][n] = now[2] * l + now[3] * r;
            }
        }
    }

private:
    std::array<double, 4> now { 1, 0, 0, 1 }, goal { 1, 0, 0, 1 };
    double ease = 1;
    bool fresh = true;
};
