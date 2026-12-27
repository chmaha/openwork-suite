#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace openwork::stereo
{

// Sparse noise with fixed places and signs: makes a second, different version of a sound

class Velvet
{
public:
    void prepare (double rate)
    {
        const double length = 0.03 * rate, each = length / count;
        unsigned dice = 20261226;
        const auto roll = [&] { dice = dice * 1664525u + 1013904223u; return (dice >> 8) / 16777216.0; };
        pulses.clear();
        double power = 0;
        for (int i = 0; i < count; ++i)
        {
            const auto at = (size_t) ((i + roll()) * each);
            const double size = std::exp (-3.0 * i / count) * (roll() < 0.5 ? -1 : 1);
            pulses.push_back ({ at, size });
            power += size * size;
        }
        for (auto& p : pulses) p.size /= std::sqrt (power);
        size_t size = 64;
        while (size < (size_t) length + 2) size *= 2;
        line.assign (size, 0);
        spot = 0;
    }

    void clear() { std::fill (line.begin(), line.end(), 0.0); }

    void push (double x) { spot = (spot + 1) & (line.size() - 1); line[spot] = x; }

    double read() const
    {
        double y = 0;
        for (const auto& p : pulses) y += p.size * line[(spot - p.at) & (line.size() - 1)];
        return y;
    }

private:
    static constexpr int count = 48;
    struct Pulse { size_t at; double size; };
    std::vector<Pulse> pulses;
    std::vector<double> line;
    size_t spot = 0;
};
}
