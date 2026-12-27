#pragma once
#include "../../shared/dsp/Fft.h"
#include <algorithm>
#include <array>
#include <vector>

namespace openwork::stereo
{

// What both sides share, and the rest: one real correlation for each frequency, one fixed rule, two levels

class Shares
{
public:
    void prepare (double rate)
    {
        size = 4096;
        while (size < rate * 0.06) size *= 2;
        hop = size / 4;
        fft = Fft (size);
        window.resize ((size_t) size);
        for (int i = 0; i < size; ++i) window[(size_t) i] = std::sin (std::numbers::pi * (i + 0.5) / size);
        in.resize ((size_t) size);
        out.resize ((size_t) size);
        work.resize ((size_t) size);
        cross.resize ((size_t) size / 2 + 1);
        power.resize (cross.size());
        keep = std::exp (-hop / (0.06 * rate));
        clear();
    }

    void clear()
    {
        std::fill (in.begin(), in.end(), Complex());
        std::fill (out.begin(), out.end(), Complex());
        std::fill (cross.begin(), cross.end(), 0.0);
        std::fill (power.begin(), power.end(), 0.0);
        at = wait = 0;
    }

    int latency() const { return size; }

    Complex next (Complex x, double centre, double rest)
    {
        const Complex y = out[(size_t) at];
        out[(size_t) at] = 0;
        in[(size_t) at] = x;
        at = (at + 1) & (size - 1);
        if (++wait == hop) { wait = 0; turn (centre, rest); }
        return y;
    }

private:
    void turn (double centre, double rest)
    {
        const auto mask = (size_t) size - 1;
        for (size_t i = 0; i < work.size(); ++i) work[i] = in[((size_t) at + i) & mask] * window[i];
        fft.forward (work.data());
        for (size_t k = 0; k < cross.size(); ++k)
        {
            const size_t m = (work.size() - k) & mask;
            const auto [l, r] = Fft::split (work[k], work[m]);
            cross[k] = keep * cross[k] + (1 - keep) * 2 * (l.real() * r.real() + l.imag() * r.imag());
            power[k] = keep * power[k] + (1 - keep) * (std::norm (l) + std::norm (r));
            const double c = std::clamp (cross[k] / (power[k] + 1e-30), 0.0, 1.0), share = c * c;
            const double gain = rest + (centre - rest) * share;
            work[k] *= gain;
            if (m != k) work[m] *= gain;
        }
        fft.inverse (work.data());
        for (size_t i = 0; i < work.size(); ++i) out[((size_t) at + i) & mask] += work[i] * (window[i] * 0.5);
    }

    int size = 4096, hop = 1024, at = 0, wait = 0;
    double keep = 0;
    Fft fft;
    std::vector<double> window, cross, power;
    std::vector<Complex> in, out, work;
};
}
