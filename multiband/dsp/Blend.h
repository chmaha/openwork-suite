#pragma once
#include "Shape.h"
#include <complex>
#include <vector>

namespace openwork::multiband
{
class Blend
{
public:
    static constexpr int most = 16;
    void prepare();
    void reset();
    void place (const Edges&);
    void aim (double left, double right, bool now = false);

    void tick (std::array<double, 2>& x)
    {
        for (size_t c = 0; c < 2; ++c)
        {
            auto& m = mix[c];
            const auto& d = step[c];
            double u = x[c], y = (m[0] += d[0]) * u;
            for (size_t i = 0; i < (size_t) count; ++i)
            {
                auto& p = parts[i];
                const double one = m[2 * i + 1] += d[2 * i + 1], two = m[2 * i + 2] += d[2 * i + 2];
                if (p.pair)
                {
                    const double v3 = u - p.s2[c], v1 = p.a * (p.s1[c] + p.g * v3), v2 = p.s2[c] + p.g * v1;
                    p.s1[c] = 2 * v1 - p.s1[c];
                    p.s2[c] = 2 * v2 - p.s2[c];
                    y += one * v1 + two * v2;
                    u -= 2 * p.k * v1;
                }
                else
                {
                    const double v = (u - p.s1[c]) * p.a, low = v + p.s1[c];
                    p.s1[c] = low + v;
                    y += one * low;
                    u -= 2 * low;
                }
            }
            x[c] = y;
        }
    }

private:
    using Complex = std::complex<double>;
    using Mix = std::array<double, 2 * most + 1>;
    struct Part
    {
        Complex pole;
        bool pair = false, twin = false, upper = false;
        double times = 1, g = 1, k = 0, a = 0.5;
        std::array<double, 2> s1 {}, s2 {};
    };
    static constexpr int grid = 81, middle = 40, nodes = 340;
    static constexpr double apart = 0.35, width = 0.1, tail = 9;
    void nodesFor (double ratio);
    Mix solve (double gain) const;
    const Mix& entry (int);
    Mix look (double gain);

    Edges edges;
    std::array<Part, most> parts;
    int count = 0, used = 0, wait = 0;
    double ratio = 0, wanted = 1, centre = 1;
    bool moved = true, moving = false;
    std::array<double, 2> aimed { -1, -1 };
    std::array<Mix, 2> mix {}, step {};
    std::array<double, nodes> weight {}, bend {};
    std::array<std::vector<Complex>, most> value, slant;
    std::vector<Mix> table;
    std::array<bool, grid> known {};
};
}
