#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

namespace openwork::space
{
inline constexpr int most = 16;

enum Row { front, centre, wide, sides, rear, tops, lfe };

struct Place
{
    double azimuth = 0, height = 0;
    Row row = front;
    bool operator== (const Place&) const = default;
};

using Layout = std::vector<Place>;

enum Format { mono, stereo, lcr, quad, five, fiveOne, seven, sevenOne, fiveOneTwo, fiveOneFour, sevenOneTwo, sevenOneFour, sevenOneSix, nineOneFour, nineOneSix, formats,
    lrs = formats, lcrs, pentagon, six, sixOne, sixMusic, sixOneMusic, sevenWide, sevenOneWide, fiveTwo, fiveFour, sevenTwo, sevenFour, sevenSix, nineFour, nineSix, known };
const Layout& layout (int format);
const char* name (int format);

using Gains = std::array<double, most>;

// Where a sound goes: equal power between neighbours, and between the floor and the ceiling

Gains towards (const Layout&, double azimuth, double height, double size = 0);

// A finished channel goes to its own kind of speaker if there is one. Levels in dB for what has no speaker of its own

struct Fold { double centre = -3, around = -3, above = -3, bass = -200; bool operator== (const Fold&) const = default; };
Gains folded (const Layout& to, const Place& from, const Fold&);
bool holds (const Layout&, Row);
}
