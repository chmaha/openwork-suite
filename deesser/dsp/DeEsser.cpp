#include "DeEsser.h"

namespace openwork::deesser
{
double depth (double level, double threshold, double range)
{
    return range * std::clamp ((level - threshold) / std::max (1.0, -threshold), 0.0, 1.0);
}

void DeEsser::prepare (double r)
{
    rate = r;
    fall = std::exp (-1 / (0.002 * rate));
    slow = 1 - std::exp (-1 / (0.003 * rate));
    span = std::max (1, (int) (glide / 2000 * rate));
    const int most = (int) std::ceil (longest * rate / 1000) + 1;
    for (auto& c : channel)
    {
        c.line.assign ((size_t) most + 1, 0);
        c.highest.prepare (most + (int) (0.01 * rate));
        for (auto& b : c.smooth) b.prepare (span + 1);
    }
    late = -1;
    set (now);
    reset();
}

void DeEsser::reset()
{
    for (auto& c : channel)
    {
        c.filter = {};
        c.highest.reset();
        for (auto& b : c.smooth) b.reset (span, 0);
        c.shelf.reset();
        std::fill (c.line.begin(), c.line.end(), 0.0);
        c.top = c.band = c.all = 0;
    }
    head = 0;
}

void DeEsser::set (const Settings& s)
{
    now = s;
    now.high = std::max (now.high, now.low * 1.1);
    filters = { Cook::lowCut (now.low, 0.541196, rate), Cook::lowCut (now.low, 1.306563, rate), Cook::highCut (now.high, 0.541196, rate), Cook::highCut (now.high, 1.306563, rate) };
    for (auto& c : channel) c.shelf.prepare (now.low * 0.7, rate);
    if (channel[0].line.empty()) return;
    const int wantedLate = (int) std::round (now.look * rate / 1000);
    if (wantedLate == late) return;
    late = wantedLate;
    window = late + (int) (0.002 * rate);
}

double DeEsser::heard (double hz) const
{
    double sum = 0;
    for (size_t i = 0; i < (now.high < 19900 ? 4 : 2); ++i) sum += filters[i].decibels (hz, rate);
    return sum;
}

double DeEsser::wanted (Channel& c, double key, double& filtered)
{
    double v = key;
    for (size_t i = 0; i < (now.high < 19900 ? 4 : 2); ++i) v = c.filter[i].next (v, filters[i]);
    filtered = v;
    c.top = std::max (std::abs (v), c.top * fall);
    c.band += slow * (v * v - c.band);
    c.all += slow * (key * key - c.all);
    const double level = c.top > 1e-6 ? 20 * std::log10 (c.top) : -120;
    double amount = depth (level, now.threshold, now.range);
    if (now.voice && amount > 0)
    {
        const double share = std::clamp ((c.band / (c.all + 1e-12) - 0.3) / 0.2, 0.0, 1.0);
        amount *= share * share * (3 - 2 * share);
    }
    return amount;
}

DeEsser::Seen DeEsser::next (double* io, const double* key, int channels)
{
    Seen seen;
    double need[2] {}, filtered[2] {}, dry[2] {}, down[2] {};
    const double drive = std::exp (now.side * 0.11512925464970229);
    const bool coded = channels == 2 && now.target != Target::stereo;
    for (int i = 0; i < channels; ++i)
    {
        auto& c = channel[(size_t) i];
        need[i] = wanted (c, key[i] * drive, filtered[i]);
        seen.level = std::max (seen.level, c.top > 1e-5 ? 20 * std::log10 (c.top) : -100);
    }
    const double most = std::max (need[0], need[1]);
    const size_t size = channel[0].line.size(), from = ((size_t) head + size - (size_t) late) % size;
    for (int i = 0; i < channels; ++i)
    {
        auto& c = channel[(size_t) i];
        c.line[(size_t) head] = io[i];
        dry[i] = c.line[from];
        const double held = c.highest.next (coded ? most : need[i] + now.link * (most - need[i]), window);
        down[i] = c.smooth[1].next (c.smooth[0].next (held));
        seen.down = std::max (seen.down, down[i]);
    }
    head = (head + 1) % (int) size;
    double out[2] { dry[0], dry[1] };
    if (coded)
    {
        out[0] = (dry[0] + dry[1]) / 2;
        out[1] = (dry[0] - dry[1]) / 2;
        down[now.target == Target::mid ? 1 : 0] = 0;
    }
    for (int i = 0; i < channels; ++i) out[i] = now.band ? channel[(size_t) i].shelf.next (out[i], -down[i]) : out[i] * std::exp (-down[i] * 0.11512925464970229);
    if (coded)
    {
        const double m = out[0], s = out[1];
        out[0] = m + s;
        out[1] = m - s;
    }
    for (int i = 0; i < channels; ++i) io[i] = now.listen ? filtered[i] : now.removed ? dry[i] - out[i] : out[i];
    return seen;
}
}
