#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace openwork
{
class Dither
{
public:
    void reset() { past = {}; }

    static constexpr int curves = 3;

    double next (double x, int bits, int curve)
    {
        if (bits <= 0) return x;
        const double step = std::ldexp (1.0, 1 - bits);
        static constexpr std::array<std::array<double, 9>, curves> weights {{
            { 1.623, -0.982, 0.109 },
            { 2.033, -2.165, 1.959, -1.590, 0.6149 },
            { 2.412, -3.370, 3.937, -4.174, 3.353, -2.205, 1.281, -0.569, 0.0847 } }};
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
