#pragma once
#include "Counts.h"
#include "Gate.h"
#include <atomic>

namespace openwork::gate
{
struct Advice
{
    bool ready = false, apart = false;
    Counts counts;
    double quiet = -90, wanted = 0, valley = -45, low = -45, high = -45;
    double at (double way) const { return low + (high - low) * std::clamp (way, 0.0, 1.0); }
    double kept (double threshold) const { return counts.above (threshold, valley, 0); }
    double closed (double threshold) const { return 1 - counts.above (threshold, -90, valley); }
};

inline void judge (Advice& a)
{
    const auto v = a.counts.smooth (1.5);
    const int n = Counts::bins;
    double best = 0;
    int left = 0, right = 0;
    for (int i = 0; i < n; ++i)
    {
        double least = v[(size_t) i];
        for (int j = i + 1; j < n; ++j)
        {
            least = std::min (least, v[(size_t) j]);
            if (j - i < 16) continue;
            const double lower = std::min (v[(size_t) i], v[(size_t) j]), gap = lower - least;
            if (gap > best) { best = gap; left = i; right = j; }
        }
    }
    if (right <= left) return;
    const double lower = std::min (v[(size_t) left], v[(size_t) right]);
    int deepest = left;
    for (int i = left; i <= right; ++i) if (v[(size_t) i] < v[(size_t) deepest]) deepest = i;
    int from = deepest, to = deepest;
    const double edge = v[(size_t) deepest] + 0.12 * (lower - v[(size_t) deepest]);
    while (from > left && v[(size_t) from - 1] <= edge) --from;
    while (to < right && v[(size_t) to + 1] <= edge) ++to;
    from = std::max (from, to - 48);
    a.quiet = Counts::level (left);
    a.wanted = Counts::level (right);
    a.valley = Counts::level ((from + to) / 2);
    a.low = std::max (-60.0, Counts::level (from));
    a.high = std::max (a.low, Counts::level (to));
    const double loud = a.counts.above (a.valley);
    a.apart = v[(size_t) deepest] < 0.5 * lower && loud > 0.03 && loud < 0.97;
}

inline Advice advise (const std::vector<float>& sound, double rate, Settings s, const std::atomic<int>& turn, int mine)
{
    Advice a;
    s.oversample = 0;
    s.listen = s.removed = false;
    Gate g;
    g.set (s);
    g.prepare (rate);
    const size_t step = (size_t) std::max (1.0, rate / 1000), skip = (size_t) (rate * 0.05);
    double top = -100;
    std::array<double, 30> recent;
    recent.fill (-100);
    size_t turned = 0;
    for (size_t i = 0; i < sound.size() / 2; ++i)
    {
        if (i % 65536 == 0 && turn != mine) return a;
        const double key[2] { sound[2 * i], sound[2 * i + 1] };
        double io[2] { key[0], key[1] };
        top = std::max (top, g.next (io, key, 2).level);
        if (i % step != step - 1) continue;
        recent[turned++ % recent.size()] = top;
        if (i > skip) a.counts.add (*std::max_element (recent.begin(), recent.end()));
        top = -100;
    }
    judge (a);
    a.ready = true;
    return a;
}
}
