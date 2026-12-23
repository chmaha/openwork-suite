#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace openwork
{
template <int stages>
class Halfband
{
public:
    explicit Halfband (double transition)
    {
        const double pi = std::numbers::pi, t = std::tan ((1 - 2 * transition) * pi / 4), k = t * t, root = std::pow (1 - k * k, 0.25), e = 0.5 * (1 - root) / (1 + root), e4 = e * e * e * e, q = e * (1 + e4 * (2 + e4 * (15 + 150 * e4)));
        for (int c = 0; c < stages; ++c)
        {
            const double angle = (c + 1) * pi / (2 * stages + 1);
            double top = 0, bottom = 0.5, sign = 1;
            for (int i = 0; i < 8; ++i, sign = -sign)
            {
                top += sign * std::pow (q, i * (i + 1)) * std::sin ((2 * i + 1) * angle);
                if (i > 0) bottom += sign * std::pow (q, i * i) * std::cos (2 * i * angle);
            }
            const double w = top * std::pow (q, 0.25) / bottom, ww = w * w, x = std::sqrt ((1 - ww * k) * (1 - ww / k)) / (1 + ww);
            factor[(size_t) c] = (1 - x) / (1 + x);
        }
    }

    void reset() { in = {}; out = {}; }
    std::array<double, 2> up (double x) { return pass (x, x); }
    double down (double first, double second) { const auto y = pass (second, first); return 0.5 * (y[0] + y[1]); }

private:
    std::array<double, 2> pass (double a, double b)
    {
        std::array<double, 2> v { a, b };
        for (size_t c = 0; c < (size_t) stages; ++c)
        {
            auto& x = v[c % 2];
            const double y = factor[c] * (x - out[c]) + in[c];
            in[c] = x;
            out[c] = y;
            x = y;
        }
        return v;
    }

    std::array<double, stages> factor {}, in {}, out {};
};
}
