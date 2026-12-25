#pragma once
#include "Fft.h"
#include "Reverb.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace openwork::reverb
{
struct Advice
{
    static constexpr size_t bands = 7;
    static constexpr std::array<double, bands> hertz { 125, 250, 500, 1000, 2000, 4000, 8000 };
    bool ready = false, heard = false;
    double pace = 0, bright = 0, crest = 0, rings = 0;
    std::array<double, bands> old {};
    std::array<int, bands> falls {};

    static double between (double a, double b, double t) { return a * std::pow (b / a, std::clamp (t, 0.0, 1.0)); }
    double usual() const { return std::clamp (2.9 * std::pow (std::max (pace, 0.3), -0.45), 0.6, 3.0); }
    double decay (double way) const { return std::clamp (usual() * between (0.62, 1.6, way), 0.4, 3.5); }
    double predelay (double way) const { return std::min (between (28, 8, way), 250 / std::max (pace, 0.5)); }
    double mix (double way) const
    {
        const double there = 1 - 0.7 * std::clamp (rings / decay (way), 0.0, 1.0), sharp = std::clamp (std::pow (10, (16 - crest) / 60), 0.6, 1.25);
        return std::clamp (between (15, 36, way) * there * sharp, 3.0, 45.0);
    }
    double low() const { return 85; }
    Settings settings (Settings, double way, bool keepMix) const;
    double high() const { return std::clamp (70 - 1.5 * (bright + 14), 45.0, 95.0); }
};

Advice advise (const std::vector<float>& sound, double rate, const std::atomic<int>& turn, int mine);
}
