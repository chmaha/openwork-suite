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

    double next (double x, int bits, bool shaped)
    {
        if (bits <= 0) return x;
        const double step = std::ldexp (1.0, 1 - bits);
        constexpr std::array<double, 5> weight { 2.033, -2.165, 1.959, -1.590, 0.6149 };
        double wanted = x;
        if (shaped)
            for (size_t i = 0; i < 5; ++i) wanted -= weight[i] * past[i];
        const double y = step * std::round (wanted / step + random() - random());
        for (size_t i = 4; i > 0; --i) past[i] = past[i - 1];
        past[0] = shaped ? y - wanted : 0;
        return y;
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

    std::array<double, 5> past {};
    uint64_t word = 0x9e3779b97f4a7c15ull;
};
}
