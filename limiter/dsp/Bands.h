#pragma once
#include "Chain.h"

namespace openwork::limiter
{
class LowPass
{
public:
    static constexpr int half = 47;
    void prepare (int delay);
    void reset();
    void set (double hertz, double rate);
    double next (double x);

private:
    std::array<double, half + 1> model {};
    std::vector<double> smooth, line, inner;
    int delay = 0, apart = 1, reach = 0, wait = 0, at = 0, most = 1;
};

class Bands
{
public:
    static constexpr int count = Settings::bands, channels = Limiter::channels;
    void prepare (double rate);
    void reset();
    void set (const Settings&);
    int latency() const { return delay + 2 * look; }
    double tick (std::array<double, channels>& x, int used);
    double cut (int band) { return -20 * std::log10 (std::exchange (lowest[(size_t) band], 1.0)); }

private:
    struct Band
    {
        Highest highest, recent;
        std::array<Box, 2> smooth;
        std::vector<double> earlier;
        double fall = 0;
    };
    std::array<std::array<LowPass, count - 1>, channels> filters;
    std::array<std::vector<double>, channels> line;
    std::array<std::array<std::vector<double>, count>, channels> parts;
    std::array<Band, count> band;
    std::array<double, count> lowest;
    std::array<double, count - 1> edges {};
    double rate = 48000, share = 0, wanted = 0, glide = 0, release = 0, top = 1;
    int delay = 1024, look = 72, repeat = 672, head = 0, spot = 0, turn = 0, solo = -1;
    bool steady = true;
};

class Master
{
public:
    static constexpr int channels = Limiter::channels;
    void prepare (double rate);
    void reset();
    void set (const Settings&, int doublings);
    int latency() const { return on ? bands.latency() + chain.latency() : chain.latency(); }
    double cut (int c) { return chain.cut (c) + (on ? std::exchange (deepest[(size_t) c], 0.0) : 0); }
    double cutOf (int band) { return ! on ? 0 : band < Settings::bands ? bands.cut (band) : std::exchange (together, 0.0); }
    template <typename Watch> void process (double* const* audio, const double* const* key, int count, int samples, Watch&& watch)
    {
        if (! on) return chain.process (audio, key, count, samples, watch);
        for (int n = 0; n < samples; ++n) watch (n, tick (audio, key, count, n));
    }

private:
    double tick (double* const* audio, const double* const* key, int count, int n);
    Bands bands;
    Chain chain;
    Settings settings;
    std::array<std::vector<double>, channels> line, beside;
    std::vector<double> ahead;
    std::array<double, channels> deepest {};
    double together = 0, level = 1, target = 1, glide = 0;
    int head = 0;
    bool on = false;
};
}
