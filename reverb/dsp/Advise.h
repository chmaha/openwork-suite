#pragma once
#include "Fft.h"
#include "Music.h"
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
    double slow() const { return 1 - std::clamp (std::log (std::max (pace, 1.0)) / std::log (8), 0.0, 1.0); }
    double decay (double way, const Music& m = musics[0]) const { return m.decay.known() ? between (m.decay.low * 1.02, m.decay.high / 1.02, (way + slow()) / 2) : std::clamp (usual() * between (0.62, 1.6, way), 0.4, 3.5); }
    double predelay (double way, const Music& m = musics[0]) const
    {
        const double free = std::min (between (28, 8, way), 250 / std::max (pace, 0.5));
        return m.first.known() ? std::clamp (free, m.first.low, m.first.high - 3) : free;
    }
    double mix (double way, const Music& m = musics[0]) const
    {
        const double there = 1 - 0.7 * std::clamp (rings / decay (way, m), 0.0, 1.0), sharp = std::clamp (std::pow (10, (16 - crest) / 60), 0.6, 1.25);
        return std::clamp (between (15, 36, way) * there * sharp, 3.0, 45.0);
    }
    double low (const Music& m = musics[0]) const { return m.bass.known() ? 112 : 85; }
    double high (const Music& m = musics[0]) const { return std::clamp (70 - 1.5 * (bright + 14), m.treble.known() ? 66.0 : 45.0, m.treble.known() ? 80.0 : 95.0); }
    Settings settings (Settings, double way, bool keepMix, const Music& = musics[0]) const;
};

Advice advise (const std::vector<float>& sound, double rate, const std::atomic<int>& turn, int mine);
}
