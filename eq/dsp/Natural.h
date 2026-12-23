#pragma once
#include "Bands.h"
#include "Fft.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <vector>

namespace openwork::eq
{
class Natural
{
public:
    static constexpr int latency = 320;

    void prepare (double sampleRate);
    void reset();
    void setBands (const std::array<Band, maxBands>& all) { bands = all; }

    template <typename Offsets>
    void process (double* left, double* right, int count, const Offsets& offsets)
    {
        for (int at = 0; at < count;)
        {
            if (filled == 0)
                for (size_t b = 0; b < bands.size(); ++b) lift[b] = offsets ((int) b);
            if (filled == 0) refresh();
            const int n = std::min (count - at, hop - filled);
            convolve (left + at, right + at, n);
            filled = (filled + n) % hop;
            at += n;
        }
    }

private:
    static constexpr int size = 2048, taps = 2 * latency + 1, hop = 256;

    struct Kernel
    {
        bool plain = true, crossed = false;
        std::array<std::array<double, taps>, 4> tap {};
    };

    void refresh();
    void convolve (double* left, double* right, int count);

    double rate = 48000;
    int filled = 0, head = 0;
    bool stale = true, moving = false;
    std::array<Band, maxBands> bands, used;
    std::array<double, maxBands> lift {}, usedLift {};
    std::array<std::vector<double>, maxBands> turn;
    std::array<double, taps> window {};
    std::vector<Complex> work;
    Kernel now, old;
    std::array<std::array<double, 2 * taps>, 2> past {};
    Fft fft { size };
};
}
