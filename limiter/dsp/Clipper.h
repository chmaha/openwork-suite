#pragma once
#include "Chain.h"

namespace openwork::limiter
{
class Bass
{
public:
    void prepare (double rate);
    void reset();
    void set (double hertz) { wanted = lengthFor (hertz); }
    double next (double x);
    int latency() const { return 2 * (most - 1); }

private:
    static constexpr int passes = 4;
    static constexpr double fine = 1099511627776.0;
    struct Lane
    {
        std::array<std::vector<long long>, passes> line;
        std::array<long long, passes> sum {};
        std::vector<double> wait;
        int length = 1, head = 0;
        void start (int length);
        double next (double x);
    };
    int lengthFor (double hertz) const;
    std::array<Lane, 2> lanes;
    double rate = 48000;
    int most = 1, wanted = 1, now = 0, settle = 0, fade = 0, fades = 1;
};

class Clipper
{
public:
    static constexpr int channels = Limiter::channels, factor = 8;
    static double shape (double x, double top, double soft);
    void prepare (double rate);
    void reset();
    void set (const Settings&);
    int latency() const { return 2 * Resample::half + (where == 0 ? 0 : bass[0].latency()); }
    double cut() { return std::exchange (deepest, 0.0); }
    void tick (double* const* audio, int count, int n, std::array<double, channels>& gone);

private:
    std::array<Bass, channels> bass;
    std::array<std::array<Resample, 2>, channels> parts;
    std::array<Resample, channels> back;
    std::array<std::vector<double>, channels> line;
    std::array<int, channels> rest {};
    double top = 1, target = 1, soft = 0, glide = 0, deepest = 0;
    int where = 0, head = 0;
};

class Master
{
public:
    static constexpr int channels = Limiter::channels;
    void prepare (double rate);
    void reset();
    void set (const Settings&, int doublings);
    int latency() const { return chain.latency() + (on ? clipper.latency() : 0); }
    double cut (int c) { return chain.cut (c); }
    double clipped() { return clipper.cut(); }
    template <typename Watch> void process (double* const* audio, const double* const* key, int count, int samples, Watch&& watch)
    {
        if (! on) return chain.process (audio, key, count, samples, watch);
        for (int n = 0; n < samples; ++n) watch (n, tick (audio, key, count, n));
    }

private:
    double tick (double* const* audio, const double* const* key, int count, int n);
    Clipper clipper;
    Chain chain;
    std::array<std::vector<double>, channels> lost, beside;
    double level = 1, target = 1, glide = 0;
    int head = 0;
    bool on = false, removed = false, unity = false;
};
}
