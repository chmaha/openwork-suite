#pragma once
#include <algorithm>
#include <cmath>
#include <numbers>

namespace openwork
{
class MovingShelf
{
public:
    void prepare (double r) { rate = r; reset(); }
    void reset() { state = 0; }
    double next (double x, double gain, double hz)
    {
        const double g = std::tan (std::numbers::pi * std::min (hz, 0.45 * rate) / rate), v = (x - state) * g / (1 + g), low = v + state;
        state = low + v;
        return x + (gain - 1) * (x - low);
    }

private:
    double rate = 48000, state = 0;
};
}
