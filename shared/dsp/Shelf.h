#pragma once
#include <array>
#include <cmath>
#include <numbers>

namespace openwork
{
class MovingShelf
{
public:
    void prepare (double hz, double rate) { warp = std::tan (std::numbers::pi * std::min (hz, 0.45 * rate) / rate); }
    void reset() { state = {}; }
    double next (double x, double db)
    {
        constexpr double damping[] { 1.8477590650225735, 0.7653668647301796 };
        const double a = std::exp (db * 0.5 * 0.057564627324851145), g = warp * std::sqrt (a);
        for (size_t i = 0; i < 2; ++i)
        {
            auto& s = state[i];
            const double k = damping[i], v3 = x - s[1], v1 = (s[0] + g * v3) / (1 + g * (g + k)), v2 = s[1] + g * v1;
            s[0] = 2 * v1 - s[0];
            s[1] = 2 * v2 - s[1];
            x = a * a * x + k * (1 - a) * a * v1 + (1 - a * a) * v2;
        }
        return x;
    }

private:
    double warp = 0.1;
    std::array<std::array<double, 2>, 2> state {};
};
}
