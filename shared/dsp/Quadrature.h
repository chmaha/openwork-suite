#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace openwork
{
class Quadrature
{
public:
    static constexpr int stages = 12;
    using Factors = std::array<double, stages>;

    static Factors factors (double transition)
    {
        const double pi = std::numbers::pi, t = std::tan ((1 - 2 * transition) * pi / 4), k = t * t, root = std::pow (1 - k * k, 0.25), e = 0.5 * (1 - root) / (1 + root), e4 = e * e * e * e, q = e * (1 + e4 * (2 + e4 * (15 + 150 * e4)));
        Factors f {};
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
            f[(size_t) c] = (1 - x) / (1 + x);
        }
        return f;
    }

    double power (double x, const Factors& f)
    {
        std::array<double, 2> v { x, late };
        late = x;
        for (size_t c = 0; c < (size_t) stages; ++c)
        {
            auto& s = state[c];
            auto& u = v[c % 2];
            const double y = f[c] * (u + s[3]) - s[1];
            s[1] = s[0];
            s[0] = u;
            s[3] = s[2];
            s[2] = y;
            u = y;
        }
        return v[0] * v[0] + v[1] * v[1];
    }

private:
    std::array<std::array<double, 4>, stages> state {};
    double late = 0;
};
}
