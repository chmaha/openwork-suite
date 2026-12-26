#pragma once
#include "Bands.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace openwork::strip
{
inline constexpr int tones = 5, bands = tones + 2, channels = 24;

// How each desk shapes its curves

struct Desk { const char *name, *purpose; double wide, tight, cut, shelf, order, bump; };

inline constexpr std::array<Desk, 6> desks { {
    { "Exact", "Every band does just what its knobs say.", 1, 1, 1, 0.7071, 2, 0.7071 },
    { "Firm", "Holds its grip at any gain. Bells stay focused in small moves too, filters are steep.", 1.5, 0.8, 1, 0.7071, 3, 0.7071 },
    { "Supple", "Small moves are wide, big ones tighten. Shelves dip a little before they rise.", 0.4, 1.1, 1, 1, 3, 0.7071 },
    { "Punch", "Gentle when you nudge it, narrow when you push it. Made for drums and guitars.", 0.55, 1.6, 1, 0.6, 2, 0.7071 },
    { "Round", "Broad boosts that flatter, narrower cuts, soft shelves.", 0.6, 0.6, 1.7, 0.5, 3, 0.7071 },
    { "Sweep", "Wide musical bells, and filters that lift the sound just before they cut.", 0.8, 0.7, 1, 0.85, 2, 1.15 } } };

struct Tone { bool on = true, bell = false, steep = false; double hertz = 1000, gain = 0, q = 1; bool operator== (const Tone&) const = default; };

struct Equaliser
{
    int desk = 1, channel = 0;
    bool lowOn = false, highOn = false, vintage = false;
    double low = 60, high = 18000, peak = 0;
    std::array<Tone, tones> tone { { { true, false, false, 100 }, { true, true, false, 350 }, { true, true, false, 1200 }, { true, true, false, 3500 }, { true, false, false, 9000 } } };
    bool operator== (const Equaliser&) const = default;
};

// No two channels are quite alike. The same channel always is

inline double apart (int channel, int side, int part)
{
    if (channel <= 0) return 0;
    std::uint64_t z = (std::uint64_t) (channel * 1009 + side * 131 + part * 17) * 0x9e3779b97f4a7c15ull;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return (double) ((z ^ (z >> 31)) >> 11) / 4503599627370496.0 - 1;
}

inline double peakQ (const Equaliser& e) { return desks[(size_t) e.desk].bump * std::exp2 (3.2 * e.peak); }
inline double shelfQ (double cookbook) { return 0.7071067811865476 * std::pow (cookbook / 0.7071067811865476, std::log2 (1600) / 5); }

inline double toneQ (const Desk& d, const Tone& t)
{
    const double push = std::min (1.0, std::abs (t.gain) / 12);
    return std::clamp (t.q * (d.wide + (d.tight - d.wide) * push) * (t.gain < 0 ? d.cut : 1) * (t.steep ? 1.8 : 1), 0.05, 20.0);
}

inline std::array<eq::Band, bands> curves (const Equaliser& e, int side)
{
    const auto& d = desks[(size_t) e.desk];
    std::array<eq::Band, bands> all;
    const auto hertz = [&] (double hz, int part) { return hz * (1 + 0.015 * apart (e.channel, side, part)); };
    all[0] = { .on = e.lowOn && ! e.vintage, .shape = eq::Shape::lowCut, .order = d.order, .frequency = hertz (e.low, 0), .q = peakQ (e) };
    all[1] = { .on = e.highOn && ! e.vintage, .shape = eq::Shape::highCut, .order = d.order, .frequency = hertz (e.high, 1), .q = peakQ (e) };
    for (int i = 0; i < tones; ++i)
    {
        const auto& t = e.tone[(size_t) i];
        const bool shelf = (i == 0 || i == tones - 1) && ! t.bell;
        auto& b = all[(size_t) i + 2];
        b.on = t.on && std::abs (t.gain) > 0.005;
        b.shape = ! shelf ? eq::Shape::bell : i == 0 ? eq::Shape::lowShelf : eq::Shape::highShelf;
        b.order = 2;
        b.frequency = hertz (t.hertz, 2 + i);
        b.gain = t.gain * (1 + 0.02 * apart (e.channel, side, 10 + i));
        b.q = shelf ? shelfQ (d.shelf * (t.steep ? 1.4 : 1)) : toneQ (d, t);
    }
    return all;
}
}
