#include "DeEsser.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace openwork::deesser
{
double depth (double level, double threshold, double range)
{
    if (threshold < -200) return level > -90 ? range : 0;
    return range * std::clamp ((level - threshold) / std::max (1.0, -threshold), 0.0, 1.0);
}

double balanced (double ahead, double level, double range)
{
    return range * std::clamp (ahead / 18, 0.0, 1.0) * std::clamp ((level + 72) / 12, 0.0, 1.0);
}

void DeEsser::prepare (double r)
{
    rate = r;
    fall = std::exp (-1 / (0.00036 * rate));
    slow = 1 - std::exp (-1 / (0.003 * rate));
    ease = 1 - std::exp (-1 / (0.00495 * rate));
    window = std::max (1, (int) std::round (0.0034 * rate));
    spans = { std::max (1, (int) std::round (0.00786 * rate)), std::max (1, (int) std::round (0.00238 * rate)) };
    for (auto& c : channel)
    {
        c.line.assign ((size_t) std::ceil (longest * rate / 1000) + 2, 0);
        c.highest.prepare (window + 1);
        for (size_t i = 0; i < 2; ++i) c.smooth[i].prepare (spans[i] + 1);
        c.shelf.prepare (rate);
    }
    shapedLow = 0;
    set (now);
    reset();
}

void DeEsser::reset()
{
    for (auto& c : channel)
    {
        c.filter = {};
        c.balance = {};
        c.highest.reset();
        for (size_t i = 0; i < 2; ++i) c.smooth[i].reset (spans[i], 0);
        c.shelf.reset();
        std::fill (c.line.begin(), c.line.end(), 0.0);
        c.top = c.bright = c.body = c.sharp = c.eased = 0;
    }
    head = 0;
}

void DeEsser::set (const Settings& s)
{
    now = s;
    now.high = std::max (now.high, now.low * 1.05);
    stand = 0.9 * std::pow (10, now.contrast / 10);
    if (channel[0].line.empty()) return;
    if (now.low != shapedLow || now.high != shapedHigh) shape();
    late = (int) std::round (now.look * rate / 1000);
}

// The band: fourth-order edges, and a bell in the middle that grows as the band gets narrower

void DeEsser::shape()
{
    shapedLow = now.low;
    shapedHigh = now.high;
    constexpr double flat = std::numbers::sqrt2 / 2;
    sides = { Cook::lowCut (1.359 * now.low, flat, rate), Cook::highCut (1.359 * now.low, flat, rate), Cook::lowCut (197, flat, rate), Cook::highCut (0.283 * now.low, flat, rate) };
    const auto cook = [this] (Analogue a, double hz) { const auto b = match (a, 2 * std::numbers::pi * std::min (hz, 0.49 * rate) / rate); return Cook { b.b0, b.b1, b.b2, b.a1, b.a2 }; };
    const double wide = std::log2 (now.high / now.low), rest = std::max (0.0, 1 - 0.49 * wide), boost = 24.8 * rest * rest;
    const double q = std::exp (2.33 - 1.5 * wide - 1.15 * wide * wide), a = std::pow (10, boost / 40);
    constexpr double first = 1 / 0.541196, second = 1 / 1.306563;
    filters = { cook ({ 1, 0, 0, 1, first, 1 }, now.low), cook ({ 1, 0, 0, 1, second, 1 }, now.low), Cook {}, Cook {}, Cook {} };
    if (! open())
    {
        filters[2] = cook ({ 0, 0, 1, 1, first, 1 }, now.high);
        filters[3] = cook ({ 0, 0, 1, 1, second, 1 }, now.high);
    }
    if (boost > 0.01) filters[4] = cook ({ 1, a / q, 1, 1, 1 / (a * q), 1 }, std::sqrt (now.low * now.high));
}

double DeEsser::heard (double hz) const
{
    double sum = 0;
    for (const auto& f : filters) sum += f.decibels (hz, rate);
    return sum;
}

double DeEsser::wanted (Channel& c, double key, double& filtered)
{
    double v = key;
    for (size_t i = 0; i < 4; ++i) v = c.filter[i].next (v, filters[i]);
    filtered = v;
    const double bright = c.balance[1].next (c.balance[0].next (key, sides[0]), sides[1]), body = c.balance[3].next (c.balance[2].next (key, sides[2]), sides[3]);
    c.bright += slow * (bright * bright - c.bright);
    c.body += slow * (body * body - c.body);
    c.top = std::max (std::abs (c.filter[4].next (v, filters[4])), c.top * fall);
    c.sharp += slow * (v * v - c.sharp);
    if (now.relative)
    {
        const double level = c.sharp > 1e-12 ? 10 * std::log10 (c.sharp) + 3.01 : -120, body = c.body > 1e-12 ? 10 * std::log10 (c.body) + 3.01 : -120;
        return c.highest.next (balanced (level - std::max (body, -80.0) - now.contrast, level, now.range), window);
    }
    const double held = c.highest.next (depth (c.top > 1e-6 ? 20 * std::log10 (c.top) : -120, now.threshold, now.range), window);
    return now.voice && c.bright < stand * c.body ? 0 : held;
}

DeEsser::Seen DeEsser::next (double* io, const double* key, int channels)
{
    Seen seen;
    double need[2] {}, filtered[2] {}, dry[2] {}, down[2] {};
    const double drive = std::exp (now.side * 0.11512925464970229);
    const bool coded = channels == 2 && now.target != Target::stereo;
    double hears[2] { key[0], channels > 1 ? key[1] : 0 };
    if (coded) hears[0] = hears[1] = (now.target == Target::mid ? key[0] + key[1] : key[0] - key[1]) / 2;
    for (int i = 0; i < channels; ++i)
    {
        auto& c = channel[(size_t) i];
        need[i] = wanted (c, hears[i] * drive, filtered[i]);
        seen.ear += filtered[i] / channels;
        seen.level = std::max (seen.level, c.top > 1e-5 ? 20 * std::log10 (c.top) : -100);
    }
    const double most = std::max (need[0], need[1]);
    const size_t size = channel[0].line.size(), from = ((size_t) head + size - (size_t) late) % size;
    for (int i = 0; i < channels; ++i)
    {
        auto& c = channel[(size_t) i];
        c.line[(size_t) head] = io[i];
        dry[i] = c.line[from];
        const double target = coded ? most : need[i] + now.link * (most - need[i]);
        c.eased += ease * (target - c.eased);
        if (target == 0 && c.eased < 1e-4) c.eased = 0;
        down[i] = c.smooth[1].next (c.smooth[0].next (c.eased));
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
    for (int i = 0; i < channels; ++i)
    {
        const double gain = std::exp (-down[i] * 0.11512925464970229);
        if (now.caught) out[i] *= now.range > 0 ? std::min (1.0, 4 * down[i] / now.range) : 0;
        else out[i] = now.band ? channel[(size_t) i].shelf.next (out[i], gain, now.low * 0.2528 * std::exp (-down[i] * 0.0298)) : out[i] * gain;
    }
    if (coded)
    {
        const double m = out[0], s = out[1];
        out[0] = m + s;
        out[1] = m - s;
    }
    for (int i = 0; i < channels; ++i) io[i] = now.listen ? filtered[i] : now.removed && ! now.caught ? dry[i] - out[i] : out[i];
    return seen;
}
}
