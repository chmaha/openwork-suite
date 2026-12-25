#pragma once
#include "Counts.h"
#include "Multiband.h"
#include <atomic>

namespace openwork::multiband
{
struct Advice
{
    bool ready = false;
    std::array<Counts, bands> counts;
    std::array<bool, bands> heard {};
    static double often (double way) { return 0.08 + 0.62 * std::clamp (way, 0.0, 1.0); }
    double at (int band, double way) const { return std::clamp (counts[(size_t) band].loudest (often (way)), -deepest, 0.0); }
};

inline Advice advise (const std::vector<float>& sound, const std::vector<float>& side, double rate, Settings s, const std::atomic<int>& turn, int mine)
{
    Advice a;
    s.phase = Phase::dynamic;
    for (auto& b : s.band) { b.on = b.used; b.mute = b.solo = b.hear = false; b.look = 0; }
    Multiband m;
    m.set (s);
    m.prepare (rate);
    const size_t step = (size_t) std::max (1.0, rate / 1000), skip = (size_t) (rate * 0.1);
    std::array<Counts, bands> raw;
    Multiband::Seen seen;
    for (size_t i = 0; i < sound.size() / 2; ++i)
    {
        if (i % 65536 == 0 && turn != mine) return a;
        double io[2] { sound[2 * i], sound[2 * i + 1] };
        const bool other = 2 * i + 1 < side.size();
        const double key[2] { other ? side[2 * i] : 0.0, other ? side[2 * i + 1] : 0.0 };
        m.next (io, key, 2, seen);
        if (i % step != 0 || i < skip) continue;
        for (size_t b = 0; b < bands; ++b) if (s.band[b].used) raw[b].add (seen.level[b]);
    }
    for (size_t b = 0; b < bands; ++b)
    {
        const double floor = std::max (-80.0, raw[b].loudest (0.01) - 50);
        for (int i = 0; i < Counts::bins; ++i)
            if (Counts::level (i) > floor) a.counts[b].add (Counts::level (i), raw[b].count[(size_t) i]);
        a.heard[b] = a.counts[b].all >= 500;
    }
    a.ready = true;
    return a;
}
}
