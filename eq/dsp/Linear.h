#pragma once
#include "Bands.h"
#include "Fft.h"
#include "Spectral.h"

namespace openwork::eq
{
class Linear
{
public:
    void prepare (double sampleRate);
    void choose (int resolution);
    void reset();
    int latency (int resolution) const { const int n = sizeFor (resolution); return n / 8 + n * 7 / 16; }
    void setBands (const std::array<Band, maxBands>& all) { bands = all; }

    template <typename Offsets>
    void process (double* left, double* right, int count, const Offsets& offsets, const Spectral* spectral)
    {
        for (int i = 0; i < count; ++i)
        {
            input[0][(size_t) (size - hop + filled)] = left[i];
            input[1][(size_t) (size - hop + filled)] = right[i];
            left[i] = output[0][(size_t) filled];
            right[i] = output[1][(size_t) filled];
            if (++filled < hop) continue;
            filled = 0;
            for (int b = 0; b < maxBands; ++b) history[(size_t) turn][(size_t) b] = offsets (b);
            for (size_t c = 0; c < 4; ++c)
                if (spectral != nullptr) spectra[(size_t) turn][c] = spectral->gain ((int) c);
                else std::fill (spectra[(size_t) turn][c].begin(), spectra[(size_t) turn][c].end(), 0);
            turn = (turn + 1) % delay;
            step();
        }
    }

private:
    static constexpr int delay = 4;
    using Kernel = std::array<std::vector<Complex>, 4>;

    int sizeFor (int resolution) const { return (4096 << std::clamp (resolution, 0, 2)) * (rate > 100000 ? 4 : rate > 50000 ? 2 : 1); }
    void step();
    bool refresh();
    void build (Kernel& k);
    void apply (const Kernel& k, std::vector<Complex>& out) const;

    double rate = 48000;
    int size = 8192, hop = 1024, length = 7168, filled = 0, turn = 0, chosen = 1;
    bool stale = true;
    std::array<Band, maxBands> bands, used;
    std::array<double, maxBands> usedOffset {};
    std::array<std::array<double, maxBands>, delay> history {};
    std::array<std::array<std::vector<double>, 4>, delay> spectra;
    std::array<std::vector<double>, maxBands> level;
    std::array<Fft, 3> ffts;
    std::array<std::vector<double>, 2> input, output;
    std::array<std::vector<double>, 4> matrix;
    std::vector<double> window;
    std::vector<Complex> spectrum, work, first, second;
    Kernel now, old;
};
}
