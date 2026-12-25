#include "DeEsser.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <utility>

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
    reach = EvenLows::reach (500, rate);
    fall = std::exp (-1 / (0.00036 * rate));
    slow = 1 - std::exp (-1 / (0.003 * rate));
    ease = 1 - std::exp (-1 / (0.00495 * rate));
    window = std::max (1, (int) std::round (0.0034 * rate));
    spans = { std::max (1, (int) std::round (0.00786 * rate)), std::max (1, (int) std::round (0.00238 * rate)) };
    for (auto& c : channel)
    {
        c.line.assign ((size_t) (std::ceil (longest * rate / 1000) + reach) + 2, 0);
        c.held.assign (c.line.size(), 0);
        c.lows.prepare (rate, reach);
        c.highest.prepare (window + 1);
        for (size_t i = 0; i < 2; ++i) c.smooth[i].prepare (spans[i] + 1);
        c.shelf.prepare (rate);
    }
    thumpHeld.assign (channel[0].line.size(), 0);
    shaper.prepare (rate, (int) channel[0].line.size());
    shapedLow = shapedThumps = 0;
    set (now);
    reset();
}

void DeEsser::reset()
{
    for (auto& c : channel)
    {
        c.filter = {};
        c.balance = {};
        c.bottom = {};
        c.highest.reset();
        for (size_t i = 0; i < 2; ++i) c.smooth[i].reset (spans[i], 0);
        c.shelf.reset();
        c.lows.reset();
        std::fill (c.held.begin(), c.held.end(), 0.0);
        std::fill (c.line.begin(), c.line.end(), 0.0);
        c.top = c.bright = c.body = c.sharp = c.eased = 0;
    }
    std::fill (thumpHeld.begin(), thumpHeld.end(), 0.0);
    shaper.reset();
    stuck = {};
    thumpParts = {};
    thumpLow = thumpBody = thumpNow = 0;
    thumpWaits = 0;
    head = 0;
}

void DeEsser::set (const Settings& s)
{
    now = s;
    now.high = std::max (now.high, now.low * 1.05);
    stand = 0.9 * std::pow (10, now.contrast / 10);
    if (channel[0].line.empty()) return;
    if (now.low != shapedLow || now.high != shapedHigh) shape();
    if (now.thumpsBelow != shapedThumps)
    {
        shapedThumps = now.thumpsBelow;
        constexpr double first = 0.541196, second = 1.306563;
        thumpFilters = { Cook::highCut (0.6 * shapedThumps, first, rate), Cook::highCut (0.6 * shapedThumps, second, rate), Cook::lowCut (1.6 * shapedThumps, first, rate), Cook::lowCut (1.6 * shapedThumps, second, rate) };
        thumpWarp = std::tan (std::numbers::pi * 1.3 * shapedThumps / rate);
    }
    if (std::exchange (shapes, now.shaping > 0) != shapes) shaper.reset();
    shaper.aim (now.colour, std::max (-72.0, now.threshold), now.low, now.high);
    late = now.ahead ? (int) std::round (longest * rate / 1000) : 0;
    early = now.ahead ? std::min (late, (int) std::round (now.look * rate / 1000)) : 0;
    for (auto& c : channel) c.lows.set (now.low / 4);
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

// Thumps: a burst of lows that stands far above the rest of the voice

double DeEsser::thump (double key)
{
    const double low = thumpParts[1].next (thumpParts[0].next (key, thumpFilters[0]), thumpFilters[1]), body = thumpParts[3].next (thumpParts[2].next (key, thumpFilters[2]), thumpFilters[3]);
    const double pace = 1 - std::exp (-1 / (0.006 * rate));
    thumpLow += pace * (low * low - thumpLow);
    thumpBody += pace * (body * body - thumpBody);
    const double level = 10 * std::log10 (thumpLow + 1e-12) + 3.01, ahead = level - (10 * std::log10 (thumpBody + 1e-12) + 3.01) - now.thumpsMargin;
    const double wanted = std::min (now.thumps, 1.5 * std::max (0.0, ahead)) * std::clamp ((level + 54) / 12, 0.0, 1.0);
    if (wanted >= thumpNow)
    {
        thumpNow += (1 - std::exp (-1 / (0.002 * rate))) * (wanted - thumpNow);
        thumpWaits = (int) (0.03 * rate);
    }
    else if (--thumpWaits < 0) thumpNow = wanted + (thumpNow - wanted) * std::exp (-1 / (0.03 * rate));
    if (wanted == 0 && thumpNow < 1e-4) thumpNow = 0;
    return thumpNow;
}

DeEsser::Seen DeEsser::next (double* io, const double* key, int channels)
{
    sense (io, key, channels, 1);
    return act (io, channels);
}

// Several pairs of speakers

DeEsser::Seen DeEsser::next (std::vector<DeEsser>& all, double* const* io, const double* const* key, const int* channels, const Bond& bond)
{
    for (size_t g = 0; g < all.size(); ++g) all[g].sense (io[g], key[g], channels[g], bond.pairs());
    for (int ring = 0; ring < 2; ++ring)
    {
        const double share = bond.amount (ring);
        if (share <= 0) continue;
        double top = 0, thump = 0;
        Shaper::Set tops {};
        for (size_t g = 0; g < all.size(); ++g)
        {
            auto& one = all[g];
            if (! bond.member (ring, g, one.role == Bond::Part::joins)) continue;
            for (int c = 0; c < channels[g]; ++c) top = std::max (top, one.goal[c]);
            for (int c = 0; c < channels[g] && one.shapes; ++c) for (size_t k = 0; k < tops.size(); ++k) tops[k] = std::max (tops[k], one.shaper.goal[(size_t) c][k]);
            thump = std::max (thump, one.thumpGoal);
        }
        for (size_t g = 0; g < all.size(); ++g)
        {
            auto& one = all[g];
            if (! bond.member (ring, g, one.role == Bond::Part::joins)) continue;
            for (int c = 0; c < channels[g]; ++c) one.goal[c] += share * (top - one.goal[c]);
            for (int c = 0; c < channels[g] && one.shapes; ++c) for (size_t k = 0; k < tops.size(); ++k) { auto& v = one.shaper.goal[(size_t) c][k]; v += share * (tops[k] - v); }
            one.thumpGoal += share * (thump - one.thumpGoal);
        }
    }
    Seen seen;
    for (size_t g = 0; g < all.size(); ++g)
    {
        auto& one = all[g];
        const auto was = one.act (io[g], channels[g]);
        if (one.role == Bond::Part::idle) continue;
        seen.down = std::max (seen.down, was.down);
        seen.level = std::max (seen.level, was.level);
        seen.thump = std::max (seen.thump, was.thump);
        seen.ear += was.ear;
    }
    return seen;
}

void DeEsser::sense (const double* io, const double* key, int channels, double pairing)
{
    const double drive = std::exp (now.side * 0.11512925464970229);
    const bool wide = channels == 2, coded = wide && now.only != 0;
    const double other = std::abs (now.only);
    double hears[2] { key[0], wide ? key[1] : 0 };
    if (wide)
    {
        const double m = (key[0] + key[1]) / 2, s = (key[0] - key[1]) / 2;
        if (coded) hears[0] = hears[1] = now.only > 0 ? m : m + other * (s - m);
        else for (double& h : hears) h += now.link * pairing * (m - h);
    }
    for (int i = 0; i < channels; ++i) goal[i] = wanted (channel[(size_t) i], hears[i] * drive, ears[i]);
    if (shapes) for (int i = 0; i < channels; ++i) shaper.hear (i, hears[i] * drive, goal[i] > 0, now.shaping, now.range);
    thumps = now.thumps > 0 || thumpNow > 0;
    thumpGoal = thumps ? thump (wide ? (io[0] + io[1]) / 2 : io[0]) : 0;
}

DeEsser::Seen DeEsser::act (double* io, int channels)
{
    Seen seen;
    double filtered[2] { ears[0], ears[1] }, dry[2] {}, down[2] {}, whole[2] {};
    const bool wide = channels == 2, coded = wide && now.only != 0;
    const double other = std::abs (now.only);
    const size_t size = channel[0].line.size();
    const auto back = [&] (int by) { return ((size_t) head + size - (size_t) by) % size; };
    for (int i = 0; i < channels; ++i)
    {
        auto& c = channel[(size_t) i];
        const double target = goal[i];
        seen.ear += filtered[i] / channels;
        seen.level = std::max (seen.level, c.top > 1e-5 ? 20 * std::log10 (c.top) : -100);
        c.eased += ease * (target - c.eased);
        if (target == 0 && c.eased < 1e-4) c.eased = 0;
        c.held[(size_t) head] = c.smooth[1].next (c.smooth[0].next (c.eased));
        c.line[(size_t) head] = io[i];
        whole[i] = c.held[back (late - early + wait())];
        down[i] = whole[i] * (1 - (shapes ? now.shaping : 0));
        dry[i] = c.line[back (late + wait())];
        const double low = c.lows.next (c.line[back (late)]);
        filtered[i] = now.listen ? filtered[i] : low;
        seen.down = std::max (seen.down, down[i]);
    }
    even = std::max (down[0], down[1]);
    std::array<Shaper::Set, 2> found {};
    if (shapes)
    {
        for (int i = 0; i < channels; ++i) found[(size_t) i] = shaper.delay (i, late - early + wait());
        shaper.turn();
        stuck = found[0];
        if (wide) for (size_t k = 0; k < stuck.size(); ++k) stuck[k] = std::max (stuck[k], found[1][k]);
        for (double v : stuck) seen.down = std::max (seen.down, v);
    }
    if (thumps)
    {
        thumpHeld[(size_t) head] = thumpGoal;
        const int whole = late + wait();
        seen.thump = thumpHeld[back (whole - std::min (whole, (int) (0.015 * rate)))];
    }
    else thumpHeld[(size_t) head] = 0;
    head = (head + 1) % (int) size;
    lately = role == Bond::Part::idle ? 0 : std::max (seen.down, seen.thump);
    if (role == Bond::Part::idle)
    {
        for (int i = 0; i < channels; ++i) io[i] = now.removed || now.listen || now.caught ? 0 : dry[i];
        return seen;
    }
    double out[2] { dry[0], dry[1] }, low[2] { filtered[0], filtered[1] };
    if (coded)
        for (auto* v : { out, low })
        {
            const double a = v[0], b = v[1];
            v[0] = (a + b) / 2;
            v[1] = (a - b) / 2;
        }
    for (int i = 0; i < channels; ++i)
    {
        double gain = std::exp (-down[i] * 0.11512925464970229);
        if (coded && (now.only > 0) == (i == 1)) gain += (1 - gain) * other;
        if (now.caught) out[i] *= now.range > 0 ? std::min (1.0, 4 * whole[i] / now.range) * (coded && (now.only > 0) == (i == 1) ? 1 - other : 1) : 0;
        else if (now.cut == Cut::highs) out[i] += (gain - 1) * (out[i] - low[i]);
        else out[i] = now.cut == Cut::highsNow ? channel[(size_t) i].shelf.next (out[i], gain, now.low * 0.2528 * std::exp (-down[i] * 0.0298)) : out[i] * gain;
        if (shapes && ! now.caught)
        {
            auto& f = found[(size_t) i];
            if (coded && (now.only > 0) == (i == 1)) for (double& v : f) v *= 1 - other;
            out[i] = shaper.act (i, out[i], f);
        }
    }
    if (coded)
    {
        const double m = out[0], s = out[1];
        out[0] = m + s;
        out[1] = m - s;
    }
    if (now.thumps > 0 && ! now.caught)
    {
        const double a = std::exp (-seen.thump * 0.057564627324851145), k = std::numbers::sqrt2;
        const SvfCoefficients shelf { thumpWarp / std::sqrt (a), k, 1, k * (a - 1), a * a - 1 };
        for (int i = 0; i < channels; ++i) out[i] = channel[(size_t) i].bottom.tick (out[i], shelf);
    }
    for (int i = 0; i < channels; ++i) io[i] = now.listen ? filtered[i] : now.removed && ! now.caught ? dry[i] - out[i] : out[i];
    return seen;
}
}
