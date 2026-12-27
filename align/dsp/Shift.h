#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <vector>

namespace openwork::align
{
static constexpr double mostDelay = 100, mostLater = 20;

class Shift
{
public:
    void prepare (double newRate)
    {
        rate = newRate;
        for (auto& r : ring) r.assign (std::bit_ceil ((size_t) std::ceil ((mostDelay + mostLater) / 1000 * rate) + 2), 0.0);
        head = 0;
        step = 1 / (0.02 * rate);
        fading = 0;
        fresh = true;
    }

    void want (double ms, double level)
    {
        next = (long long) std::llround (ms / 1000 * rate);
        aim = level;
        if (! std::exchange (fresh, false)) return;
        now = next;
        gain = aim;
    }

    void process (double* const* audio, int channels, int count)
    {
        const long long mask = (long long) ring[0].size() - 1;
        for (int i = 0; i < count; ++i, ++head)
        {
            if (fading <= 0 && next != now) { before = now; now = next; fading = 1; }
            gain += std::clamp (aim - gain, -4 * step, 4 * step);
            for (int c = 0; c < channels; ++c)
            {
                auto& r = ring[(size_t) c];
                r[(size_t) (head & mask)] = audio[c][i];
                double x = r[(size_t) ((head - now) & mask)];
                if (fading > 0) x += fading * (r[(size_t) ((head - before) & mask)] - x);
                audio[c][i] = gain * x;
            }
            fading = std::max (0.0, fading - step);
        }
    }

    long long samples() const { return now; }

private:
    double rate = 48000, step = 0.001, fading = 0, gain = 1, aim = 1;
    long long head = 0, now = 0, next = 0, before = 0;
    bool fresh = true;
    std::array<std::vector<double>, 2> ring;
};
}
