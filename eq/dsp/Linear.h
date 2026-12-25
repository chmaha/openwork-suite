#pragma once
#include "Bands.h"
#include "Fft.h"
#include "LowMono.h"
#include "Rest.h"
#include "Spectral.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <vector>

namespace openwork::eq
{
class Linear
{
public:
    void prepare (double sampleRate);
    void choose (int resolution);
    void reset();
    static constexpr int resolutions = 5;
    int latency (int resolution) const { const int n = sizeFor (resolution); return resolution < spread ? n / 8 + n * 7 / 16 : n / 8 + n * 15 / 32; }
    void setBands (const std::array<Band, maxBands>& all) { bands = all; }
    void setLowMono (double hz) { lowMono = hz; }

    template <typename Offsets>
    void process (double* left, double* right, int count, const Offsets& offsets, const Spectral* spectral, const Rest* rest = nullptr)
    {
        for (int i = 0; i < count; ++i)
        {
            input[0][(size_t) (size - hop + filled)] = left[i];
            input[1][(size_t) (size - hop + filled)] = right[i];
            left[i] = output[0][(size_t) filled];
            right[i] = output[1][(size_t) filled];
            if (++filled < hop)
            {
                if (chosen >= spread && filled % 64 == 0) work (cost * (size_t) filled / (size_t) (hop - 64));
                continue;
            }
            filled = 0;
            if (chosen >= spread) deliver();
            for (int b = 0; b < maxBands; ++b) history[(size_t) turn][(size_t) b] = offsets (b);
            for (size_t c = 0; c < 4; ++c)
                if (spectral != nullptr) spectra[(size_t) turn][c] = spectral->gain ((int) c);
                else std::fill (spectra[(size_t) turn][c].begin(), spectra[(size_t) turn][c].end(), 0);
            if (rest != nullptr && rest->active()) rest->add (spectra[(size_t) turn]);
            turn = (turn + 1) % delay;
            begin();
            if (chosen < spread) deliver();
        }
    }

private:
    static constexpr int spread = 3, chunk = 1024;
    enum class Job { level, blend, fold, window, split, prime, multiply, turn, finish };
    struct Unit { Job job; int a, b; size_t due; };
    using Kernel = std::array<std::vector<Complex>, 4>;

    int sizeFor (int resolution) const { return (4096 << std::clamp (resolution, 0, resolutions - 1)) * (rate > 100000 ? 4 : rate > 50000 ? 2 : 1); }
    void begin();
    void deliver();
    void add (Job job, int a, int b, size_t price);
    void work (size_t until);
    void run (const Unit&);
    bool refresh();
    void blend (int from, int to);
    void transform (int buffer);

    double rate = 48000;
    int size = 8192, hop = 1024, length = 7168, filled = 0, turn = 0, chosen = 1, delay = 4;
    bool stale = true, moving = false;
    double lowMono = 0, usedMono = 0;
    std::vector<Unit> plan;
    size_t done = 0, cost = 0;
    std::array<Design, maxBands> designs;
    std::array<Band, maxBands> bands, used;
    std::array<double, maxBands> usedOffset {};
    std::array<std::array<double, maxBands>, 8> history {};
    std::array<std::array<std::vector<double>, 4>, 8> spectra;
    std::array<std::vector<double>, maxBands> level;
    std::array<Fft, resolutions> ffts;
    std::array<std::vector<double>, 2> input, output, next;
    std::array<std::vector<double>, 4> matrix;
    std::vector<double> window;
    std::array<std::vector<Complex>, 4> buffers;
    Kernel now, old;
};
}
