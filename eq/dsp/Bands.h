#pragma once
#include "Matched.h"

namespace openwork::eq
{
inline constexpr int maxBands = 24, maxSections = 8;

enum class Shape { bell, lowShelf, highShelf, lowCut, highCut, notch, bandPass, tilt, flatTilt };
enum class Place { stereo, left, right, mid, side };

struct Band
{
    bool on = false;
    Shape shape = Shape::bell;
    Place place = Place::stereo;
    int order = 2;
    double frequency = 1000, gain = 0, q = std::numbers::sqrt2 / 2;
    double range = 0, threshold = -24, attack = 10, release = 120;
    bool external = false, spectral = false;

    bool operator== (const Band&) const = default;
};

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

Design prototype (Shape shape, int order, double frequency, double gain, double q, double rate);
Design design (Shape shape, int order, double frequency, double gain, double q, double rate);
double digitalPower (const Design& d, double w);
double analoguePower (const Design& d, double w);
double autoGain (const std::array<Band, maxBands>& bands, double rate);
}
