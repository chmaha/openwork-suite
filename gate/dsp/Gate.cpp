#include "Gate.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace openwork::gate
{
namespace
{
constexpr double toLog = 8.685889638065037, toLinear = 1 / toLog;
double decibels (double x) { return x > 1e-7 ? toLog * std::log (x) : -140; }
double pole (double seconds, double rate) { return seconds * rate < 0.2 ? 0 : std::exp (-1 / (seconds * rate)); }
double rounded (double over, double width) { return over <= 0 ? 0 : over < width ? over * over / (2 * width) : over - width / 2; }
}

// Curve: the change in dB for a steady level

double curve (const Settings& s, double level, bool open)
{
    const auto& y = styles[(size_t) s.style].style;
    const double slope = s.ratio - 1, over = level - s.threshold;
    if (y.kind == Kind::raise) return std::min (s.range, slope * rounded (over + s.knee / 2, s.knee));
    if (y.kind == Kind::duck) return -std::min (s.range, slope * rounded (over, s.knee));
    if (open) return y.lead;
    return std::max (-s.range, y.lead - slope * (1 + s.knee / y.steeper) * rounded (-over, s.knee));
}

void Gate::prepare (double r)
{
    outer = r;
    const auto most = (size_t) std::ceil (4 * (room + pause) * outer / 1000) + 2;
    for (auto& c : channel)
    {
        c.line.assign (most, 0);
        c.keys.assign (most, 0);
        c.highest.prepare ((int) std::ceil (4 * (longestHold / 1000 + 0.01) * outer));
    }
    arrange();
}

void Gate::arrange()
{
    stages = std::clamp (now.oversample, 0, 2);
    factor = 1 << stages;
    rate = outer * factor;
    shapedLow = shapedFirst = 0;
    steps = {};
    set (now);
    reset();
}

void Gate::reset()
{
    for (auto& c : channel)
    {
        std::fill (c.line.begin(), c.line.end(), 0.0);
        std::fill (c.keys.begin(), c.keys.end(), 0.0);
        c.highest.reset();
        c.filter = {};
        c.part = {};
        c.top = c.power = c.body = c.mild = c.slope = c.crisp = c.plain = c.last = c.long1 = c.long2 = 0;
        c.trail = c.loud = -140;
        c.roof = none;
        c.waiting = 0;
        c.open = false;
        const bool gated = styles[(size_t) now.style].style.kind == Kind::gate;
        c.first = c.second = gated ? curve (now, -140, false) : 0;
        if (styles[(size_t) now.style].style.linear) c.first = c.second = std::exp (c.first * toLinear);
        c.kept = c.second;
    }
    head = 0;
    share = { now.lowShare, now.highShare };
    for (int c = 0; c < 2; ++c)
    {
        dry[(size_t) c] = part (now.dry, now.dryBalance, c);
        wet[(size_t) c] = part (now.wet, now.wetBalance, c);
    }
}

double Gate::part (double level, double balance, int channel) const { return level <= -60 ? 0 : std::exp (level * toLinear) * (1 + (channel == 0 ? -std::max (0.0, balance) : std::min (0.0, balance))); }

void Gate::set (const Settings& s)
{
    now = s;
    now.style = std::clamp (now.style, 0, (int) styles.size() - 1);
    if (channel[0].line.empty()) return;
    if (std::clamp (now.oversample, 0, 2) != stages) return arrange();
    if (now.lowCut != shapedLow || now.highCut != shapedHigh || now.lowEdge != shapedFirst || now.highEdge != shapedLast) shape();
    const auto& y = styles[(size_t) now.style].style;
    if (shown >= 0 && shown != now.style)
    {
        const bool was = styles[(size_t) shown].style.linear;
        if (was != y.linear)
            for (auto& c : channel)
                for (auto* v : { &c.first, &c.second, &c.kept }) *v = was ? std::max (-140.0, decibels (*v)) : std::exp (*v * toLinear);
    }
    shown = now.style;
    late = behind (rate);
    early = now.ahead ? std::min (late, (int) std::round (now.look * rate / 1000)) : 0;
    if (! now.picks) judge (true);
    window = std::max (1, (int) std::round ((y.peak + y.held * now.hold / 1000) * rate));
    stay = (int) std::round ((y.wait + (y.careful ? now.hold / 1000 : 0)) * rate);
    fall = pole (y.fall, rate);
    rise = std::exp (-1 / (0.000031 * rate));
    mean = pole (y.mean, rate);
    ring = pole (0.005, rate);
    swell = pole (y.swell + y.swellMore * std::pow (now.attack / 1000, y.swellBend), rate);
    lag = pole (y.lag / (1 + y.lagLess * now.attack), rate);
    const double depth = std::min (now.range, 40 * (now.ratio - 1)), quicker = 1 - y.deeper * std::clamp ((depth - 70) / 30, 0.0, 1.0);
    up = pole (y.attack * now.attack / 1000, rate);
    down = pole (quicker * (y.base + y.release * now.release / 1000), rate);
    quick = pole (quicker * y.brief * (y.base + y.release * now.release / 1000), rate);
    grow = pole (0.08, rate);
    charge = pole (y.charge + y.chargeMore * std::sqrt (now.attack / 1000), rate);
    drag = pole (y.drag, rate);
}

// Listening: eighth-order edges, and a strong lift of the highs for voices

void Gate::shape()
{
    shapedLow = now.lowCut;
    shapedHigh = now.highCut;
    shapedFirst = now.lowEdge;
    shapedLast = now.highEdge;
    lows = now.lowCut > 10.01;
    highs = now.highCut < 21990;
    constexpr double q[] { 0.50979558, 0.60134489, 0.89997622, 2.56291545 };
    const auto cook = [this] (Analogue a, double hz) { return SvfCoefficients::from (match (a, 2 * std::numbers::pi * std::min (hz, 0.49 * rate) / rate)); };
    for (size_t i = 0; i < 4; ++i)
    {
        if (lows) filters[i] = cook ({ 1, 0, 0, 1, 1 / q[i], 1 }, now.lowCut);
        if (highs) filters[4 + i] = cook ({ 0, 0, 1, 1, 1 / q[i], 1 }, now.highCut);
    }
    parts[0] = cook ({ 0, 0, 1, 1, std::numbers::sqrt2, 1 }, now.lowEdge);
    parts[1] = cook ({ 1, 0, 0, 1, std::numbers::sqrt2, 1 }, std::max (now.lowEdge, now.highEdge));
    const double g = std::pow (10, 26.1 / 60), c = std::sqrt (g);
    filters[8] = cook ({ g * c, g, c, 1 / c, 1, c }, 4000);
    filters[9] = cook ({ 0, g, c, 0, 1, c }, 4000);
}

Gate::Heard Gate::level (Channel& c, double key, bool forced)
{
    const auto& y = styles[(size_t) now.style].style;
    double v = key;
    if (y.careful)
    {
        const double moved = std::abs (v - c.last) * rate / (2000 * std::numbers::pi);
        c.slope = std::max (moved, c.slope * ring);
        c.last = v;
    }
    if (y.bright)
    {
        const double lifted = c.filter[9].tick (c.filter[8].tick (v, filters[8]), filters[9]);
        c.crisp = std::max (std::abs (lifted), c.crisp * ring);
        c.plain = std::max (std::abs (v), c.plain * ring);
        v = lifted;
    }
    const double size = std::abs (v);
    c.top = size > c.top ? size + (c.top - size) * (y.bright ? 0 : rise) : c.top * fall;
    if (forced) c.top = std::max (c.top, 1.0);
    if (y.average)
    {
        const double top = c.highest.next (c.top, window), square = top * top;
        c.power = square + (c.power - square) * mean;
        return { decibels (std::sqrt (c.power)), decibels (top) };
    }
    return { decibels (c.highest.next (c.top, window)), -140, c.slope, std::max (0.0, c.crisp - c.plain) };
}

double Gate::change (Channel& c, const Heard& heard)
{
    double level = heard.level;
    const auto& y = styles[(size_t) now.style].style;
    double goal = 0;
    if (y.kind == Kind::gate)
    {
        bool ringing = false;
        if (y.average)
        {
            const double floor = std::min (c.trail, std::max (heard.raw, now.threshold - 30));
            c.trail = std::max (level, floor + (c.trail - floor) * lag);
            const double full = std::exp (c.trail * toLinear);
            if (full < c.mild) c.body *= full / c.mild;
            c.body = std::min (full, full + (c.body - full) * swell);
            c.mild = full;
            const double behind = decibels (c.body / full);
            level += behind;
            ringing = c.trail + behind >= now.threshold;
        }
        if (level >= now.threshold) { c.open = true; c.waiting = stay; }
        else if (c.open && level < now.threshold - y.gap && --c.waiting < 0) c.open = false;
        c.open = c.open || ringing;
        goal = curve (now, level, c.open);
        if (y.average && level > now.threshold) goal = std::min (y.past, (now.ratio - 1) * (level - now.threshold));
        c.long1 = c.open ? 1 + (c.long1 - 1) * grow : 0;
        c.long2 = c.open ? c.long1 + (c.long2 - c.long1) * grow : c.long2;
    }
    else
    {
        goal = curve (now, level, false);
        c.open = goal != 0;
    }
    if (y.linear) goal = std::exp (goal * toLinear);
    if (y.careful && c.open && level < now.threshold) goal = c.second;
    const bool forward = y.kind == Kind::duck ? goal < c.second : goal > c.second;
    if (forward)
    {
        double p = up;
        if (y.careful) p = pole (y.attack * now.attack / 1000 + 0.047 * std::pow (heard.slope, 0.4) + 0.6 * heard.crisp, rate);
        c.second = goal + (c.second - goal) * p;
        c.first = c.second;
        c.kept = c.second + (c.kept - c.second) * charge;
    }
    else if (y.store)
    {
        c.kept = c.second > c.kept && goal > c.kept ? c.second + (c.kept - c.second) * charge : goal + (c.kept - goal) * down;
        const double floor = std::max (goal, c.kept);
        c.second = floor + (c.second - floor) * quick;
    }
    else
    {
        const double from = y.linear ? std::exp (y.start * toLinear) : y.start;
        c.first = goal + (std::min (c.first, from) - goal) * drag;
        c.second = c.first + (std::min (c.second, from) - c.first) * (y.brief < 1 ? quick + (down - quick) * c.long2 : down);
    }
    if (std::abs (c.second - goal) < 1e-9 && ! y.store) c.second = goal;
    const double db = y.linear ? decibels (c.second) : c.second;
    return y.kind == Kind::raise ? db : std::min (0.0, db);
}

// A hit that is not wanted cannot raise the level the gate goes by

void Gate::judge (bool wanted)
{
    for (auto& c : channel) c.roof = wanted ? none : std::min (c.roof, c.loud);
}

void Gate::take (Seen& all, const Seen& one)
{
    if (std::abs (one.down) >= std::abs (all.down)) all.down = one.down;
    all.level = std::max (all.level, one.level);
}

void Gate::split (const double* io, const double* key, int channels)
{
    for (int c = 0; c < channels; ++c)
    {
        steps[(size_t) c].up (io[c], stages, many[c]);
        steps[(size_t) c + 2].up (key[c], stages, many[c + 2]);
    }
}

Gate::Seen Gate::next (double* io, const double* key, int channels, bool forced)
{
    if (stages == 0) return step (io, key, channels, forced);
    split (io, key, channels);
    Seen seen, one;
    for (int i = 0; i < factor; ++i)
    {
        double x[2] { many[0][i], many[1][i] };
        const double k[2] { many[2][i], many[3][i] };
        one = step (x, k, channels, forced);
        take (seen, one);
        for (int c = 0; c < channels; ++c) many[c][i] = x[c];
    }
    for (int c = 0; c < channels; ++c) io[c] = steps[(size_t) c].down (many[c], stages);
    seen.open = one.open;
    seen.ear = one.ear;
    return seen;
}

// Several pairs of speakers

Gate::Seen Gate::next (std::vector<Gate>& gates, double* const* io, const double* const* key, const int* channels, const Bond& bond, bool forced)
{
    Seen seen;
    const int stages = gates[0].stages, factor = stages == 0 ? 1 : gates[0].factor;
    for (size_t g = 0; g < gates.size() && stages > 0; ++g) gates[g].split (io[g], key[g], channels[g]);
    for (int i = 0; i < factor; ++i)
    {
        double x[2], k[2];
        for (size_t g = 0; g < gates.size(); ++g)
        {
            auto& one = gates[g];
            for (int c = 0; c < channels[g]; ++c) { x[c] = stages == 0 ? io[g][c] : one.many[c][i]; k[c] = stages == 0 ? key[g][c] : one.many[c + 2][i]; }
            one.sense (x, k, channels[g], forced, bond.pairs());
        }
        for (int ring = 0; ring < 2; ++ring)
        {
            const double share = bond.amount (ring);
            if (share <= 0) continue;
            const auto each = [&] (auto&& what)
            {
                for (size_t g = 0; g < gates.size(); ++g)
                    if (bond.member (ring, g, gates[g].role == Bond::Part::joins))
                        for (size_t c = 0; c < (size_t) channels[g]; ++c) what (gates[g].hearing.db[c]);
            };
            const Heard* loudest = nullptr;
            each ([&] (Heard& h) { if (loudest == nullptr || h.level > loudest->level) loudest = &h; });
            if (loudest == nullptr) continue;
            const Heard top = *loudest;
            each ([&] (Heard& own) { own = { own.level + share * (top.level - own.level), own.raw + share * (top.raw - own.raw), own.slope + share * (top.slope - own.slope), own.crisp + share * (top.crisp - own.crisp) }; });
        }
        seen.open = false;
        for (size_t g = 0; g < gates.size(); ++g)
        {
            auto& one = gates[g];
            const auto was = one.act (x, channels[g]);
            for (int c = 0; c < channels[g]; ++c) (stages == 0 ? io[g][c] : one.many[c][i]) = x[c];
            if (one.role == Bond::Part::idle) continue;
            take (seen, was);
            seen.open = seen.open || was.open;
            seen.ear += was.ear;
        }
    }
    for (size_t g = 0; g < gates.size() && stages > 0; ++g)
        for (int c = 0; c < channels[g]; ++c) io[g][c] = gates[g].steps[(size_t) c].down (gates[g].many[c], stages);
    return seen;
}

Gate::Seen Gate::step (double* io, const double* key, int channels, bool forced)
{
    sense (io, key, channels, forced, 1);
    return act (io, channels);
}

void Gate::sense (const double* io, const double* key, int channels, bool forced, double pairing)
{
    auto& [was, sound, db] = hearing;
    held = forced;
    double heard[2] {};
    const double drive = std::exp (now.side * toLinear);
    const bool apart = channels == 2 && now.target == Target::apart, single = channels == 2 && ! apart && now.target != Target::stereo, coded = apart || single;
    const size_t size = channel[0].line.size();
    const auto back = [&] (int by) { return ((size_t) head + size - (size_t) by) % size; };
    for (int i = 0; i < channels; ++i)
    {
        auto& c = channel[(size_t) i];
        c.line[(size_t) head] = io[i];
        c.keys[(size_t) head] = key[i] * drive;
        was[(size_t) i] = c.line[back (late)];
        heard[i] = c.keys[back (late - early)];
    }
    head = (head + 1) % (int) size;
    if (coded)
    {
        const double m = (heard[0] + heard[1]) / 2, s = (heard[0] - heard[1]) / 2;
        heard[0] = apart || now.target == Target::mid ? m : s;
        heard[1] = apart ? s : heard[0];
    }
    for (int i = 0; i < channels; ++i)
    {
        auto& c = channel[(size_t) i];
        for (size_t k = 0; k < 4 && lows; ++k) heard[i] = c.filter[k].tick (heard[i], filters[k]);
        for (size_t k = 4; k < 8 && highs; ++k) heard[i] = c.filter[k].tick (heard[i], filters[k]);
        sound[(size_t) i] = heard[i];
    }
    for (int i = 0; i < channels; ++i) db[(size_t) i] = level (channel[(size_t) i], heard[i], forced);
    if (channels == 2 && ! single)
    {
        const auto own = db;
        const double own0 = sound[0], own1 = sound[1];
        for (size_t i = 0; i < 2; ++i)
        {
            const double lean = i == 0 ? now.firstHears : now.secondHears, more = i == 0 ? 0 : now.second, left = std::min (1.0, 1 - lean), right = std::min (1.0, 1 + lean);
            const double a = own[0].level + (left < 1 ? decibels (left) : 0), b = own[1].level + (right < 1 ? decibels (right) : 0);
            const bool first = a >= b;
            const double shift = (first ? a - own[0].level : b - own[1].level) + more, scale = shift == 0 ? 1 : std::exp (shift * toLinear);
            const auto& from = own[first ? 0 : 1];
            db[i] = { from.level + shift, from.raw + shift, from.slope * scale, from.crisp * scale };
            if (forced) db[i].level = std::max (db[i].level, 0.0);
            sound[i] = (own0 + (own1 - own0) * (1 + lean) / 2) * (more == 0 ? 1 : std::exp (more * toLinear));
            if (pairing >= 1) continue;
            auto& d = db[i];
            d = { own[i].level + pairing * (d.level - own[i].level), own[i].raw + pairing * (d.raw - own[i].raw), own[i].slope + pairing * (d.slope - own[i].slope), own[i].crisp + pairing * (d.crisp - own[i].crisp) };
        }
    }
}

Gate::Seen Gate::act (double* io, int channels)
{
    auto& [was, sound, db] = hearing;
    const bool apart = channels == 2 && now.target == Target::apart, single = channels == 2 && ! apart && now.target != Target::stereo, coded = apart || single;
    Seen seen;
    if (role == Bond::Part::idle)
    {
        for (int i = 0; i < channels; ++i) io[i] = now.removed || now.listen ? 0 : was[(size_t) i];
        lately = 0;
        return seen;
    }
    double gain[2] {}, out[2] {};
    seen.ear = channels == 2 && std::abs (sound[1]) > std::abs (sound[0]) ? sound[1] : sound[0];
    for (int i = 0; i < channels; ++i)
    {
        auto& c = channel[(size_t) i];
        auto& h = db[(size_t) i];
        c.loud = h.level;
        if (! held) h = { std::min (h.level, c.roof), std::min (h.raw, c.roof), h.slope, h.crisp };
        gain[i] = change (c, h);
        if (std::abs (gain[i]) >= std::abs (seen.down)) seen.down = gain[i];
        seen.level = std::max (seen.level, db[(size_t) i].level);
        seen.open = seen.open || channel[(size_t) i].open;
        out[i] = was[(size_t) i];
    }
    if (coded)
    {
        out[0] = (was[0] + was[1]) / 2;
        out[1] = (was[0] - was[1]) / 2;
        if (single) gain[now.target == Target::mid ? 1 : 0] = 0;
    }
    const auto near = [] (double& v, double to) { v = std::abs (to - v) < 1e-7 ? to : v + (to - v) * 0.002; };
    near (share[0], now.lowShare);
    near (share[1], now.highShare);
    const bool parted = share[0] < 1 || share[1] < 1;
    for (int i = 0; i < channels; ++i)
    {
        const double all = gain[i] == 0 ? 1 : std::exp (gain[i] * toLinear);
        if (parted)
        {
            auto& f = channel[(size_t) i].part;
            const double low = f[0].tick (out[i], parts[0]), high = f[1].tick (out[i], parts[1]);
            if (gain[i] != 0) out[i] = out[i] * all + low * (std::exp (gain[i] * share[0] * toLinear) - all) + high * (std::exp (gain[i] * share[1] * toLinear) - all);
        }
        else out[i] *= all;
    }
    if (coded)
    {
        const double m = out[0], s = out[1];
        out[0] = m + s;
        out[1] = m - s;
    }
    for (int c = 0; c < 2; ++c)
    {
        near (dry[(size_t) c], part (now.dry, channels == 1 ? 0 : now.dryBalance, c));
        near (wet[(size_t) c], part (now.wet, channels == 1 ? 0 : now.wetBalance, c));
    }
    if (coded && ! now.listen && ! now.removed)
    {
        const double m = (wet[0] * (out[0] + out[1]) + dry[0] * (was[0] + was[1])) / 2, s = (wet[1] * (out[0] - out[1]) + dry[1] * (was[0] - was[1])) / 2;
        io[0] = m + s;
        io[1] = m - s;
    }
    else for (int i = 0; i < channels; ++i) io[i] = now.listen ? sound[(size_t) i] : now.removed ? was[(size_t) i] - out[i] : wet[(size_t) i] * out[i] + dry[(size_t) i] * was[(size_t) i];
    seen.down = -seen.down;
    lately = seen.down;
    return seen;
}
}
