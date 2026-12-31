#pragma once
#include "Four.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace openwork
{
class Peaks
{
public:
    static constexpr int phases = 8, taps = 96, delay = taps / 2;
    Peaks();
    void reset() { past.fill (0); head = quiet = 0; last = {}; }
    double next (double x);

private:
    std::array<std::array<float, phases>, taps> filter {};
    std::array<float, 2 * taps> past {};
    std::array<double, 2> last {};
    int head = 0, quiet = 0;
};

inline constexpr std::array<std::array<float, 12>, 2> standardPeaks {{
    { 0.001708984375f, 0.010986328125f, -0.0196533203125f, 0.033203125f, -0.0594482421875f, 0.1373291015625f, 0.97216796875f, -0.102294921875f, 0.047607421875f, -0.026611328125f, 0.014892578125f, -0.00830078125f },
    { -0.0291748046875f, 0.029296875f, -0.0517578125f, 0.089111328125f, -0.16650390625f, 0.465087890625f, 0.77978515625f, -0.2003173828125f, 0.1015625f, -0.0582275390625f, 0.0330810546875f, -0.0189208984375f } }};

inline constexpr auto standardRows = []
{
    std::array<std::array<float, 4>, 12> rows {};
    for (size_t i = 0; i < 12; ++i) rows[i] = { standardPeaks[0][i], standardPeaks[0][11 - i], standardPeaks[1][i], standardPeaks[1][11 - i] };
    return rows;
}();

inline Peaks::Peaks()
{
    const double pi = std::numbers::pi;
    const auto bessel = [] (double x) { double sum = 1, term = 1; for (int k = 1; k < 30; ++k) { term *= x * x / (4.0 * k * k); sum += term; } return sum; };
    for (int p = 0; p < phases; ++p)
    {
        double sum = 0;
        std::array<double, taps> h {};
        for (int i = 0; i < taps; ++i)
        {
            const double t = i - delay + (double) p / phases, w = t / (taps / 2.0);
            h[(size_t) i] = std::abs (w) > 1 ? 0 : (t == 0 ? 1 : std::sin (pi * t) / (pi * t)) * bessel (6.5 * std::sqrt (1 - w * w)) / bessel (6.5);
            sum += h[(size_t) i];
        }
        for (int i = 0; i < taps; ++i) filter[(size_t) i][(size_t) p] = (float) (h[(size_t) i] / sum);
    }
}

inline double Peaks::next (double x)
{
    if (x != 0) quiet = 0;
    else if (quiet > taps) return 0;
    else ++quiet;
    past[(size_t) head] = past[(size_t) (head + taps)] = (float) x;
    head = (head + 1) % taps;
    const float* from = past.data() + head;
    std::array<double, phases + 2> y;
    y[0] = last[0];
    y[1] = last[1];
    std::array<float, phases> sum;
    Four a0, a1, b0, b1, c0, c1, d0, d1;
    const float* f = filter[0].data();
    for (const float* v = from + taps - 1; v > from; v -= 4, f += 4 * phases)
    {
        const Four a = Four::all (v[0]), b = Four::all (v[-1]), c = Four::all (v[-2]), d = Four::all (v[-3]);
        a0 = a0 + Four::load (f) * a;
        a1 = a1 + Four::load (f + 4) * a;
        b0 = b0 + Four::load (f + 8) * b;
        b1 = b1 + Four::load (f + 12) * b;
        c0 = c0 + Four::load (f + 16) * c;
        c1 = c1 + Four::load (f + 20) * c;
        d0 = d0 + Four::load (f + 24) * d;
        d1 = d1 + Four::load (f + 28) * d;
    }
    ((a0 + b0) + (c0 + d0)).store (sum.data());
    ((a1 + b1) + (c1 + d1)).store (sum.data() + 4);
    for (size_t p = 0; p < phases; ++p) y[p + 2] = sum[p];
    last = { y[phases], y[phases + 1] };
    double most = 0;
    Four standard;
    for (int i = 0; i < 12; ++i) standard = standard + Four::load (standardRows[(size_t) i].data()) * Four::all (from[delay + 5 - i]);
    std::array<float, 4> found;
    standard.store (found.data());
    for (float v : found) most = std::max (most, (double) std::abs (v));
    for (size_t i = 1; i <= phases; ++i)
    {
        const double a = std::abs (y[i - 1]), b = std::abs (y[i]), c = std::abs (y[i + 1]);
        most = std::max (std::max (most, b), c);
        if (b >= a && b >= c && a + c < 2 * b) most = std::max (most, b + (a - c) * (a - c) / (8 * (2 * b - a - c)));
    }
    return most;
}
}
