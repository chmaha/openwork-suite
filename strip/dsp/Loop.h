#pragma once
#include <array>
#include <cmath>
#include <cstddef>

namespace openwork::strip
{
// Magnetic memory: many small parts, each following the sound only once it has moved far enough

class Loop
{
public:
    static constexpr int parts = 20;
    static constexpr double least = 0.0004, most = 1;

    double add (double x)
    {
        const double* reach = shape.reach.data();
        const double* weight = shape.weight.data();
        std::array<double, 4> sum {};
        for (size_t i = 0; i < (size_t) parts; i += 4)
            for (size_t k = 0; k < 4; ++k)
            {
                const double low = x - reach[i + k], high = x + reach[i + k], was = place[i + k], raised = was < low ? low : was;
                place[i + k] = raised > high ? high : raised;
                sum[k] += weight[i + k] * place[i + k];
            }
        return sum[0] + sum[1] + sum[2] + sum[3];
    }

private:
    struct Shape
    {
        std::array<double, parts> reach, weight;
        Shape()
        {
            const double step = std::pow (most / least, 1.0 / (parts - 1));
            double before = 0;
            for (size_t i = 0; i < (size_t) parts; ++i)
            {
                reach[i] = least * std::pow (step, (double) i);
                const double edge = reach[i] * std::sqrt (step);
                weight[i] = edge - before;
                before = edge;
            }
        }
    };
    static inline const Shape shape;
    std::array<double, parts> place {};
};
}
