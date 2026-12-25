#pragma once
#include "DeEsser.h"
#include "Fft.h"
#include <atomic>

namespace openwork::deesser
{
struct Advice
{
    static constexpr int points = 100, least = 5;
    static double hertz (int i) { return 100 * std::pow (200, i / (points - 1.0)); }
    struct Hit { double level = -100; size_t from = 0, to = 0; };
    bool ready = false;
    std::vector<Hit> hits;
    std::vector<double> sorted;
    std::array<double, points> ess {}, rest {};
    double low = 5500, high = 14000;
    bool enough() const { return (int) hits.size() >= least; }
    double at (double way) const
    {
        if (sorted.empty()) return -36;
        const auto n = std::clamp ((size_t) std::lround ((0.2 + 0.8 * std::clamp (way, 0.0, 1.0)) * (double) sorted.size()), (size_t) 1, sorted.size());
        return std::clamp (sorted[n - 1] - 1, -72.0, 0.0);
    }
    int reached (double threshold) const { return (int) std::count_if (sorted.begin(), sorted.end(), [&] (double v) { return v > threshold; }); }
};

inline Advice advise (const std::vector<float>& sound, double rate, Settings s, const std::atomic<int>& turn, int mine)
{
    Advice a;
    const int size = rate > 100000 ? 4096 : rate > 50000 ? 2048 : 1024, hop = size / 4;
    const size_t total = sound.size() / 2;
    if (total < (size_t) size) { a.ready = true; return a; }
    const Fft fft (size);
    std::vector<Complex> work ((size_t) size);
    const size_t frames = (total - (size_t) size) / (size_t) hop + 1, half = (size_t) size / 2;
    std::vector<float> power (frames * half);
    std::vector<double> lows (frames), highs (frames);
    double top = 1e-12;
    for (size_t f = 0; f < frames; ++f)
    {
        if (f % 512 == 0 && turn != mine) return a;
        for (int i = 0; i < size; ++i)
        {
            const size_t at = 2 * (f * (size_t) hop + (size_t) i);
            work[(size_t) i] = Complex (sound[at], sound[at + 1]) * (0.5 - 0.5 * std::cos (2 * std::numbers::pi * (i + 0.5) / size));
        }
        fft.forward (work.data());
        for (size_t k = 1; k < half; ++k)
        {
            const double p = (std::norm (work[k]) + std::norm (work[(size_t) size - k])) * 8 / ((double) size * size), hz = (double) k * rate / size;
            power[f * half + k] = (float) p;
            if (hz >= 100 && hz < 3500) lows[f] += p;
            if (hz >= 4000 && hz < 16000) highs[f] += p;
        }
        top = std::max (top, highs[f]);
    }
    const double floor = std::max (top * 3e-4, 3e-7), loudest = std::max (*std::max_element (lows.begin(), lows.end()), top);
    std::vector<bool> hit (frames);
    for (size_t f = 0; f < frames; ++f) hit[f] = highs[f] > floor && highs[f] > lows[f];
    const auto gap = (size_t) std::lround (0.04 * rate / hop), shortest = (size_t) std::lround (0.025 * rate / hop);
    std::vector<std::pair<size_t, size_t>> found;
    for (size_t f = 0; f < frames; ++f)
    {
        if (! hit[f]) continue;
        if (! found.empty() && f - found.back().second <= gap) found.back().second = f;
        else found.push_back ({ f, f });
    }
    std::erase_if (found, [&] (const auto& p) { return p.second - p.first + 1 < shortest; });
    std::vector<double> bright (half), dull (half);
    for (const auto& [from, to] : found)
        for (size_t f = from; f <= to; ++f)
            for (size_t k = 1; k < half; ++k) bright[k] += power[f * half + k] / (double) (to - from + 1);
    for (size_t f = 0; f < frames; ++f)
        if (! hit[f] && lows[f] > loudest * 1e-3)
            for (size_t k = 1; k < half; ++k) dull[k] += power[f * half + k];
    const auto draw = [&] (const std::vector<double>& from, std::array<double, Advice::points>& to)
    {
        for (int i = 0; i < Advice::points; ++i)
        {
            const double hz = Advice::hertz (i);
            double sum = 0;
            for (size_t k = (size_t) std::max (1.0, std::floor (hz * 0.89 * size / rate)); k < half && k <= (size_t) std::ceil (hz * 1.12 * size / rate); ++k) sum += from[k];
            to[(size_t) i] = 10 * std::log10 (sum + 1e-12);
        }
        const double most = *std::max_element (to.begin(), to.end());
        for (double& v : to) v = std::max (-60.0, v - most);
    };
    draw (bright, a.ess);
    draw (dull, a.rest);
    for (const auto& [from, to] : found) a.hits.push_back ({ -100, from * (size_t) hop, std::min (total, to * (size_t) hop + (size_t) size) });
    a.ready = true;
    if (! a.enough()) return a;
    int peak = 0;
    for (int i = 0; i < Advice::points; ++i)
        if (Advice::hertz (i) > 3000 && Advice::hertz (i) < 14000 && (peak == 0 || a.ess[(size_t) i] > a.ess[(size_t) peak])) peak = i;
    int from = peak, to = peak;
    while (from > 0 && a.ess[(size_t) from - 1] > a.ess[(size_t) peak] - 8) --from;
    while (to < Advice::points - 1 && a.ess[(size_t) to + 1] > a.ess[(size_t) peak] - 8) ++to;
    const auto neat = [] (double hz) { return std::round (hz / 100) * 100; };
    a.low = neat (std::clamp (Advice::hertz (from), 2000.0, 12000.0));
    a.high = neat (std::clamp (Advice::hertz (to), a.low * 1.4, 20000.0));

    s.low = a.low;
    s.high = a.high;
    s.voice = true;
    s.relative = s.ahead = s.listen = s.removed = s.caught = false;
    s.cut = Cut::whole;
    s.thumps = s.shaping = 0;
    DeEsser d;
    d.set (s);
    d.prepare (rate);
    size_t now = 0;
    for (size_t i = 0; i < total && now < a.hits.size(); ++i)
    {
        if (i % 65536 == 0 && turn != mine) { a.ready = false; return a; }
        const double key[2] { sound[2 * i], sound[2 * i + 1] };
        double io[2] { key[0], key[1] };
        const double level = d.next (io, key, 2).level;
        if (i >= a.hits[now].from) a.hits[now].level = std::max (a.hits[now].level, level);
        if (i >= a.hits[now].to) ++now;
    }
    for (const auto& h : a.hits) a.sorted.push_back (h.level);
    std::sort (a.sorted.rbegin(), a.sorted.rend());
    return a;
}
}
