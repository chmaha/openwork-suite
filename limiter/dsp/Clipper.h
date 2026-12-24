#pragma once
#include "Bass.h"
#include "Chain.h"

namespace openwork::limiter
{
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
