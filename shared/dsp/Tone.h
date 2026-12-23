#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace openwork
{
struct Cook
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    static Cook make (double b0, double b1, double b2, double a0, double a1, double a2) { return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 }; }
    static Cook lowCut (double hz, double q, double rate) { const double w = angle (hz, rate), c = std::cos (w), a = std::sin (w) / (2 * q); return make ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + a, -2 * c, 1 - a); }
    static Cook highCut (double hz, double q, double rate) { const double w = angle (hz, rate), c = std::cos (w), a = std::sin (w) / (2 * q); return make ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + a, -2 * c, 1 - a); }
    static Cook bell (double hz, double q, double db, double rate) { const double w = angle (hz, rate), c = std::cos (w), a = std::sin (w) / (2 * q), g = std::pow (10, db / 40); return make (1 + a * g, -2 * c, 1 - a * g, 1 + a / g, -2 * c, 1 - a / g); }
    double decibels (double hz, double rate) const
    {
        const double w = 2 * std::numbers::pi * hz / rate, c1 = std::cos (w), s1 = std::sin (w), c2 = std::cos (2 * w), s2 = std::sin (2 * w);
        const double nr = b0 + b1 * c1 + b2 * c2, ni = b1 * s1 + b2 * s2, dr = 1 + a1 * c1 + a2 * c2, di = a1 * s1 + a2 * s2;
        return 10 * std::log10 ((nr * nr + ni * ni) / (dr * dr + di * di) + 1e-20);
    }

private:
    static double angle (double hz, double rate) { return 2 * std::numbers::pi * std::min (hz, 0.49 * rate) / rate; }
};

struct Section
{
    double z1 = 0, z2 = 0;
    double next (double x, const Cook& c)
    {
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }
};

class Tone
{
public:
    enum Kind { none, tube, iron, bright };
    static constexpr std::array<const char*, 4> names { "No colour", "Tube", "Iron", "Bright" };

    void prepare (double rate) { low = 1 - std::exp (-2 * std::numbers::pi * 180 / rate); high = 1 - std::exp (-2 * std::numbers::pi * 2500 / rate); still = std::exp (-2 * std::numbers::pi * 8 / rate); reset(); }
    void reset() { slow = back = x1 = y1 = 0; }

    double next (double x, int kind, double gain)
    {
        if (kind == none) return x;
        double y;
        if (kind == tube) y = shape (x * gain, 0.18) / gain;
        else if (kind == iron)
        {
            slow += low * (x - slow);
            const double e = x + slow, d = shape (e * gain, 0.02) / gain;
            back += low / (1 + low) * (d - 2 * back);
            y = d - back;
        }
        else
        {
            slow += high * (x - slow);
            const double top = x - slow;
            y = x + 0.5 * (shape (2 * top * gain, 0.12) / (2 * gain) - top) + 0.12 * (shape (top * gain * 3, 0.3) / (3 * gain) - top);
        }
        const double out = y - x1 + still * y1;
        x1 = y;
        y1 = out;
        return out;
    }

private:
    static double shape (double x, double lean)
    {
        const double t = std::tanh (lean);
        return (std::tanh (x + lean) - t) / (1 - t * t);
    }
    double low = 0, high = 0, still = 0, slow = 0, back = 0, x1 = 0, y1 = 0;
};
}
