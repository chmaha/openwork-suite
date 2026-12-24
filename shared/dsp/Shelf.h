#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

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

// Lows in linear phase: two one-pole filters, one of them running backwards in time

class EvenLows
{
public:
    static int reach (double lowest, double rate) { return (int) std::ceil (11.5 * rate / (2 * std::numbers::pi * lowest)); }
    void prepare (double r, int most) { rate = r; middle = most; past.assign ((size_t) (4 * most + 2), 0); weights.assign ((size_t) most + 1, 0); hertz = 0; head = 0; }
    void reset() { std::fill (past.begin(), past.end(), 0.0); }
    void set (double hz)
    {
        if (hz == hertz) return;
        hertz = hz;
        const double a = std::exp (-2 * std::numbers::pi * hz / rate);
        used = std::min (middle, reach (hz, rate));
        double sum = 1, v = 1;
        weights[0] = 1;
        for (int i = 1; i <= used; ++i) sum += 2 * (weights[(size_t) i] = v *= a);
        for (int i = 0; i <= used; ++i) weights[(size_t) i] /= sum;
    }
    double next (double x)
    {
        const size_t whole = (size_t) (2 * middle + 1);
        head = head == 0 ? whole - 1 : head - 1;
        past[head] = past[head + whole] = x;
        const double* centre = &past[head] + middle;
        double y = weights[0] * centre[0];
        for (int i = 1; i <= used; ++i) y += weights[(size_t) i] * (centre[-i] + centre[i]);
        return y;
    }

private:
    std::vector<double> past, weights;
    double rate = 48000, hertz = 0;
    int middle = 0, used = 0;
    size_t head = 0;
};
}
