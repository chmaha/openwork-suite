#pragma once
#include "Halfband.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace openwork::eq
{
class Character
{
public:
    enum Kind { clean, subtle, warm };

    void prepare (double sampleRate)
    {
        rate = sampleRate;
        shelves = { Shelf (414 / rate, 284 / rate), Shelf (353 / rate, 176.8 / rate) };
        floor = std::exp (-2 * std::numbers::pi * 10 / rate);
        reset();
    }

    void reset()
    {
        for (auto& kind : channels) kind = {};
        mix = {};
    }

    void process (double* left, double* right, int count, int kind)
    {
        if (kind == clean && mix[0] == 0 && mix[1] == 0) return;
        const double step = 1 / (0.01 * rate);
        double* io[] { left, right };
        for (int i = 0; i < count; ++i)
        {
            for (int m = 0; m < 2; ++m) mix[(size_t) m] = std::clamp (mix[(size_t) m] + (kind == m + 1 ? step : -step), 0.0, 1.0);
            for (size_t c = 0; c < 2; ++c)
            {
                double extra = 0;
                for (size_t m = 0; m < 2; ++m)
                    if (mix[m] > 0) extra += mix[m] * channels[m][c].added (io[c][i], shelves[m], floor, m == 0 ? subtleCurve : warmCurve);
                io[c][i] += extra;
            }
            for (size_t m = 0; m < 2; ++m)
                if (mix[m] == 0 && kind != (int) m + 1 && channels[m][0].used) channels[m] = {};
        }
    }

private:
    static double bend (double x, double edge, double room) { return x <= edge ? x : edge + room * std::tanh ((x - edge) / room); }

    static double subtleCurve (double u) { return (u > 0 ? bend (u, 1.0, 1.2) : -bend (-u, 1.4, 1.1)) - u; }

    static double warmCurve (double u)
    {
        const double v = u - 0.0748 * std::min (u * u, 13.8);
        return (v > 0 ? bend (v, 1.558, 2.453) : -bend (-v, 1.763, 2.063)) - u;
    }

    struct Shelf
    {
        Shelf() = default;
        Shelf (double zero, double pole)
        {
            const double z = std::tan (std::numbers::pi * std::min (0.2, zero)), p = std::tan (std::numbers::pi * std::min (0.2, pole));
            b0 = (1 + z) / (1 + p);
            b1 = (z - 1) / (1 + p);
            a1 = (p - 1) / (1 + p);
        }

        double b0 = 1, b1 = 0, a1 = 0;
    };

    struct Channel
    {
        bool used = false;
        Halfband<10> outer { 0.04 }, outerDown { 0.04 };
        Halfband<5> inner { 0.12 }, innerDown { 0.12 };
        double x1 = 0, e1 = 0, r1 = 0, d1 = 0, h1 = 0, h2 = 0;

        double added (double x, const Shelf& p, double floor, double (*curve) (double))
        {
            used = true;
            const double e = p.b0 * x + p.b1 * x1 - p.a1 * e1;
            x1 = x;
            e1 = e;
            double half[2];
            const auto two = outer.up (e);
            for (size_t i = 0; i < 2; ++i)
            {
                const auto four = inner.up (two[i]);
                half[i] = innerDown.down (curve (four[0]), curve (four[1]));
            }
            const double r = outerDown.down (half[0], half[1]), d = (r + p.a1 * r1 - p.b1 * d1) / p.b0;
            r1 = r;
            d1 = d;
            h2 = d - h1 + floor * h2;
            h1 = d;
            return h2;
        }
    };

    double rate = 48000, floor = 0.999;
    std::array<Shelf, 2> shelves;
    std::array<double, 2> mix {};
    std::array<std::array<Channel, 2>, 2> channels;
};
}
