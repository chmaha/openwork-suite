#pragma once
#include "Reverb.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

namespace openwork::reverb
{
struct Readings
{
    static constexpr int window = 80;
    bool ready = false;
    double decay = 0, early = 0, bass = 0, treble = 0, first = 0, all = 0;
    std::array<double, window + 1> sum {};

    double clarity() const { return 10 * std::log10 (sum[window] / (all - sum[window])); }
    double mixed (const Settings&) const;
    double echo (const Settings& s) const { return s.predelay + first; }
    static Settings bare (Settings);
};

Readings read (const Settings&, const std::atomic<int>& turn, int mine);
}
