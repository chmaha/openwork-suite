#pragma once
#include "Matched.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace openwork::eq
{
inline constexpr int maxBands = 24, maxSections = 8;

enum class Shape { bell, lowShelf, highShelf, lowCut, highCut, notch, bandPass, tilt, flatTilt, allPass };
inline constexpr double brickwall = 100;
enum class Place { stereo, left, right, mid, side };

struct Band
{
    bool on = false;
    Shape shape = Shape::bell;
    Place place = Place::stereo;
    double order = 2;
    double frequency = 1000, gain = 0, q = std::numbers::sqrt2 / 2;
    double range = 0, threshold = -24, attack = 50, release = 50, density = 50;
    bool automatic = false, external = false, spectral = false, sloped = false, ranged = false, crossed = false;
    double low = 10, high = 20000;

    bool operator== (const Band&) const = default;
};

inline Place heardPlace (const Band& b)
{
    if (! b.crossed) return b.place;
    switch (b.place)
    {
        case Place::left: return Place::right;
        case Place::right: return Place::left;
        case Place::mid: return Place::side;
        case Place::side: return Place::mid;
        default: return b.place;
    }
}

struct Design
{
    int count = 0;
    std::array<Biquad, maxSections> digital;
    std::array<Analogue, maxSections> analogue;
    double w0 = 1, scale = 1;
    bool inverted = false;
};

inline bool hasGain (Shape s) { return s == Shape::bell || s == Shape::lowShelf || s == Shape::highShelf || s == Shape::tilt || s == Shape::flatTilt; }
inline bool isBand (Shape s) { return s == Shape::bell || s == Shape::notch || s == Shape::bandPass; }
inline bool hasSlope (Shape s) { return s != Shape::flatTilt; }
inline double leastOrder (Shape s) { return s == Shape::lowCut || s == Shape::highCut || s == Shape::bandPass ? 0 : s == Shape::bell || s == Shape::notch ? 2 : 1; }
inline double usableOrder (Shape s, double order)
{
    if (! hasSlope (s)) return 2;
    const bool cut = s == Shape::lowCut || s == Shape::highCut;
    if (cut && order > 16) return brickwall;
    order = std::clamp (order, leastOrder (s), 16.0);
    if (s == Shape::allPass) return std::ceil (order - 1e-6);
    return cut || isBand (s) || order < 8 ? order : std::round (order);
}

inline constexpr std::array<float, 11> slopes { 0, 6, 12, 18, 24, 30, 36, 48, 72, 96, 100 };
inline bool slopeFits (Shape s, float slope) { return hasSlope (s) && slope / 6 >= leastOrder (s) && (slope <= 96 || s == Shape::lowCut || s == Shape::highCut); }
inline double linkedQ (double q, double gain) { return std::clamp (q * std::exp2 ((std::abs (gain) - 6) / 15), 0.025, 40.0); }

struct Times { double attack, hold, release; };

inline Times timesOf (const Band& b)
{
    const double octave = std::log2 (std::max (b.frequency, 10.0) / 1000), a = std::clamp (b.attack / 100, 0.0, 1.0), r = std::clamp (b.release / 100, 0.0, 1.0);
    return { std::max (1.05, 150 / b.frequency) + 37.3 * std::pow (a, 4) * std::exp2 (-octave * (octave < 0 ? 0.386 : 0.286)), 8 + 178 * std::pow (r, 1.9), 111 * std::exp (1.71 * std::pow (r, 1.2)) };
}

inline double softKnee (double over, double range)
{
    const double r = std::abs (range), width = 4 + 0.0466 * r * r;
    const double lift = over <= -width / 2 ? 0 : over >= width / 2 ? over : (over + width / 2) * (over + width / 2) / (2 * width);
    return std::min (lift, r);
}

Design prototype (Shape shape, double order, double frequency, double gain, double q, double rate);
Design design (Shape shape, double order, double frequency, double gain, double q, double rate, bool exact = true);
double digitalPower (const Design& d, double w);
double analoguePower (const Design& d, double w);
double autoGain (const std::array<Band, maxBands>& bands, double rate);
}
