#pragma once
#include "Fft.h"
#include "Limiter.h"
#include <complex>

namespace openwork::limiter
{
class Damage
{
public:
    static constexpr int length = 4096, ranges = Settings::ranges;
    std::array<double, ranges> read (const float* before, const float* after, double rate, const std::array<double, ranges - 1>& edges)
    {
        for (int i = 0; i < length; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (2 * std::numbers::pi * i / length);
            work[(size_t) i] = { before[i] * w, after[i] * w };
        }
        fft.forward (work.data());
        struct Sum { double own = 0, both = 0, out = 0; };
        std::array<Sum, ranges> sums;
        for (int i = 2; i < length / 2; ++i)
        {
            const auto [a, b] = Fft::split (work[(size_t) i], work[(size_t) (length - i)]);
            const double hertz = i * rate / length;
            if (hertz > 20000) break;
            size_t k = 0;
            while (k + 1 < ranges && hertz >= edges[k]) ++k;
            sums[k].own += std::norm (a);
            sums[k].out += std::norm (b);
            sums[k].both += std::real (std::conj (a) * b);
        }
        std::array<double, ranges> share {};
        double all = 0;
        for (const auto& s : sums) all += s.out;
        for (size_t k = 0; k < ranges; ++k)
            if (sums[k].own > 1e-7 && sums[k].out > std::max (1e-7, 1e-4 * all)) share[k] = std::sqrt (std::max (0.0, 1 - sums[k].both * sums[k].both / (sums[k].own * sums[k].out)));
        return share;
    }

private:
    Fft fft { length };
    std::vector<std::complex<double>> work = std::vector<std::complex<double>> ((size_t) length);
};
}
