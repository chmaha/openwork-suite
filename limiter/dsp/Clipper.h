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
    void set (const Settings&, bool after);
    int latency() const { return 2 * Resample::half + (where == 0 ? 0 : bass[0].latency()); }
    double cut() { return std::exchange (deepest, 0.0); }
    void tick (double* const* audio, int count, int n, std::array<double, channels>& gone);

private:
    std::array<Bass, channels> bass;
    std::array<std::array<Resample, 2>, channels> parts;
    std::array<Resample, channels> back;
    std::array<std::vector<double>, channels> line;
    std::array<int, channels> rest {};
    double top = 1, target = 1, drive = 1, push = 1, share = 1, soft = 0, glide = 0, deepest = 0;
    int where = 0, head = 0;
    bool apart = false;
};
}
