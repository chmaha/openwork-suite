#pragma once
#include "Loudness.h"
#include "Peaks.h"

namespace openwork
{
class Dynamics
{
public:
    static constexpr int bins = 800, levels = 120, kept = 2048;
    struct Point { float loudness, dynamics; };
    Loudness loud;
    std::atomic<float> recent { -1 }, middle { -1 }, top { 0 };
    std::atomic<int> loudest { 0 };

    void prepare (double rate)
    {
        length = (int) std::round (rate / 10);
        loud.prepare (rate);
        reset();
    }

    void restart() { again.store (true, std::memory_order_relaxed); }

    void reset()
    {
        for (auto& p : peaks) p.reset();
        empty();
    }

    void empty()
    {
        ++starts;
        loud.reset();
        for (auto& c : counts) c.store (0, std::memory_order_relaxed);
        for (auto& c : heard) c.store (0, std::memory_order_relaxed);
        trailed = 0;
        blocks = {};
        now = 0;
        filled = seen = 0;
        total = 0;
        recent = middle = -1;
        top = 0;
    }

    void process (const double* const* audio, int channels, int samples)
    {
        if (again.exchange (false, std::memory_order_relaxed)) empty();
        for (int at = 0; at < samples;)
        {
            const int n = std::min (samples - at, length - filled);
            const double* part[Loudness::most] {};
            for (int c = 0; c < std::min ((int) Loudness::most, channels); ++c)
            {
                part[c] = audio[c] + at;
                for (int i = 0; i < n; ++i)
                    if (const double x = peaks[(size_t) c].next (part[c][i]); x > now) { now = x; from = c; }
            }
            loud.process (part, channels, n);
            at += n;
            if ((filled += n) == length) finish();
        }
    }

    // For whoever follows along between blocks of a tenth of a second

    int left() const { return length - filled; }
    bool rounded() const { return filled == 0; }
    double last = 0;
    int starts = 0;

    void close()
    {
        if (! loud.paused && (float) now > top.load()) { top = (float) now; loudest = from; }
        last = now;
    }

    float overall() const
    {
        const float peak = top.load (std::memory_order_relaxed), whole = loud.whole;
        return written() > 0 && peak > 0 && whole > -70 ? 20 * std::log10 (peak) - whole : -1;
    }

    int written() const { return trailed.load (std::memory_order_acquire); }
    Point at (int i) const { const auto& p = trail[(size_t) (i % kept)]; return { p[0].load (std::memory_order_relaxed), p[1].load (std::memory_order_relaxed) }; }
    int countAt (int level) const { return heard[(size_t) level].load (std::memory_order_relaxed); }
    static float loudnessOf (int level) { return -60 + ((float) level + 0.5f) / 2; }
    int count (int bin) const { return counts[(size_t) bin].load (std::memory_order_relaxed); }

private:
    void finish()
    {
        filled = 0;
        blocks[(size_t) (seen % 30)] = (float) now;
        close();
        now = 0;
        ++seen;
        if (seen < 30 || loud.recent <= -70) return;
        const float value = 20 * std::log10 (*std::max_element (blocks.begin(), blocks.end()) + 1e-9f) - loud.recent;
        recent = value;
        if (loud.paused || loud.recent < loud.whole - 20) return;
        const int spot = trailed.load (std::memory_order_relaxed);
        trail[(size_t) (spot % kept)][0].store (loud.recent, std::memory_order_relaxed);
        trail[(size_t) (spot % kept)][1].store (value, std::memory_order_relaxed);
        trailed.store (spot + 1, std::memory_order_release);
        heard[(size_t) std::clamp ((int) ((loud.recent + 60) * 2), 0, levels - 1)].fetch_add (1, std::memory_order_relaxed);
        counts[(size_t) std::clamp ((int) (value * 20), 0, bins - 1)].fetch_add (1, std::memory_order_relaxed);
        ++total;
        long long passed = 0;
        for (int i = 0; i < bins; ++i)
            if ((passed += count (i)) * 2 > total) { middle = ((float) i + 0.5f) / 20; break; }
    }

    std::array<Peaks, Loudness::most> peaks;
    std::array<std::atomic<int>, bins> counts {};
    std::array<std::atomic<int>, levels> heard {};
    std::array<std::array<std::atomic<float>, 2>, kept> trail {};
    std::atomic<int> trailed { 0 };
    std::array<float, 30> blocks {};
    std::atomic<bool> again { false };
    double now = 0;
    int from = 0;
    int length = 4800, filled = 0, seen = 0;
    long long total = 0;
};
}
