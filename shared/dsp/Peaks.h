#pragma once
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
    void reset() { past.fill (0); head = 0; last = {}; }
    double next (double x);

private:
    std::array<std::array<float, phases>, taps> filter {};
    std::array<float, 2 * taps> past {};
    std::array<double, 2> last {};
    int head = 0;
};

inline constexpr std::array<std::array<float, 12>, 2> standardPeaks {{
    { 0.001708984375f, 0.010986328125f, -0.0196533203125f, 0.033203125f, -0.0594482421875f, 0.1373291015625f, 0.97216796875f, -0.102294921875f, 0.047607421875f, -0.026611328125f, 0.014892578125f, -0.00830078125f },
    { -0.0291748046875f, 0.029296875f, -0.0517578125f, 0.089111328125f, -0.16650390625f, 0.465087890625f, 0.77978515625f, -0.2003173828125f, 0.1015625f, -0.0582275390625f, 0.0330810546875f, -0.0189208984375f } }};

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
    past[(size_t) head] = past[(size_t) (head + taps)] = (float) x;
    head = (head + 1) % taps;
    const float* from = past.data() + head;
    std::array<double, phases + 2> y;
    y[0] = last[0];
    y[1] = last[1];
    std::array<float, phases> sum {};
    for (int i = 0; i < taps; ++i)
    {
        const float v = from[taps - 1 - i];
        const float* f = filter[(size_t) i].data();
        for (size_t p = 0; p < phases; ++p) sum[p] += f[p] * v;
    }
    for (size_t p = 0; p < phases; ++p) y[p + 2] = sum[p];
    last = { y[phases], y[phases + 1] };
    double most = 0;
    for (const auto& f : standardPeaks)
    {
        float ahead = 0, behind = 0;
        for (int i = 0; i < 12; ++i)
        {
            ahead += f[(size_t) i] * from[delay + 5 - i];
            behind += f[(size_t) (11 - i)] * from[delay + 5 - i];
        }
        most = std::max ({ most, (double) std::abs (ahead), (double) std::abs (behind) });
    }
    for (size_t i = 1; i <= phases; ++i)
    {
        const double a = std::abs (y[i - 1]), b = std::abs (y[i]), c = std::abs (y[i + 1]);
        most = std::max ({ most, b, c });
        if (b >= a && b >= c && a + c < 2 * b) most = std::max (most, b + (a - c) * (a - c) / (8 * (2 * b - a - c)));
    }
    return most;
}
}
