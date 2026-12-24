#pragma once
#include "Bass.h"
#include "Limiter.h"

namespace openwork::limiter
{
class Bands
{
public:
    static constexpr int channels = Limiter::channels, count = Settings::ranges;
    void prepare (double rate);
    void reset();
    void set (const Settings&);
    int latency() const { return split() + Peaks::delay + limits[0].latency(); }
    int longest() const { return split() + Peaks::delay + limits[0].longest(); }
    double tick (std::array<double, channels>& x, const std::array<double, channels>* key, int used);
    double cut (int c) { return -20 * std::log10 (std::exchange (sides[(size_t) c], 1.0)); }
    double cutOf (int band) { return -20 * std::log10 (std::exchange (lowest[(size_t) band], 1.0)); }

private:
    struct Edge
    {
        std::vector<double> now, target;
        bool moving = false;
    };
    static constexpr int slow = 2;
    static constexpr double cap = 1.25;
    int split() const { return bass[0][0].latency(); }
    void spread (std::array<double, count>& taken, double need, int c, size_t then) const;
    std::array<std::array<Bass, slow>, channels> bass;
    std::array<Edge, count - 1 - slow> edges;
    std::array<double, count - 1> hertz {};
    std::array<Limiter, count> limits;
    std::array<Peaks, channels> peaks;
    std::array<std::vector<double>, channels> line, beside;
    std::array<std::array<std::vector<double>, count>, channels> parts;
    std::array<double, count> lowest;
    std::array<double, channels> sides { 1, 1 };
    double rate = 48000, share = 0, wanted = 0, glide = 0, ceiling = 1;
    int half = 36, head = 0, spot = 0;
    bool between = true;
};
}
