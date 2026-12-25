#pragma once
#include "Hearing.h"
#include "Tone.h"
#include <atomic>
#include <cstdint>
#include <vector>

namespace openwork::meter
{
// Test sound

class Hiss
{
public:
    static constexpr double level = 0.1;
    void prepare (double rate)
    {
        for (size_t i = 0; i < 2; ++i)
        {
            const double q = i == 0 ? 0.541196 : 1.306563;
            filters[i] = Cook::lowCut (500, q, rate);
            filters[2 + i] = Cook::highCut (2000, q, rate);
        }
        double power = 0;
        constexpr int points = 20000;
        for (int k = 0; k < points; ++k)
        {
            double db = 0;
            for (const auto& f : filters) db += f.decibels ((k + 0.5) / points * rate / 2, rate);
            power += std::pow (10, db / 10) / points;
        }
        size = level / std::sqrt (power / 3);
        sides = {};
        sides[1].seed = 0x9e3779b97f4a7c15ull;
    }

    double next (size_t side)
    {
        auto& s = sides[side];
        s.seed ^= s.seed << 13;
        s.seed ^= s.seed >> 7;
        s.seed ^= s.seed << 17;
        double x = (double) (std::int64_t) s.seed / 9223372036854775808.0 * size;
        for (size_t i = 0; i < 4; ++i) x = s.state[i].next (x, filters[i]);
        return x;
    }

private:
    struct Side { std::uint64_t seed = 0x2545f4914f6cdd1dull; std::array<Section, 4> state; };
    std::array<Cook, 4> filters;
    std::array<Side, 2> sides;
    double size = 0;
};

// Loudness at the seat

class Heard
{
public:
    static constexpr int each = 50, kept = 1024, bins = 560;
    void prepare (double rate, const std::vector<double>& weights)
    {
        counted = weights.empty() ? std::vector<double> { 1, 1 } : weights;
        ears.prepare (rate, (int) std::count_if (counted.begin(), counted.end(), [] (double w) { return w > 0; }));
        clear();
    }

    void restart() { again.store (true, std::memory_order_relaxed); }

    void process (const double* const* audio, int channels, int count, double seat)
    {
        if (again.exchange (false, std::memory_order_relaxed)) clear();
        const double* parts[hearing::Listener::most];
        int many = 0;
        for (int c = 0; c < std::min (channels, (int) counted.size()); ++c)
            if (counted[(size_t) c] > 0 && many < hearing::Listener::most) parts[many++] = audio[c];
        if (many == 0) return;
        ears.set (std::sqrt (4e-10 * std::pow (10, seat / 10) / (Hiss::level * Hiss::level * std::min (many, 2))), false);
        ears.add (parts, many, count, [this] (double sone)
        {
            now.store ((float) sone, std::memory_order_relaxed);
            sum += sone;
            if (sone > 0.02) counts[(size_t) std::clamp ((int) (hearing::phon (sone) * 4), 0, bins - 1)].fetch_add (1, std::memory_order_relaxed);
            if (++waiting < each) return;
            const int at = seen.load (std::memory_order_relaxed);
            trail[(size_t) (at % kept)].store ((float) (sum / each), std::memory_order_relaxed);
            seen.store (at + 1, std::memory_order_release);
            waiting = 0;
            sum = 0;
        });
        const auto& core = ears.zonesNow();
        for (size_t i = 0; i < core.size(); ++i) shown[i].store ((float) core[i], std::memory_order_relaxed);
    }

    hearing::Core core() const
    {
        hearing::Core c {};
        for (size_t i = 0; i < c.size(); ++i) c[i] = shown[i].load (std::memory_order_relaxed);
        return c;
    }

    double loudest() const
    {
        long long all = 0, above = 0;
        for (const auto& c : counts) all += c.load (std::memory_order_relaxed);
        if (all == 0) return 0;
        for (int i = bins; --i >= 0;)
            if ((above += counts[(size_t) i].load (std::memory_order_relaxed)) * 20 >= all)
            {
                const double phon = (i + 0.5) / 4;
                return phon >= 40 ? std::exp2 ((phon - 40) / 10) : std::pow (phon / 40, 1 / 0.35);
            }
        return 0;
    }

    int written() const { return seen.load (std::memory_order_acquire); }
    float at (int i) const { return trail[(size_t) (i % kept)].load (std::memory_order_relaxed); }
    std::atomic<float> now { 0 };

private:
    void clear()
    {
        ears.reset();
        for (auto& c : counts) c.store (0, std::memory_order_relaxed);
        for (auto& c : shown) c.store (0, std::memory_order_relaxed);
        seen = waiting = 0;
        sum = 0;
        now = 0;
    }

    hearing::Listener ears;
    std::vector<double> counted;
    std::array<std::atomic<int>, bins> counts {};
    std::array<std::atomic<float>, hearing::zones> shown {};
    std::array<std::atomic<float>, kept> trail {};
    std::atomic<int> seen { 0 };
    std::atomic<bool> again { false };
    int waiting = 0;
    double sum = 0;
};
}
