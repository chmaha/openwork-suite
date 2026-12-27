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
    static constexpr size_t most = 16;
    static constexpr float silent = -100;
    std::atomic<float> momentary { silent }, recent { silent }, whole { silent };
    std::atomic<float> topMomentary { silent }, topRecent { silent }, range { 0 }, rangeLow { silent }, rangeHigh { silent }, seconds { 0 };
    std::atomic<bool> paused { false }, settled { false };

    using Counts = std::array<long long, 1700>;
    struct Tally { Counts moments {}, longer {}; };
    struct Sum { float whole = silent, range = 0; };

    // Only while nothing is processed

    Tally tally() const { return { counts, spans }; }

    static Sum together (const std::vector<const Tally*>& all)
    {
        Tally t;
        for (const auto* one : all)
            for (size_t i = 0; i < t.moments.size(); ++i) { t.moments[i] += one->moments[i]; t.longer[i] += one->longer[i]; }
        const auto [low, high] = spread (t.longer);
        return { overall (t.moments), high - low };
    }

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
        slices = {};
        slice = slid = 0;
        counts = spans = {};
        course = {};
        ticks = 0;
        sum = 0;
        filled = seen = 0;
        momentary = recent = whole = topMomentary = topRecent = silent;
        range = seconds = 0;
        rangeLow = rangeHigh = silent;
        settled = false;
    }

    void weigh (const std::vector<double>& w) { for (size_t c = 0; c < weight.size(); ++c) weight[c] = c < w.size() ? w[c] : 1; }

    void restart() { again.store (true, std::memory_order_relaxed); }

    bool restarting() const { return again.load (std::memory_order_relaxed); }

    void process (const double* const* audio, int channels, int samples)
    {
        if (again.exchange (false, std::memory_order_relaxed)) reset();
        for (int n = 0; n < samples; ++n)
        {
            for (int c = 0; c < std::min (channels, (int) most); ++c)
            {
                if (weight[(size_t) c] <= 0) continue;
                auto& s = state[(size_t) c];
                const double y = step (step (audio[c][n], shelf, s.data()), cut, s.data() + 2);
                sum += weight[(size_t) c] * y * y;
            }
            if (++filled * 10LL >= length * (slice % 10 + 1LL)) slide();
            if (filled == length) finish();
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

    void slide()
    {
        const int at = slice % 10;
        slices[(size_t) (slice % 300)] = sum - (at == 0 ? 0 : slid);
        slid = sum;
        slice = slice == 599 ? 300 : slice + 1;
        if (paused) return;
        const auto highest = [&] (int n, std::atomic<float>& top)
        {
            if (slice < n) return;
            double total = 0;
            for (int i = 0; i < n; ++i) total += slices[(size_t) ((slice - 1 - i + 300) % 300)];
            top = std::max (top.load(), (float) level (total * 10 / n / length));
        };
        highest (40, topMomentary);
        if (at % 5 == 4) highest (300, topRecent);
    }

    double mean (int n) const
    {
        double total = 0;
        for (int i = 0; i < n; ++i) total += blocks[(size_t) ((seen - 1 - i + 30) % 30)];
        return total / n;
    }

    static int place (double lufs) { return std::clamp ((int) ((lufs + 70) * 20), 0, bins - 1); }

    static double gated (const Counts& counts, int from)
    {
        double total = 0;
        long long number = 0;
        for (int i = std::max (0, from); i < bins; ++i)
            if (counts[(size_t) i] > 0) { total += (double) counts[(size_t) i] * power (i); number += counts[(size_t) i]; }
        return number > 0 ? total / (double) number : 0;
    }

    static float overall (const Counts& counts)
    {
        const double loose = gated (counts, 0);
        return loose > 0 ? (float) level (gated (counts, (int) std::ceil ((level (loose) - 10 + 70) * 20))) : silent;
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
            if (! paused)
            {
                if (now > -70) { ++counts[(size_t) place (now)]; watch(); }
                whole = overall (counts);
            }
        }
        recent = (float) level (mean (std::min (seen, 30)));
        if (seen >= 30 && ! paused)
        {
            if (recent > -70)
            {
                ++spans[(size_t) place (recent)];
                const auto [low, high] = spread (spans);
                rangeLow = low;
                rangeHigh = high;
                range = high - low;
            }
        }
    }

    static std::array<float, 2> spread (const Counts& spans)
    {
        const int from = std::max (0, (int) std::ceil ((level (gated (spans, 0)) - 20 + 70) * 20));
        long long number = 0;
        for (int i = from; i < bins; ++i) number += spans[(size_t) i];
        const auto at = [&] (double part)
        {
            const auto wanted = (long long) std::llround (part * (double) (number - 1));
            long long passed = 0;
            for (int i = from; i < bins; ++i)
                if ((passed += spans[(size_t) i]) > wanted) return i;
            return from;
        };
        if (number == 0) return { silent, silent };
        return { (float) (at (0.10) * 0.05 - 70), (float) (at (0.95) * 0.05 - 70) };
    }

    void watch()
    {
        seconds = (float) ++ticks / 10;
        if (ticks % 10 != 0) return;
        course[(size_t) (ticks / 10 % 20)] = whole;
        const auto [low, high] = std::minmax_element (course.begin(), course.end());
        settled = ticks >= 300 && *high - *low < 0.3f;
    }

    static constexpr int bins = 1700;
    Filter shelf {}, cut {};
    std::array<double, most> weight { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };
    std::array<std::array<double, 4>, most> state {};
    std::array<double, 30> blocks {};
    std::array<double, 300> slices {};
    double slid = 0;
    int slice = 0;
    Counts counts {}, spans {};
    std::array<float, 20> course {};
    int ticks = 0;
    std::atomic<bool> again { false };
    double sum = 0;
    int length = 4800, filled = 0, seen = 0;
};
}
