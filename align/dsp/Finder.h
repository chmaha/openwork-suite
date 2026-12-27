#pragma once
#include "Fft.h"
#include <array>
#include <cstdint>
#include <vector>

namespace openwork::align
{
static constexpr double earliest = -60, latest = 100, grain = 0.1, metre = 0.343;
static constexpr int points = 1601;
inline double toMs (int point) { return earliest + point * grain; }

using Curve = std::array<std::uint8_t, points>;

enum class Verdict { nothing, few, clear, likely, unclear, room };

struct Hill { double ms = 0, height = 0; };

struct Answer
{
    std::vector<float> curve;
    std::vector<double> passages;
    std::vector<Hill> hills;
    double ms = 0;
};

int agreeing (const Answer&, double ms);
Verdict judge (const Answer&, double ms);
Answer answer (const std::vector<Curve>&, double tape);

// One passage: how much of the spot's own sound reaches the main pair at each delay

class Finder
{
public:
    static constexpr double passage = 15;
    static constexpr int most = 60;
    void prepare (double rate);
    int add (const float* spot, const float* main, int count);
    bool ready() const { return used >= frames; }
    bool useful() const { return used >= frames / 2; }
    double progress() const { return (double) used / frames; }
    Curve finish();
    void restart() { used = 0; filled = 0; }

private:
    double rate = 48000;
    int length = 16384, low = 0, bins = 0, frames = 1, used = 0, filled = 0;
    Fft wide, narrow { 4096 };
    std::vector<double> window;
    std::vector<Complex> in, work, turned;
    std::vector<std::complex<float>> phase;
    std::vector<float> ratio, power;
};
}
