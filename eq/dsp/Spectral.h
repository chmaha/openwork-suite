#pragma once
#include "Bands.h"
#include "Fft.h"
#include <atomic>

namespace openwork::eq
{
class Spectral
{
public:
    struct Tuning { double attack = 8, hold = 0.25, release = 0.5, width = 0.11, recent = 0.125; int bins = 2, ahead = 1; double whole = 0.5, gather = 2.5; };
    Tuning tuning;

    static bool wants (const Band& b) { return b.on && b.spectral && hasGain (b.shape); }
    void prepare (double sampleRate);
    void reset();
    void setBands (const std::array<Band, maxBands>& bands);
    bool active() const { return any || tail > 0; }
    void process (double* left, double* right, int count, const double* sideLeft, const double* sideRight, bool filter);
    int latency() const { return size + tuning.ahead * hop; }
    int bins() const { return size / 2 + 1; }
    const std::vector<double>& gain (int curve) const { return curves[(size_t) curve]; }
    double shown (int bin) const { return display[(size_t) bin].load (std::memory_order_relaxed); }

private:
    void analyse (const std::vector<double>& a, const std::vector<double>& b, std::array<std::vector<double>, 4>& levels);
    void update();
    void spread (double octaves);
    void rebuild();

    double rate = 48000, scale = 1;
    int size = 4096, hop = 256, filled = 0, head = 0, tail = 0;
    bool any = false, outside = false;
    std::array<Band, maxBands> bands;
    Fft fft;
    std::vector<double> window, frame;
    std::array<std::vector<double>, 2> late, sum;
    std::array<std::vector<double>, 4> ring;
    std::array<std::vector<double>, 4> main, other, curves;
    std::array<std::vector<double>, maxBands> weight, held, offset;
    std::array<double, maxBands> usual {};
    std::vector<double> heard, wide, run;
    std::vector<int> queue;
    std::vector<Complex> work;
    std::vector<std::atomic<double>> display;
};
}
