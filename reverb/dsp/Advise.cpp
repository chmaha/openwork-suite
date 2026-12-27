#include "Advise.h"

namespace openwork::reverb
{
Settings Advice::settings (Settings s, double way, bool keepMix, const Music& m) const
{
    s.decay = std::round (decay (way, m) * 100) / 100;
    s.pace = 1;
    s.predelay = std::round (predelay (way, m));
    if (! keepMix) s.mix = std::round (mix (way, m)) / 100;
    for (auto& b : s.times) b.on = false;
    const auto lay = [&s] (size_t i, eq::Shape shape, double hz, double percent)
    {
        auto& b = s.times[i];
        b.on = true;
        b.shape = shape;
        b.frequency = hz;
        b.q = 0.7;
        b.gain = 20 * std::log10 (percent / 100);
    };
    lay (0, eq::Shape::lowShelf, 150, low (m));
    lay (1, eq::Shape::highShelf, 4500, std::round (high (m)));
    if (m.decay.known())
    {
        Shape shape;
        shape.set (s, 48000);
        const double middle = (shape.seconds (500) + shape.seconds (1000)) / 2;
        s.decay = std::round (100 * s.decay * decay (way, m) / middle) / 100;
    }
    return s;
}

// How fast the sound falls

static double middle (std::vector<double> v, double at)
{
    if (v.empty()) return 0;
    const auto k = (size_t) (at * (double) (v.size() - 1));
    std::nth_element (v.begin(), v.begin() + (long) k, v.end());
    return v[k];
}

static std::vector<double> falling (const std::vector<double>& level, double step)
{
    std::vector<double> found;
    const double floor = middle (level, 0.01) + 4, loud = middle (level, 0.95) - 25;
    for (size_t from = 1; from + 6 < level.size();)
    {
        size_t last = from;
        double least = level[from];
        for (size_t t = from + 1; t < level.size() && level[t] < least + 2.5 && level[t] <= level[from]; ++t)
            if (level[t] < least) { least = level[t]; last = t; }
        while (last > from && level[last] < floor) --last;
        if (level[from] > loud && level[from] - level[last] >= 10)
        {
            const size_t begin = from + (last - from) / 2;
            double sx = 0, sy = 0, sxx = 0, sxy = 0, syy = 0, n = 0;
            for (size_t t = begin; t <= last; ++t)
            {
                const double x = (double) (t - begin) * step, y = level[t];
                sx += x; sy += y; sxx += x * x; sxy += x * y; syy += y * y; ++n;
            }
            const double xx = n * sxx - sx * sx, xy = n * sxy - sx * sy, yy = n * syy - sy * sy;
            if (n >= 7 && level[begin] - level[last] >= 3 && xy < 0 && xy * xy > 0.8 * xx * yy) found.push_back (-60 * xx / xy);
        }
        from = std::max (last, from + 1);
    }
    return found;
}

Advice advise (const std::vector<float>& sound, double rate, const std::atomic<int>& turn, int mine)
{
    Advice a;
    const int length = rate > 100000 ? 8192 : rate > 50000 ? 4096 : 2048, hop = length / 8;
    const size_t frames = sound.size() / 2;
    if ((int) frames < 4 * length) return a;
    const double step = hop / rate, spacing = rate / length;
    const Fft fft (length);
    std::vector<double> window ((size_t) length);
    for (int i = 0; i < length; ++i) window[(size_t) i] = 0.5 - 0.5 * std::cos (2 * std::numbers::pi * i / length);
    constexpr size_t parts = 72;
    std::array<int, parts + 1> edge;
    for (size_t k = 0; k <= parts; ++k) edge[k] = std::min (length / 2, (int) std::lround (130 * std::exp2 ((double) k / 12) / spacing));
    std::array<std::vector<double>, Advice::bands> level;
    std::array<double, parts> before {}, prior {};
    std::vector<double> flux;
    std::vector<Complex> work ((size_t) length);
    double loudest = -200, top = 0, sum = 0, high = 0, mid = 0;
    long long counted = 0;
    for (float v : sound) top = std::max (top, (double) std::abs (v));
    for (size_t i = 0; i + 1 < sound.size(); i += 2)
    {
        const double p = (double) sound[i] * sound[i] + (double) sound[i + 1] * sound[i + 1];
        if (p < top * top * 1e-5) continue;
        sum += p / 2;
        ++counted;
    }
    a.crest = counted > 0 ? 10 * std::log10 (top * top / (sum / (double) counted)) : 0;
    for (size_t at = 0, t = 0; at + (size_t) length <= frames; at += (size_t) hop, ++t)
    {
        if (t % 256 == 0 && turn != mine) return a;
        for (size_t i = 0; i < (size_t) length; ++i) work[i] = Complex (sound[2 * (at + i)], sound[2 * (at + i) + 1]) * window[i];
        fft.forward (work.data());
        const auto power = [&] (double from, double to)
        {
            double p = 1e-20;
            const int low = std::max (1, (int) std::lround (from / spacing)), end = std::max (low + 1, std::min (length / 2, (int) std::lround (to / spacing)));
            for (int i = low; i < end && i < length / 2; ++i) p += std::norm (work[(size_t) i]) + std::norm (work[(size_t) (length - i)]);
            return p;
        };
        for (size_t b = 0; b < Advice::bands; ++b) level[b].push_back (power (Advice::hertz[b] / std::sqrt (2), Advice::hertz[b] * std::sqrt (2)));
        high += power (4000, 14000);
        mid += power (250, 2000);
        std::array<double, parts> now;
        for (size_t k = 0; k < parts; ++k) { now[k] = 10 * std::log10 (power (edge[k] * spacing, edge[k + 1] * spacing)); loudest = std::max (loudest, now[k]); }
        double rise = 0;
        if (t > 1) for (size_t k = 0; k < parts; ++k) 
        {
            const double was = std::max ({ prior[k > 0 ? k - 1 : 0], prior[k], prior[std::min (parts - 1, k + 1)], loudest - 50 });
            rise += std::clamp (now[k] - was, 0.0, 20.0) / parts;
        }
        flux.push_back (rise);
        prior = before;
        before = now;
    }
    a.bright = 10 * std::log10 (high / mid);

    int notes = 0;
    const int reach = std::max (1, (int) std::lround (0.045 / step)), wide = (int) std::lround (0.5 / step), n = (int) flux.size();
    const auto peaks = [&]
    {
        std::vector<double> all;
        for (int t = 1; t + 1 < n; ++t) if (flux[(size_t) t] > 0.45 && flux[(size_t) t] >= flux[(size_t) t - 1] && flux[(size_t) t] > flux[(size_t) t + 1]) all.push_back (flux[(size_t) t]);
        return all;
    }();
    const double fair = 0.2 * middle (peaks, 0.95);
    for (int t = 0; t < n; ++t)
    {
        const auto from = flux.begin() + std::max (0, t - reach), to = flux.begin() + std::min (n, t + reach + 1);
        if (std::max_element (from, to) != flux.begin() + t) continue;
        const std::vector<double> around (flux.begin() + std::max (0, t - wide), flux.begin() + std::min (n, t + wide + 1));
        if (flux[(size_t) t] > std::max (fair, 0.45 + 1.7 * middle (around, 0.5))) ++notes;
    }
    a.pace = notes / ((double) frames / rate);

    for (size_t b = 0; b < Advice::bands; ++b)
    {
        const int blur = b < 2 ? 3 : 2;
        std::vector<double> calm (level[b].size());
        for (int t = 0; t < (int) calm.size(); ++t)
        {
            double p = 0;
            int c = 0;
            for (int k = std::max (0, t - blur); k <= std::min ((int) calm.size() - 1, t + blur); ++k, ++c) p += level[b][(size_t) k];
            calm[(size_t) t] = 10 * std::log10 (p / c);
        }
        const auto times = falling (calm, step);
        a.falls[b] = (int) times.size();
        a.old[b] = times.size() >= 4 ? middle (times, 0.4) : 0;
    }
    std::vector<double> known;
    for (size_t b = 2; b < 6; ++b) if (a.old[b] > 0) known.push_back (a.old[b]);
    a.rings = middle (known, 0.5);
    a.heard = ! known.empty();
    for (size_t b = 0; b < Advice::bands; ++b) if (a.old[b] <= 0) a.old[b] = a.rings;
    a.ready = true;
    return a;
}
}
