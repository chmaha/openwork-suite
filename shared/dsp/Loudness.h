#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

namespace openwork
{
class Loudness
{
public:
    static constexpr float silent = -100;
    std::atomic<float> momentary { silent }, recent { silent }, whole { silent };

    void prepare (double rate)
    {
        const double pi = std::numbers::pi;
        {
            const double k = std::tan (pi * 1681.974450955533 / rate), q = 0.7071752369554196, vh = std::pow (10, 3.999843853973347 / 20), vb = std::pow (vh, 0.4996667741545416), a = 1 + k / q + k * k;
            shelf = { (vh + vb * k / q + k * k) / a, 2 * (k * k - vh) / a, (vh - vb * k / q + k * k) / a, 2 * (k * k - 1) / a, (1 - k / q + k * k) / a };
        }
        {
            const double k = std::tan (pi * 38.13547087602444 / rate), q = 0.5003270373238773, a = 1 + k / q + k * k;
            cut = { 1, -2, 1, 2 * (k * k - 1) / a, (1 - k / q + k * k) / a };
        }
        length = (int) std::round (rate / 10);
        reset();
    }

    void reset()
    {
        state = {};
        blocks = {};
        counts = {};
        sum = 0;
        filled = seen = 0;
        momentary = recent = whole = silent;
    }

    void restart() { again.store (true, std::memory_order_relaxed); }

    void process (const double* const* audio, int channels, int samples)
    {
        if (again.exchange (false, std::memory_order_relaxed)) reset();
        for (int n = 0; n < samples; ++n)
        {
            for (int c = 0; c < std::min (channels, 2); ++c)
            {
                auto& s = state[(size_t) c];
                const double y = step (step (audio[c][n], shelf, s.data()), cut, s.data() + 2);
                sum += y * y;
            }
            if (++filled == length) finish();
        }
    }

private:
    using Filter = std::array<double, 5>;
    static double step (double x, const Filter& f, double* z)
    {
        const double y = f[0] * x + z[0];
        z[0] = f[1] * x - f[3] * y + z[1];
        z[1] = f[2] * x - f[4] * y;
        return y;
    }
    static double level (double power) { return power > 1e-10 ? -0.691 + 10 * std::log10 (power) : silent; }
    static double power (int bin) { return std::pow (10, (bin * 0.05 - 70 + 0.025 + 0.691) / 10); }

    double mean (int n) const
    {
        double total = 0;
        for (int i = 0; i < n; ++i) total += blocks[(size_t) ((seen - 1 - i + 30) % 30)];
        return total / n;
    }

    double gated (int from) const
    {
        double total = 0;
        long long number = 0;
        for (int i = std::max (0, from); i < bins; ++i)
            if (counts[(size_t) i] > 0) { total += (double) counts[(size_t) i] * power (i); number += counts[(size_t) i]; }
        return number > 0 ? total / (double) number : 0;
    }

    void finish()
    {
        blocks[(size_t) (seen % 30)] = sum / length;
        seen = seen == 59 ? 30 : seen + 1;
        sum = 0;
        filled = 0;
        if (seen >= 4)
        {
            const double now = level (mean (4));
            momentary = (float) now;
            if (now > -70) ++counts[(size_t) std::clamp ((int) ((now + 70) * 20), 0, bins - 1)];
            const double loose = gated (0);
            whole = loose > 0 ? (float) level (gated ((int) std::ceil ((level (loose) - 10 + 70) * 20))) : silent;
        }
        recent = (float) level (mean (std::min (seen, 30)));
    }

    static constexpr int bins = 1700;
    Filter shelf {}, cut {};
    std::array<std::array<double, 4>, 2> state {};
    std::array<double, 30> blocks {};
    std::array<long long, bins> counts {};
    std::atomic<bool> again { false };
    double sum = 0;
    int length = 4800, filled = 0, seen = 0;
};
}
