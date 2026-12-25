#include "Multiband.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace openwork::multiband
{
namespace
{
constexpr double toLog = 8.685889638065037;
double decibels (double x) { return x > 1e-7 ? toLog * std::log (x) : -140; }
double gainOf (double db) { return std::exp (db / toLog); }
double pole (double ms, double rate) { return ms * rate < 1 ? 0 : std::exp (-std::numbers::ln10 * 1000 / (ms * rate)); }

double bend (double over, double width)
{
    if (over <= -width / 2) return 0;
    if (over >= width / 2) return over;
    const double x = over + width / 2;
    return x * x / (2 * width);
}

int room (double look) { int i = 0; while (i < 3 && look > Multiband::rooms[(size_t) i]) ++i; return i; }
}

// Curves

bool below (const Band& b) { return b.expand != (b.range > 0); }

double amount (const Band& b, double level)
{
    const double limit = std::abs (b.range), over = below (b) ? b.threshold - b.knee / 2 - level : level - b.threshold;
    const double wanted = bend (over, b.knee) * (b.expand ? b.ratio - 1 : 1 - 1 / b.ratio), soft = below (b) ? 0 : std::min (12 + 0.6 * b.knee, 2 * limit);
    return limit > 0 ? std::min (limit, wanted - bend (wanted - limit, soft)) : 0;
}

double change (const Band& b, double level) { return b.range < 0 ? -amount (b, level) : amount (b, level); }

std::complex<double> weight (const Band& b, double hz, double rate, Phase phase)
{
    using Complex = std::complex<double>;
    const auto bent = [&] (double f) { return phase != Phase::linear ? std::tan (std::numbers::pi * std::min (0.49, f / rate)) : f; };
    const auto edge = [&] (double r, int order) { return phase == Phase::minimum && order == 1 ? 1.0 / Complex (1, r) : Complex (1 / (1 + std::pow (std::abs (r), order))); };
    const double at = bent (hz);
    return (b.fromBottom() ? 1.0 : edge (-bent (b.low) / at, b.lowSlope)) * (b.toTop() ? 1.0 : edge (at / bent (b.high), b.highSlope));
}

double shape (const Band& b, double db, double hz, double rate, Phase phase) { return decibels (std::abs (1.0 + (gainOf (db) - 1) * weight (b, hz, rate, phase))); }

double response (const Settings& s, const std::array<double, bands>& gain, double hz, double rate)
{
    std::complex<double> sum = 1, product = 1;
    for (size_t i = 0; i < bands; ++i)
    {
        const auto& b = s.band[i];
        if (! b.active()) continue;
        const auto part = ((b.mute ? 0 : gainOf (gain[i])) - 1) * weight (b, hz, rate, s.phase);
        sum += part;
        product *= 1.0 + part;
    }
    return decibels (std::max (1e-6, std::abs (s.phase == Phase::dynamic ? product : sum)));
}

// Setup

void Multiband::prepare (double r)
{
    rate = r;
    for (size_t i = 0; i < rooms.size(); ++i) delays[i] = (int) std::ceil (rooms[i] * rate / 1000);
    slices.prepare (rate);
    for (auto& p : paths) for (auto& b : p.blends) b.prepare();
    int size = 1;
    while (size < delays[3] + slices.latency() + 2) size *= 2;
    mask = size - 1;
    line.assign ((size_t) size, {});
    for (auto& k : keys) k.assign ((size_t) size, {});
    tapStep = blendStep = 1 / (0.02 * rate);
    glideStep = 1 - std::exp (-Shaper::steps / (0.012 * rate));
    levelStep = 1 - std::exp (-1 / (0.012 * rate));
    quick = 1 - std::exp (-1 / (0.004 * rate));
    hold = std::exp (-1 / (0.001 * rate));
    holdBelow = std::exp (-1 / (0.005 * rate));
    set (now);
    reset();
}

double Multiband::corner (double hz) const { return std::tan (std::numbers::pi * std::clamp (hz / rate, 1e-5, 0.49)); }

void Multiband::set (const Settings& s)
{
    now = s;
    if (line.empty()) return;
    double look = 0;
    std::array<Slice, bands> cut;
    for (size_t i = 0; i < bands; ++i)
    {
        const auto& b = now.band[i];
        if (b.active()) look = std::max (look, b.look);
        attack[i] = pole (b.attack, rate);
        release[i] = pole (b.release, rate);
        cut[i] = { b.active(), b.fromBottom() ? 20 : b.low, b.toTop() ? 20000 : b.high, b.lowSlope, b.highSlope };
    }
    slices.set (cut);
    if (const int wanted = room (look); wanted != spot && taps >= 1)
    {
        before = spot;
        spot = wanted;
        taps = 0;
    }
    for (size_t i = 0; i < bands; ++i) keyLate[i] = std::max (0, latency() - (int) std::round (now.band[i].look * rate / 1000));
    gliding = true;
}

void Multiband::reset()
{
    for (size_t i = 0; i < bands; ++i)
    {
        const auto& b = now.band[i];
        glide[2 * i] = std::log (b.low);
        glide[2 * i + 1] = std::log (b.high);
        sideGlide[2 * i] = std::log (b.ranged ? b.sideLow : b.low);
        sideGlide[2 * i + 1] = std::log (b.ranged ? b.sideHigh : b.high);
        level[i].jump (b.level);
        open[i].jump (b.mute ? 0 : 1);
        lean[i].jump (b.balance);
        aside[i].jump (b.only);
        soloed[i].jump (b.solo ? 1 : 0);
        gain[i] = { 1, 1 };
        awake[i] = b.active();
        for (auto& f : followers[i]) f.reset();
        std::fill (keys[i].begin(), keys[i].end(), Pair {});
    }
    std::fill (line.begin(), line.end(), Pair {});
    slices.reset();
    before = spot;
    taps = blend = 1;
    mix.jump (now.mix);
    solo.jump (0);
    hear.jump (0);
    head = count = waiting = 0;
    paths[(size_t) current].layout = layoutOf (now);
    build (paths[(size_t) current], true);
    keyFilters (true);
    soloFilters();
    gliding = false;
}

int Multiband::kindOf (const Band& b) { return b.active() ? (b.fromBottom() ? 0 : b.lowSlope) + 16 * (b.toTop() ? 0 : b.highSlope) + busy + placing * (int) b.place : 0; }

bool Multiband::blended (int kind)
{
    const int low = kind & 15, high = (kind >> 4) & 15;
    return low != high ? low == 1 || high == 1 || (low > 0 && high > 0) : low == 1;
}

Multiband::Layout Multiband::layoutOf (const Settings& s) const
{
    Layout l;
    l.phase = s.phase;
    l.twin.fill (-1);
    if (s.phase == Phase::linear) return l;
    for (size_t i = 0; i < bands; ++i)
        l.kind[i] = kindOf (s.band[i]);
    if (s.phase == Phase::dynamic) return l;
    const auto slope = [&] (size_t e) { const auto& b = s.band[e / 2]; return e % 2 ? b.highSlope : b.lowSlope; };
    const auto hertz = [&] (size_t e) { const auto& b = s.band[e / 2]; return e % 2 ? b.high : b.low; };
    for (size_t a = 0; a < 2 * bands; ++a)
    {
        const auto& b = s.band[a / 2];
        if (! b.active() || (a % 2 ? b.toTop() : b.fromBottom())) continue;
        l.twin[a] = (int) a;
        for (size_t c = 0; c < a; ++c)
            if (l.twin[c] == (int) c && slope (c) == slope (a) && std::abs (std::log (hertz (a) / hertz (c))) < 1e-4) { l.twin[a] = (int) c; break; }
    }
    return l;
}

void Multiband::build (Path& p, bool clear)
{
    if (p.layout.phase == Phase::linear) return;
    const auto fill = [&] (std::array<Cell, 32>& cells, int count)
    {
        if (clear)
            for (int i = 0; i < count; ++i) cells[(size_t) i].s1 = cells[(size_t) i].s2 = {};
    };
    const auto slope = [&] (size_t e) { return (p.layout.kind[e / 2] >> (e % 2 ? 4 : 0)) & 15; };
    const auto at = [&] (size_t e) { return corner (std::exp (glide[e])); };
    p.mains = 0;
    if (p.layout.phase == Phase::minimum)
        for (size_t e = 0; e < 2 * bands; ++e)
            if (p.layout.twin[e] == (int) e) p.mains += allPass (p.main.data() + p.mains, slope (e), at (e));
    fill (p.main, p.mains);
    for (size_t b = 0; b < bands; ++b)
    {
        const int kind = p.layout.kind[b];
        p.splits[b] = 0;
        if (kind == 0) continue;
        if (p.layout.phase == Phase::dynamic)
        {
            const double low = at (2 * b);
            const int below = slope (2 * b), above = slope (2 * b + 1);
            const Edges edges { below == 0, above == 0, { below, low }, { above, std::max (low * 1.0001, at (2 * b + 1)) } };
            const auto start = [&] (auto& s)
            {
                if (clear) s.reset();
                s.place (edges);
                if (clear) s.aim (1, 1, true);
            };
            if (blended (kind)) start (p.blends[b]);
            else start (p.shapers[b]);
            continue;
        }
        auto* cells = p.split[b].data();
        int n = 0;
        const int low = p.layout.twin[2 * b], high = p.layout.twin[2 * b + 1];
        if (low >= 0) n += highPass (cells + n, slope (2 * b), at ((size_t) low));
        if (high >= 0) n += lowPass (cells + n, slope (2 * b + 1), at ((size_t) high));
        for (int e = 0; e < 2 * bands; ++e)
            if (p.layout.twin[(size_t) e] == e && e != low && e != high) n += allPass (cells + n, slope ((size_t) e), at ((size_t) e));
        p.splits[b] = n;
        fill (p.split[b], n);
    }
}

void Multiband::keyFilters (bool clear)
{
    for (size_t i = 0; i < bands; ++i)
    {
        const auto& b = now.band[i];
        const double low = std::exp (sideGlide[2 * i]), high = std::exp (sideGlide[2 * i + 1]);
        const bool bottom = (b.ranged ? b.sideLow : b.low) <= lowest * 1.02, top = (b.ranged ? b.sideHigh : b.high) >= highest * 0.995;
        const int kind = b.active() ? (bottom ? 0 : b.lowSlope) + 16 * (top ? 0 : b.highSlope) + busy + (b.external ? 512 : 0) + 1024 * (int) b.place : 0;
        auto* cells = keyCells[i].data();
        int n = 0;
        if (kind && ! bottom) n += highPass (cells, b.lowSlope, corner (low));
        if (kind && ! top) n += lowPass (cells + n, b.highSlope, corner (high));
        keyCount[i] = n;
        if (! clear && kind == keyKind[i]) continue;
        for (auto& c : keyCells[i]) c.s1 = c.s2 = {};
        for (auto& f : followers[i]) f.reset();
        keyKind[i] = kind;
    }
}

void Multiband::soloFilters()
{
    for (size_t i = 0; i < bands; ++i)
    {
        const auto& b = now.band[i];
        auto* cells = soloCells[i].data();
        int n = 0;
        if (b.active() && ! b.fromBottom()) n += highPass (cells, b.lowSlope, corner (std::exp (glide[2 * i])));
        if (b.active() && ! b.toTop()) n += lowPass (cells + n, b.highSlope, corner (std::exp (glide[2 * i + 1])));
        soloCount[i] = n;
    }
}

// Sound

Multiband::Pair Multiband::run (Path& p, const Pair& in, const std::array<Pair, bands>& gain, bool aim, std::array<Pair, bands>& parts)
{
    Pair out = in;
    const auto turned = [] (const Pair& x, Place place) { return place == Place::stereo ? x : Pair { (x[0] + x[1]) / 2, (x[0] - x[1]) / 2 }; };
    if (p.layout.phase == Phase::dynamic)
    {
        for (size_t b = 0; b < bands; ++b)
        {
            const int kind = p.layout.kind[b];
            if (kind == 0) continue;
            const auto where = (Place) (kind / placing);
            auto x = turned (out, where);
            const auto play = [&] (auto& s)
            {
                if (aim) s.aim (gain[b][0], gain[b][1]);
                s.tick (x);
            };
            if (blended (kind)) play (p.blends[b]);
            else play (p.shapers[b]);
            out = where == Place::stereo ? x : Pair { x[0] + x[1], x[0] - x[1] };
        }
        return out;
    }
    if (p.layout.phase == Phase::linear) slices.next (in, out, parts);
    else
    {
        for (int i = 0; i < p.mains; ++i) p.main[(size_t) i].tick (out);
        for (size_t b = 0; b < bands; ++b)
        {
            parts[b] = p.layout.kind[b] ? in : Pair {};
            for (int i = 0; i < p.splits[b]; ++i) p.split[b][(size_t) i].tick (parts[b]);
        }
    }
    for (size_t b = 0; b < bands; ++b)
    {
        const auto place = now.band[b].place;
        const auto x = turned (parts[b], place);
        const Pair d { (gain[b][0] - 1) * x[0], (gain[b][1] - 1) * x[1] };
        out[0] += place == Place::stereo ? d[0] : d[0] + d[1];
        out[1] += place == Place::stereo ? d[1] : d[0] - d[1];
    }
    return out;
}

void Multiband::next (double* io, const double* side, int channels, Seen& seen)
{
    sense (io, side, channels, seen, 1);
    act (io, channels, seen);
}

// Several pairs of speakers

void Multiband::next (std::vector<Multiband>& all, double* const* io, const double* const* side, const int* channels, const Bond& bond, Seen& seen)
{
    std::array<Seen, 16> own;
    for (size_t g = 0; g < all.size(); ++g) all[g].sense (io[g], side[g], channels[g], own[g], bond.pairs());
    for (size_t turn = 0; turn < 2 * bands; ++turn)
    {
        const int ring = (int) (turn / bands);
        const size_t i = turn % bands;
        const double share = bond.amount (ring);
        if (share <= 0) continue;
        const auto& b = all[0].now.band[i];
        if (! b.active()) continue;
        const bool under = below (b), sides = b.place == Place::apart;
        double top[2] { under ? 1e9 : 0, under ? 1e9 : 0 };
        const auto each = [&] (auto&& what)
        {
            for (size_t g = 0; g < all.size(); ++g)
            {
                if (! bond.member (ring, g, all[g].role == Bond::Part::joins) || (channels[g] < 2 && b.place == Place::side)) continue;
                for (size_t c = 0; c < (sides && channels[g] < 2 ? 1u : 2u); ++c) what (all[g].wishes[i][c], top[sides ? c : 0]);
            }
        };
        each ([under] (double wish, double& most) { most = under ? std::min (most, wish) : std::max (most, wish); });
        each ([share] (double& wish, double most) { wish += share * (most - wish); });
    }
    seen.level.fill (-140);
    seen.moved.fill (0);
    for (size_t g = 0; g < all.size(); ++g)
    {
        all[g].act (io[g], channels[g], own[g]);
        if (all[g].role == Bond::Part::idle) continue;
        for (size_t i = 0; i < bands; ++i)
        {
            seen.level[i] = std::max (seen.level[i], own[g].level[i]);
            if (std::abs (own[g].moved[i]) > std::abs (seen.moved[i])) seen.moved[i] = own[g].moved[i];
        }
    }
}

void Multiband::sense (const double* io, const double* side, int channels, Seen& seen, double pairing)
{
    const Pair in { io[0], channels > 1 ? io[1] : io[0] }, other { side[0], channels > 1 ? side[1] : side[0] };
    const auto at = (size_t) (head & mask);
    line[at] = in;
    step = count == 0;
    count = (count + 1) % Shaper::steps;
    if (step && gliding)
    {
        gliding = false;
        for (size_t i = 0; i < bands; ++i)
        {
            const auto& b = now.band[i];
            const auto move = [&] (double& v, double hz)
            {
                const double goal = std::log (hz);
                v = b.active() && std::abs (goal - v) > 1e-5 ? v + (goal - v) * glideStep : goal;
                gliding = gliding || v != goal;
            };
            move (glide[2 * i], b.low);
            move (glide[2 * i + 1], b.high);
            move (sideGlide[2 * i], b.ranged ? b.sideLow : b.low);
            move (sideGlide[2 * i + 1], b.ranged ? b.sideHigh : b.high);
        }
        if (blend >= 1)
            if (const auto l = layoutOf (now); l != paths[(size_t) current].layout)
            {
                if (l.phase == Phase::linear) slices.reset();
                current = 1 - current;
                paths[(size_t) current].layout = l;
                build (paths[(size_t) current], true);
                blend = 0;
                waiting = l.phase == Phase::linear ? slices.latency() + 64 : (int) (0.05 * rate);
            }
        for (auto& p : paths) build (p, false);
        keyFilters (false);
        soloFilters();
    }
    if (step && blend < 1 && layoutOf (now) != paths[(size_t) current].layout) gliding = true;

    // Gains

    anySolo = anyHear = false;
    mix.next (now.mix, levelStep);
    for (size_t i = 0; i < bands; ++i)
    {
        const auto& b = now.band[i];
        if (! b.active())
        {
            awake[i] = false;
            soloed[i].jump (0);
            seen.level[i] = -140;
            seen.moved[i] = 0;
            continue;
        }
        if (! awake[i])
        {
            awake[i] = true;
            level[i].jump (b.level);
            open[i].jump (b.mute ? 0 : 1);
            lean[i].jump (b.balance);
            aside[i].jump (b.only);
        }
        anySolo = anySolo || b.solo;
        if (b.hear && ! anyHear)
        {
            anyHear = true;
            heard = (int) i;
        }
        const bool single = b.place == Place::mid || b.place == Place::side;
        const double away = aways[i] = aside[i].next (b.only, levelStep);
        Pair k = b.external ? other : in;
        if (b.place == Place::apart && channels > 1) k = { (k[0] + k[1]) / 2, (k[0] - k[1]) / 2 };
        else if (single && channels > 1)
        {
            const double m = (k[0] + k[1]) / 2, s = (k[0] - k[1]) / 2, part = b.place == Place::mid ? m : s, other = (1 - away) * (m + s - part);
            k = { part + other, part - other };
        }
        for (int c = 0; c < keyCount[i]; ++c) keyCells[i][(size_t) c].tick (k);
        keys[i][at] = k;
        const auto& late = keys[i][(size_t) ((head - keyLate[i]) & mask)];
        const double loud[] { decibels (std::abs (late[0])), decibels (std::abs (late[1])) };
        const bool under = below (b);
        const double wanted[] { amount (b, loud[0]), amount (b, loud[1]) }, most = under ? std::min (wanted[0], wanted[1]) : std::max (wanted[0], wanted[1]);
        for (size_t c = 0; c < 2; ++c) wishes[i][c] = wanted[c] + (single ? 1 : b.link * pairing) * (most - wanted[c]);
        seen.level[i] = std::max (loud[0], loud[1]);
    }
}

void Multiband::act (double* io, int channels, Seen& seen)
{
    lately = 0;
    for (size_t i = 0; i < bands; ++i)
    {
        const auto& b = now.band[i];
        if (! b.active()) continue;
        const bool single = b.place == Place::mid || b.place == Place::side, under = below (b);
        const double away = aways[i];
        const auto& wished = wishes[i];
        level[i].next (b.level, levelStep);
        open[i].next (b.mute ? 0 : 1, quick);
        soloed[i].next (b.solo ? 1 : 0, quick);
        const double tilt = lean[i].next (b.place == Place::stereo || b.place == Place::apart ? b.balance : 0, levelStep) * std::min (1.0, mix.value);
        double furthest = 0;
        for (size_t c = 0; c < 2; ++c)
        {
            const double moved = std::copysign (followers[i][c].next (wished[c], under, under ? holdBelow : hold, attack[i], release[i]), b.range);
            if (std::abs (moved) > std::abs (furthest)) furthest = moved;
            gain[i][c] = gainOf ((level[i].value + moved) * mix.value) * open[i].value * (1 + (c == 0 ? -std::max (0.0, tilt) : std::min (0.0, tilt)));
        }
        if (single) gain[i][b.place == Place::mid ? 1 : 0] = 1 + (gain[i][0] - 1) * (1 - away);
        seen.moved[i] = furthest * mix.value;
        if (std::abs (seen.moved[i]) > std::abs (lately)) lately = seen.moved[i];
    }

    // Paths

    taps = std::min (1.0, taps + tapStep);
    auto x = line[(size_t) ((head - delays[(size_t) spot]) & mask)];
    if (taps < 1)
    {
        const auto& old = line[(size_t) ((head - delays[(size_t) before]) & mask)];
        for (size_t c = 0; c < 2; ++c) x[c] = old[c] + (x[c] - old[c]) * taps;
    }
    if (role == Bond::Part::idle)
    {
        const bool quiet = anySolo || anyHear;
        ++head;
        lately = 0;
        const auto& plain = line[(size_t) ((head - 1 - latency()) & mask)];
        for (int c = 0; c < channels; ++c) io[c] = quiet ? 0 : plain[(size_t) c];
        return;
    }
    std::array<Pair, bands> parts {}, others {};
    auto& path = paths[(size_t) current];
    auto y = run (path, x, gain, step, parts);
    if (blend < 1)
    {
        const auto old = run (paths[(size_t) (1 - current)], x, gain, step, others);
        if (waiting > 0) --waiting;
        else blend = std::min (1.0, blend + blendStep);
        const double w = blend * blend * (3 - 2 * blend);
        for (size_t c = 0; c < 2; ++c) y[c] = old[c] + (y[c] - old[c]) * w;
        if (blend >= 1) gliding = true;
    }

    // Solo and listening

    if (solo.next (anySolo ? 1 : 0, quick) > 1e-5)
    {
        Pair only {};
        for (size_t i = 0; i < bands; ++i)
        {
            if (! now.band[i].active()) continue;
            if (path.layout.phase == Phase::dynamic)
            {
                parts[i] = x;
                for (int c = 0; c < soloCount[i]; ++c) soloCells[i][(size_t) c].tick (parts[i]);
            }
            Pair own = parts[i];
            const bool apart = now.band[i].place != Place::stereo;
            if (apart) own = { (own[0] + own[1]) / 2, (own[0] - own[1]) / 2 };
            for (size_t c = 0; c < 2; ++c) own[c] *= gain[i][c] * soloed[i].value;
            only[0] += apart ? own[0] + own[1] : own[0];
            only[1] += apart ? own[0] - own[1] : own[1];
        }
        for (size_t c = 0; c < 2; ++c) y[c] += (only[c] - y[c]) * solo.value;
    }
    if (hear.next (anyHear ? 1 : 0, quick) > 1e-5)
    {
        auto k = keys[(size_t) heard][(size_t) ((head - latency()) & mask)];
        if (now.band[(size_t) heard].place == Place::apart && channels > 1) k = { k[0] + k[1], k[0] - k[1] };
        for (size_t c = 0; c < 2; ++c) y[c] += (k[c] - y[c]) * hear.value;
    }
    ++head;
    for (int c = 0; c < channels; ++c) io[c] = y[(size_t) c];
}
}
