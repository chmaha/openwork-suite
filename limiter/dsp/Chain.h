#pragma once
#include "Limiter.h"

namespace openwork::limiter
{
class Resample
{
public:
    static constexpr int half = Peaks::delay;
    void prepare (int factor);
    void reset();
    void up (double x, double* to);
    double down (const double* from);

private:
    std::vector<double> filter, low, high;
    int factor = 2, atLow = 0, atHigh = 0;
};

class Chain
{
public:
    static constexpr int channels = Limiter::channels, most = 3;
    void prepare (double rate);
    void reset();
    void set (const Settings&, int doublings);
    int latency() const { return over == 0 ? plain.latency() : stages[(size_t) over - 1].latency; }
    double cut (int c);
    template <typename Watch> void process (double* const* audio, const double* const* key, int count, int samples, Watch&& watch)
    {
        if (over == 0) return plain.process (audio, key, count, samples, watch);
        for (int n = 0; n < samples; ++n) watch (n, tick (audio, key, count, n));
    }

private:
    struct Stage
    {
        Limiter inner;
        std::array<Resample, channels> sound, beside;
        std::array<std::vector<double>, channels> line;
        int factor = 2, latency = 0, pick = 0;
    };

    double tick (double* const* audio, const double* const* key, int count, int n);
    Limiter plain;
    std::array<Stage, most> stages;
    std::array<Peaks, channels> peaks;
    Settings settings;
    double level = 1, target = 1, glide = 0, ceiling = 1;
    int over = 0, head = 0;
};
}
