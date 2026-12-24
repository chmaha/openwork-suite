#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

namespace openwork
{
class Dither
{
public:
    void reset() { past = {}; }

    static constexpr int curves = 3;
    static constexpr size_t taps = 9;
    using Curves = std::array<std::array<double, taps>, curves>;

    void tune (double rate)
    {
        reset();
        weights = usual;
        if (rate <= 50000) return;
        constexpr int points = 1024;
        const auto quiet = [] (double hertz) { const double k = std::max (hertz, 20.0) / 1000; return 3.64 * std::pow (k, -0.8) - 6.5 * std::exp (-0.6 * (k - 3.3) * (k - 3.3)) + 0.001 * k * k * k * k; };
        double least = 1e9;
        for (int i = 0; i <= points; ++i) least = std::min (least, quiet (i * rate / 2 / points));
        for (size_t c = 0; c < curves; ++c)
        {
            const double depth = std::array { 20.0, 30.0, 40.0 }[c];
            std::array<double, taps + 1> r {}, a { 1 }, b {};
            for (int i = 0; i <= points; ++i)
            {
                const double power = std::pow (10, std::max (least - quiet (i * rate / 2 / points), -depth) / 10) * (i == 0 || i == points ? 0.5 : 1);
                for (size_t k = 0; k <= taps; ++k) r[k] += power * std::cos (std::numbers::pi * i * (double) k / points);
            }
            double error = r[0];
            for (size_t n = 1; n <= taps; ++n)
            {
                double sum = 0;
                for (size_t k = 0; k < n; ++k) sum += a[k] * r[n - k];
                b = a;
                for (size_t k = 1; k <= n; ++k) a[k] = b[k] - sum / error * b[n - k];
                error *= 1 - sum / error * sum / error;
            }
            for (size_t k = 0; k < taps; ++k) weights[c][k] = -a[k + 1];
        }
    }

    double next (double x, int bits, int curve)
    {
        if (bits <= 0) return x;
        const double step = std::ldexp (1.0, 1 - bits);
        const bool shaped = curve > 0;
        double wanted = x;
        if (shaped)
            for (size_t i = 0; i < 9; ++i) wanted -= weights[(size_t) (curve > curves ? curves : curve) - 1][i] * past[i];
        const double y = step * std::round (wanted / step + random() - random());
        for (size_t i = 8; i > 0; --i) past[i] = past[i - 1];
        past[0] = shaped ? y - wanted : 0;
        return std::fmin (1 - step, std::fmax (-1, y));
    }

    void seed (uint64_t s) { word = s | 1; }

private:
    static constexpr Curves usual {{
        { 1.623, -0.982, 0.109 },
        { 2.033, -2.165, 1.959, -1.590, 0.6149 },
        { 2.412, -3.370, 3.937, -4.174, 3.353, -2.205, 1.281, -0.569, 0.0847 } }};
    Curves weights = usual;

    double random()
    {
        word ^= word << 13;
        word ^= word >> 7;
        word ^= word << 17;
        return (double) (word >> 11) * 0x1.0p-53;
    }

    std::array<double, 9> past {};
    uint64_t word = 0x9e3779b97f4a7c15ull;
};
}
