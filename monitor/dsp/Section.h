#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

namespace openwork::monitor
{
enum class Shape { bell, lowShelf, highShelf, lowCut, highCut };

struct Spot
{
    Shape shape = Shape::bell;
    double hz = 1000, gain = 0, q = 0.7071;
};

class Section
{
public:
    void set (const Spot& s, double rate)
    {
        const double w = 2 * std::numbers::pi * std::clamp (s.hz, 1.0, 0.49 * rate) / rate, c = std::cos (w), a = std::pow (10, s.gain / 40), l = std::sin (w) / (2 * std::max (0.01, s.q)), r = 2 * std::sqrt (a) * l;
        double n[3] {}, d[3] {};
        const auto fill = [&] (double n0, double n1, double n2, double d0, double d1, double d2) { n[0] = n0; n[1] = n1; n[2] = n2; d[0] = d0; d[1] = d1; d[2] = d2; };
        switch (s.shape)
        {
            case Shape::bell: fill (1 + l * a, -2 * c, 1 - l * a, 1 + l / a, -2 * c, 1 - l / a); break;
            case Shape::lowShelf: fill (a * (a + 1 - (a - 1) * c + r), 2 * a * (a - 1 - (a + 1) * c), a * (a + 1 - (a - 1) * c - r), a + 1 + (a - 1) * c + r, -2 * (a - 1 + (a + 1) * c), a + 1 + (a - 1) * c - r); break;
            case Shape::highShelf: fill (a * (a + 1 + (a - 1) * c + r), -2 * a * (a - 1 + (a + 1) * c), a * (a + 1 + (a - 1) * c - r), a + 1 - (a - 1) * c + r, 2 * (a - 1 - (a + 1) * c), a + 1 - (a - 1) * c - r); break;
            case Shape::lowCut: fill ((1 + c) / 2, -1 - c, (1 + c) / 2, 1 + l, -2 * c, 1 - l); break;
            case Shape::highCut: fill ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + l, -2 * c, 1 - l); break;
        }
        for (int i = 0; i < 3; ++i) up[(size_t) i] = n[i] / d[0];
        down = { d[1] / d[0], d[2] / d[0] };
    }

    double next (double x, int channel)
    {
        auto& z = held[(size_t) channel];
        const double y = up[0] * x + z[0];
        z[0] = up[1] * x - down[0] * y + z[1];
        z[1] = up[2] * x - down[1] * y;
        return y;
    }

    void clear() { held = {}; }

    double level (double hz, double rate) const
    {
        const double w = 2 * std::numbers::pi * hz / rate;
        const auto at = [w] (double a, double b, double c) { const double re = a + b * std::cos (w) + c * std::cos (2 * w), im = b * std::sin (w) + c * std::sin (2 * w); return re * re + im * im; };
        return at (up[0], up[1], up[2]) / at (1, down[0], down[1]);
    }

private:
    std::array<double, 3> up { 1, 0, 0 };
    std::array<double, 2> down {};
    std::array<std::array<double, 2>, 2> held {};
};

class Row
{
public:
    void reserve (size_t n) { all.reserve (n); }
    void set (const std::vector<Spot>& spots, double rate, double amount = 1)
    {
        all.resize (spots.size());
        for (size_t i = 0; i < spots.size(); ++i)
        {
            auto s = spots[i];
            s.gain *= amount;
            all[i].set (s, rate);
        }
        speed = rate;
    }
    double next (double x, int channel) { for (auto& s : all) x = s.next (x, channel); return x; }
    void clear() { for (auto& s : all) s.clear(); }
    double decibels (double hz) const { double p = 1; for (const auto& s : all) p *= s.level (hz, speed); return 10 * std::log10 (p + 1e-30); }

private:
    std::vector<Section> all;
    double speed = 48000;
};
}
