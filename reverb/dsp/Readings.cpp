#include "Readings.h"
#include <memory>
#include <numbers>

namespace openwork::reverb
{
Settings Readings::bare (Settings s)
{
    s.mix = 1;
    s.wet = s.dry = s.feed = s.lean = s.predelay = s.ducking = s.focus = s.movement = 0;
    s.trim = 1;
    s.hold = 250;
    s.gate = s.freeze = s.idle = false;
    return s;
}

double Readings::mixed (const Settings& s) const
{
    const auto power = [] (double db) { return std::pow (10, db / 10); };
    const double angle = s.mix * std::numbers::pi / 2, wet = std::pow (std::sin (angle), 2) * power (s.wet + s.feed), dry = std::pow (std::cos (angle), 2) * power (s.dry);
    const double at = std::clamp (window - s.predelay, 0.0, (double) window);
    const auto i = std::min ((size_t) at, (size_t) window - 1);
    const double before = sum[i] + (sum[i + 1] - sum[i]) * (at - (double) i);
    return 10 * std::log10 ((dry + wet * before + 1e-30) / (wet * (all - before) + 1e-30));
}

// One octave of a response

static std::vector<double> octave (std::vector<double> y, double hz, double rate)
{
    const double w = 2 * std::numbers::pi * hz / rate, a = std::sin (w) * (std::numbers::sqrt2 - 1 / std::numbers::sqrt2) / (2 * 0.62), a0 = 1 + a, a1 = -2 * std::cos (w), a2 = 1 - a;
    for (int k = 0; k < 3; ++k)
    {
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        for (auto& v : y)
        {
            const double x = v, out = (a * x - a * x2 - a1 * y1 - a2 * y2) / a0;
            x2 = x1;
            x1 = x;
            y2 = y1;
            y1 = out;
            v = out;
        }
    }
    return y;
}

static double slope (const std::vector<double>& rest, double from, double to, double rate)
{
    double sx = 0, sy = 0, sxx = 0, sxy = 0, n = 0;
    for (size_t i = 0; i < rest.size(); i += 16)
    {
        const double level = 10 * std::log10 (rest[i] / rest[0] + 1e-30), t = (double) i / rate;
        if (level > from) continue;
        if (level < to) break;
        sx += t;
        sy += level;
        sxx += t * t;
        sxy += t * level;
        ++n;
    }
    const double down = n * sxy - sx * sy;
    return n > 2 && down < 0 ? -60 * (n * sxx - sx * sx) / down : 0;
}

Readings read (const Settings& given, const std::atomic<int>& turn, int mine)
{
    Readings r;
    constexpr double rate = 48000;
    constexpr int block = 480;
    const auto s = Readings::bare (given);
    Shape shape;
    shape.set (s, rate);
    double longest = 0;
    for (double hz : { 125, 250, 500, 1000, 2000, 4000 }) longest = std::max (longest, shape.seconds (hz));
    const auto length = (size_t) (rate * std::min (14.0, 0.5 + 0.7 * longest)) / block * block;
    std::array<std::vector<double>, 2> sound { std::vector<double> (length), std::vector<double> (length) };
    sound[0][0] = sound[1][0] = 1;
    auto reverb = std::make_unique<Reverb>();
    reverb->set (s);
    reverb->prepare (rate);
    for (size_t at = 0; at < length; at += block)
    {
        if (turn != mine) return r;
        reverb->process (&sound[0][at], &sound[1][at], block);
    }
    const auto loud = [&] (size_t i) { return std::max (std::abs (sound[0][i]), std::abs (sound[1][i])); };
    double top = 0;
    for (size_t i = 0; i < length; ++i) top = std::max (top, loud (i));
    if (! (top > 0)) return r;
    size_t first = 0;
    while (loud (first) < 0.1 * top) ++first;
    r.first = 1000 * (double) first / rate;

    constexpr std::array<double, 5> hertz { 125, 250, 500, 1000, 4000 };
    std::array<double, 5> times {};
    for (size_t b = 0; b < hertz.size(); ++b)
    {
        if (turn != mine) return r;
        std::vector<double> rest (length);
        for (const auto& side : sound)
        {
            const auto y = octave (side, hertz[b], rate);
            for (size_t i = 0; i < length; ++i) rest[i] += y[i] * y[i];
        }
        const auto part = [&] (size_t k) { double e = 0; for (size_t i = length * k / 4; i < length * (k + 1) / 4; ++i) e += rest[i]; return e; };
        const double before = part (2), last = part (3);
        if (last < before) rest[length - 1] += last * last / (before - last);
        for (size_t i = length - 1; i-- > 0;) rest[i] += rest[i + 1];
        times[b] = slope (rest, -5, -35, rate);
        if (b != 2 && b != 3) continue;
        r.early += slope (rest, 0, -10, rate) / 2;
        std::vector<double> one (9600);
        one[0] = 1;
        double whole = 0;
        for (double v : octave (one, hertz[b], rate)) whole += 2 * v * v;
        for (int t = 0; t <= Readings::window; ++t) r.sum[(size_t) t] += (rest[0] - rest[std::min (length - 1, (size_t) (t * rate / 1000))]) / whole / 2;
        r.all += rest[0] / whole / 2;
    }
    const double middle = times[2] + times[3];
    r.decay = middle / 2;
    r.bass = (times[0] + times[1]) / middle;
    r.treble = 2 * times[4] / middle;
    r.ready = middle > 0 && r.all > r.sum[Readings::window];
    return r;
}
}
