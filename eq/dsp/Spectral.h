#pragma once
#include "Bands.h"
#include "Fft.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <vector>

namespace openwork::eq
{
class Spectral
{
public:
    static constexpr int resolutions = 4;

    struct Tuning
    {
        double quick = 0.31, slow = 157, bend = 6;
        double hold = 0.022, fall = 22.4, span = 3, curve = 0.659;
        double wide = 0.225, narrow = 0.105, least = 1.6, fewest = 1;
        double gather = 0.8, lift = 0.427, recent = 0.233, late = 6, crowd = 8, gap = 0.39;
        std::array<double, resolutions> boost { 0.425, 0.425, 1.1, 1.85 }, shift { 0.9, -0.79, 0.35, -1.5 };
        double skirt = 1.14, room = 5, focus = 1.25, calm = 4330, root = 0.5;
    };
    Tuning tuning;

    static bool wants (const Band& b) { return b.on && b.spectral && hasGain (b.shape); }
    void prepare (double sampleRate);
    void choose (int resolution);
    void reset();
    void setBands (const std::array<Band, maxBands>& bands);
    bool active() const { return any || tail > 0; }
    void process (double* left, double* right, int count, const double* sideLeft, const double* sideRight, bool filter);
    int latency() const { return latency (chosen); }
    int latency (int resolution) const { return sizeFor (resolution) + hopFor (resolution); }
    int bins() const { return size / 2 + 1; }
    const std::vector<double>& gain (int curve) const { return curves[(size_t) curve]; }
    double shown (int bin) const { return display[(size_t) bin].load (std::memory_order_relaxed); }

private:
    void analyse (const std::vector<double>& a, const std::vector<double>& b, std::array<std::vector<double>, 4>& levels);
    void update();
    void spread (double octaves, double least);
    void rebuild();

    int factor() const { return rate > 100000 ? 4 : rate > 50000 ? 2 : 1; }
    int sizeFor (int resolution) const { return (2048 << resolution) * factor(); }
    int hopFor (int resolution) const { return (256 << std::max (0, resolution - 1)) * factor(); }
    double rate = 48000, scale = 1;
    int chosen = 1;
    int size = 4096, hop = 256, filled = 0, head = 0, tail = 0;
    bool any = false, outside = false;
    std::array<Band, maxBands> bands;
    std::array<Fft, resolutions> ffts;
    std::vector<double> window, frame;
    std::array<std::vector<double>, 2> late, sum;
    std::array<std::vector<double>, 4> ring;
    std::array<std::vector<double>, 4> main, other, curves;
    std::array<std::vector<double>, maxBands> weight, held, offset, muted;
    std::array<double, maxBands> usual {};
    static constexpr int memory = 13;
    std::array<std::vector<float>, maxBands> goals;
    int turn = 0;
    std::vector<double> heard, wide, run, runs;
    std::vector<int> queue;
    std::vector<Complex> work;
    std::vector<std::atomic<double>> display;
};
}
