#include "Reverb.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace openwork::reverb
{
namespace
{
constexpr double loudness = 0.98, vintageLoudness = 0.66, plateLoudness = 0.392;

double gain (double db) { return std::pow (10, db / 20); }
double decibels (double x) { return 20 * std::log10 (std::abs (x) + 1e-12); }

double arriving (const std::array<double, taps>& spread, double decay, double stretch)
{
    constexpr std::array<double, taps> at { 0.0025, 0.01425, 0.03625, 0.06575 };
    double sum = 0;
    for (size_t t = 0; t < taps; ++t) sum += spread[t] * spread[t] * std::pow (10, -6 * stretch * at[t] / decay);
    return sum;
}

std::array<double, taps> buildUp (double decay, double distance, double build)
{
    constexpr std::array<std::array<double, taps>, 4> marks { { { 0.35, 0.45, 0.2, 0 }, { 0.1, 0.38, 0.4, 0.12 }, { 0, 0.15, 0.45, 0.4 }, { 0, 0, 0.25, 0.75 } } };
    const double place = 3 * std::clamp (std::log (decay / 0.2) / std::log (50) + 0.1 + 0.6 * (distance - 0.5) + 0.6 * build, 0.0, 1.0);
    const auto i = (size_t) std::min ((int) place, 2);
    std::array<double, taps> w;
    for (size_t t = 0; t < taps; ++t) w[t] = std::sqrt (marks[i][t] + (place - (double) i) * (marks[i + 1][t] - marks[i][t]));
    return w;
}
}

// Decay curve

void Shape::set (const Settings& s, double r)
{
    style = s.style;
    decay = s.decay * s.pace;
    bright = s.brightness;
    rate = r;
    count = 0;
    for (const auto& given : s.times)
    {
        if (! given.on) continue;
        const auto b = Reverb::shaped (given);
        points[(size_t) count] = { b.frequency, b.q, b.shape == eq::Shape::bell ? b.gain : 0 };
        designs[(size_t) count++] = eq::prototype (b.shape, b.order, b.frequency, b.gain, b.q, rate);
    }
}

eq::Band Reverb::shaped (eq::Band b)
{
    if (b.shape != eq::Shape::notch) return b;
    b.shape = eq::Shape::bell;
    b.gain = 20 * std::log10 (0.2);
    return b;
}

int Shape::narrow (std::array<Narrow, sharpest>& found) const
{
    std::array<Narrow, bands> all;
    int n = 0;
    for (int i = 0; i < count; ++i)
        if (points[(size_t) i].q > 0.85 && std::abs (points[(size_t) i].gain) > 0.5) all[(size_t) n++] = points[(size_t) i];
    int kept = 0;
    for (; kept < std::min (n, sharpest); ++kept)
    {
        auto most = std::max_element (all.begin(), all.end(), [] (const Narrow& a, const Narrow& b) { return a.q * std::abs (a.gain) < b.q * std::abs (b.gain); });
        found[(size_t) kept] = *most;
        most->gain = 0;
    }
    return kept;
}

double Shape::seconds (double hz) const
{
    const double high = hz * hz / (hz * hz + 1.6e7);
    double power = 1;
    for (int i = 0; i < count; ++i) power *= eq::analoguePower (designs[(size_t) i], 2 * std::numbers::pi * hz / rate);
    const double own = style == Style::plate ? (0.87 + 0.30 / (1 + hz * hz / 8.1e5)) / (1 + hz * hz / 5.76e8) : style == Style::vintage ? 1.12 / (1 + std::pow (hz / 7500, 1.7)) / (1 + 0.12 * hz * hz / (hz * hz + 1.6e5)) : 1 / (1 + std::pow (hz / 16000, 1.6));
    return std::clamp (decay * std::sqrt (power) * std::exp2 (0.4 * bright * high) * own, shortest, longestDecay);
}

// Setting up

void Reverb::prepare (double r, int place)
{
    rate = r;
    tone.prepare (rate);
    early.prepare (rate, place);
    room.prepare (rate);
    decay.prepare (rate, Tank::longest (rate));
    const auto seed = 100003 * (uint64_t) place;
    tanks[0].prepare (rate, 20261223 + seed);
    tanks[1].prepare (rate, 41017 + seed);
    drift.prepare (rate, 7100423 + seed);
    sheet.prepare (rate, place);
    int size = 64;
    while (size < (int) (rate * 2.1) + 64) size *= 2;
    mask = size - 1;
    for (auto& l : line) l.assign ((size_t) size, 0);
    fresh = true;
    reset();
}

void Reverb::reset()
{
    for (auto& t : tanks) t.reset();
    drift.reset();
    sheet.reset();
    parts = {};
    for (auto& l : line) std::fill (l.begin(), l.end(), 0.0);
    early.reset();
    tone.reset();
    at = countdown = 0;
    held = -120;
    brief = duck = shut = open = 0;
    power = {};
    bass = {};
    room.reset();
    fresh = true;
}

double Reverb::feed (int side) const { return gain (settings.feed) * (1 + (side == 0 ? -std::max (0.0, settings.lean) : std::min (0.0, settings.lean))); }

void Reverb::set (const Settings& s)
{
    settings = s;
    if (! fresh && s == active) return;
    stale = true;
}

void Reverb::plan (bool now)
{
    shape.set (active, rate);
    middle = std::cbrt (shape.seconds (500) * shape.seconds (1000) * shape.seconds (2000));
    const double near = std::clamp (active.distance, 0.0, 1.0), wide = active.width, swap = wide <= 0.7 ? 0.5 : std::max (0.0, 0.5 * (1 - (wide - 0.7) / 0.3));
    const double own = 1 / std::sqrt (1 + swap * swap), cross = swap * own;
    const double size = middle / active.pace, close = std::max (0.0, 1 - 2 * near);
    Balance b;
    b.air = active.style == Style::plate ? gain (near < 0.5 ? 1.4 * close : -4.2 * (2 * near - 1)) : 1;
    const double build = std::clamp (active.build, -1.0, 1.0), soon = std::exp2 (-build), sooner = build < 0 ? soon : soon * soon, even = gain (build < 0 ? 2 * build : build) * std::pow (active.pace, -0.2);
    b.spread = buildUp (size, near, build);
    b.near = (0.9 - 0.6 * near) * soon;
    b.own = own;
    b.cross = cross;
    if (active.style == Style::vintage)
    {
        const double late = std::clamp (0.8 * near + 0.5 * build, 0.0, 1.0);
        b.spread = { std::sqrt (1 - late), std::sqrt (late), 0, 0 };
        b.near = (1.6 - 1.4 * near) * sooner;
        b.level = even * vintageLoudness * std::pow (size / 2, 0.4) * std::sqrt (1 - std::pow (10, -6 * 0.088 / size));
        drift.balance (b, now);
    }
    else if (active.style == Style::plate)
    {
        b.spread[0] = (1.5 - near) * sooner;
        b.near = (1.5 - 1.4 * near) * sooner;
        b.level = even * plateLoudness * std::pow (size / 2, 0.45) * std::sqrt (1 - std::pow (10, -6 * 0.17 / size));
        sheet.balance (b, now);
    }
    else for (auto& t : tanks)
    {
        const double pass = std::pow (10, -0.3 / size);
        b.level = even * loudness * std::pow (size / 2, 0.25) * std::sqrt ((1 - pass) * arriving (b.spread, size, 2) / arriving (b.spread, size, 1)) * gain (-0.35);
        t.balance (b, now);
    }
    const double tail = even * loudness * std::pow (size / 2, 0.25);
    Early::Gains gains;
    for (int t = 0; t < Early::groups; ++t)
    {
        const double time = early.middle (t), kept = std::pow (10, -3 * time / size), lean = std::pow (10, (0.5 - near) * (0.5 - time / 0.09) * 0.7);
        const double level = tail * gain (-1 - 15 * near - 8 * near * near - 8 * build) * kept * lean;
        gains[0][(size_t) t] = level * own;
        gains[1][(size_t) t] = level * cross;
    }
    early.aim (gains, gain (7.9 * close - 4.4), now);
}

void Reverb::tones (bool)
{
    std::array<eq::Band, eq::maxBands> all {};
    for (size_t i = 0; i < bands; ++i) all[i] = active.tones[i];
    matchGoal = eq::autoGain (all, rate);
    for (int i = 0; i < bands; ++i) tone.setBand (i, active.tones[(size_t) i]);
    eq::Band high, low, top;
    high.on = std::abs (active.brightness) > 0.002;
    high.shape = eq::Shape::highShelf;
    high.frequency = 3200;
    high.gain = active.brightness * (active.brightness > 0 ? 6 : 18);
    high.q = 0.5;
    low.on = high.on;
    low.shape = eq::Shape::lowShelf;
    low.frequency = 260;
    low.gain = -active.brightness * 4;
    low.q = 0.5;
    top.on = true;
    top.shape = eq::Shape::highShelf;
    constexpr std::array<std::array<double, 2>, styles> tops { { { 7500, -9 }, { 5200, -14 }, { 14500, -24 } } };
    top.frequency = tops[(size_t) active.style][0];
    top.gain = tops[(size_t) active.style][1];
    top.q = 0.5;
    tone.setBand (bands, high);
    tone.setBand (bands + 1, low);
    tone.setBand (bands + 2, top);
}

// Sound

int Reverb::pace (int left, const Room::Loud* all)
{
    if (countdown == 0)
    {
        countdown = chunk;
        rest();
        if (stale && ! decay.busy() && (fresh || settings.style == playing || ready (settings.style)))
        {
            stale = false;
            active = settings;
            plan (fresh || active.style != playing);
            tones (fresh);
            std::array<Narrow, sharpest> narrow;
            const int sharp = shape.narrow (narrow);
            decay.aim ([this] (double hz) { return shape.seconds (hz); }, narrow.data(), sharp);
            if (fresh)
            {
                decay.finish();
                playing = active.style;
                leaving = settings.idle;
                if (leaving) parts[(size_t) playing] = {};
                else parts[(size_t) playing] = { 1, 1, true, 0 };
                absorb (true);
                delay = nextDelay = (int) std::lround (std::min (active.predelay * 0.001 * rate, mask - 64.0));
                fade = 1;
                dryNow = gain (active.dry) * std::cos (active.mix * std::numbers::pi / 2);
                wetNow = gain (active.wet) * active.trim * std::sin (active.mix * std::numbers::pi / 2);
                sideNow = std::min (active.width / 0.7, 1.0);
                matchNow = matchGoal;
                bodyNow = active.body;
                feedNow = { feed (0), feed (1) };
                centred = active.centre > 0 ? 1 : 0;
                if (active.centre > 0) centreNow = active.centre;
            }
            fresh = false;
        }
        if (decay.busy())
        {
            for (int i = 0; i < (decay.sharp() ? 4 : 6) && decay.busy(); ++i) decay.work();
            if (! decay.busy())
            {
                const bool other = playing != active.style;
                playing = active.style;
                if (other) parts[(size_t) playing] = { 0, 1, true, 0 };
                absorb (other);
            }
        }
        if (settings.idle) leaving = true;
        else if (leaving && ! stale && ! decay.busy() && ready (playing))
        {
            leaving = false;
            parts[(size_t) playing] = { 0, 1, true, 0 };
            plan (true);
            absorb (true);
        }
        const double m = settings.movement;
        if (parts[0].running)
            for (auto& t : tanks) t.step (m * (0.05 + m * (0.1 + 0.6 * m)), (0.7 + 4.5 * m * m) * chunk / rate, settings.freeze, 0.00025 * std::min (m, 0.3) + 0.00021 * m * m * m * m * m, m);
        if (parts[1].running) drift.step (0.0022 * m * (0.15 + 0.85 * m), (0.8 + 0.5 * m) * chunk / rate, settings.freeze, m);
        if (parts[2].running) sheet.step (0.001 * m * (0.3 + 0.7 * m), 1, settings.freeze, m);
        room.step (settings.ducking * settings.focus, all);
    }
    const int n = std::min (countdown, left);
    countdown -= n;
    return n;
}

void Reverb::process (double* left, double* right, int count, float* tail)
{
    for (int done = 0; done < count;)
    {
        const int n = pace (count - done, nullptr);
        listen (left + done, right + done, n, room.busy());
        block (left + done, right + done, n, tail != nullptr ? tail + done : nullptr, nullptr);
        done += n;
    }
}

void Reverb::absorb (bool now)
{
    if (active.style == Style::vintage) drift.absorb (decay, middle, now);
    else if (active.style == Style::plate) sheet.absorb (decay, middle, now);
    else for (auto& t : tanks) t.absorb (decay, middle, now);
}

bool Reverb::ready (Style s) const { const auto& p = parts[(size_t) s]; return ! p.running && p.wiped >= (size_t) lines; }

void Reverb::rest()
{
    for (size_t s = 0; s < styles; ++s)
    {
        auto& p = parts[s];
        if (p.running && ((Style) s != playing || leaving) && p.gain < 1e-4) { p.running = false; p.wiped = 0; }
        if (p.running || p.wiped >= (size_t) lines) continue;
        if (s == 0) for (auto& t : tanks) t.wipe (p.wiped);
        else if (s == 1 && p.wiped < Drift::strands) drift.wipe (p.wiped);
        else if (s == 2 && p.wiped < Sheet::strands) sheet.wipe (p.wiped);
        ++p.wiped;
    }
}

void Reverb::listen (const double* left, const double* right, int count, bool bands)
{
    const double average = 1 - std::exp (-1 / (0.01 * rate)), fallBrief = std::exp (-1 / (0.003 * rate));
    for (int i = 0; i < count; ++i)
    {
        const auto n = (size_t) i;
        if (bands) room.listen (left[i], right[i]);
        power[0] += average * (left[i] * left[i] - power[0]);
        power[1] += average * (right[i] * right[i] - power[1]);
        level[n] = std::max (power[0], power[1]);
        brief = std::max (std::max (std::abs (left[i]), std::abs (right[i])), brief * fallBrief);
        heard[n] = brief;
    }
}

void Reverb::block (double* left, double* right, int count, float* tail, const Extra* extra)
{
    const auto& s = settings;
    const double turn = 1 - std::exp (-1 / (0.015 * rate)), leave = 1 - std::exp (-1 / (0.08 * rate));
    std::array<float, chunk> a, b, eL, eR, tL, tR;
    std::array<double, chunk> x, y;
    const double ease = 1 - std::exp (-1 / (0.01 * rate)), quick = 1 - std::exp (-1 / (0.016 * rate)), slow = 1 - std::exp (-1 / (0.107 * rate)), bodyFall = 90 / rate;
    const int wanted = (int) std::lround (std::min (s.predelay * 0.001 * rate, mask - 64.0));
    const std::array<double, 2> fed { feed (0), feed (1) };
    for (int i = 0; i < count; ++i)
    {
        const auto n = (size_t) i;
        for (size_t c = 0; c < 2; ++c) feedNow[c] += ease * (fed[c] - feedNow[c]);
        line[0][(size_t) at] = feedNow[0] * (extra != nullptr ? extra->own * left[i] + extra->left[i] : left[i]);
        line[1][(size_t) at] = feedNow[1] * (extra != nullptr ? extra->own * right[i] + extra->right[i] : right[i]);
        if (fade >= 1 && wanted != delay) { nextDelay = wanted; fade = 0; }
        const auto read = [&] (size_t c, int d) { return line[c][(size_t) ((at - d) & mask)]; };
        x[n] = read (0, delay);
        y[n] = read (1, delay);
        if (fade < 1)
        {
            fade = std::min (1.0, fade + 1 / (0.03 * rate));
            x[n] += fade * (read (0, nextDelay) - x[n]);
            y[n] += fade * (read (1, nextDelay) - y[n]);
            if (fade >= 1) delay = nextDelay;
        }
        at = (at + 1) & mask;

        bodyNow += ease * (s.body - bodyNow);
        const double loud = decibels (std::max (std::abs (x[n]), std::abs (y[n])));
        held = std::max (loud, held - bodyFall);
        if (std::abs (bodyNow) > 1e-4)
        {
            const double under = std::max (0.0, -14 - held), g = gain (bodyNow > 0 ? bodyNow * std::min (16.0, under / 2) : bodyNow * std::min (18.0, under / 2));
            for (auto* v : { &x[n], &y[n] })
            {
                *v *= g;
                if (bodyNow > 0) *v += bodyNow * (std::tanh (1.6 * *v) / 1.6 - *v);
            }
        }
        a[n] = (float) x[n];
        b[n] = (float) y[n];
    }
    x.fill (0);
    y.fill (0);
    for (size_t p = 0; p < styles; ++p)
    {
        auto& part = parts[p];
        if (! part.running) continue;
        const bool on = (Style) p == playing && ! leaving;
        std::array<float, chunk> l {}, r {};
        for (int i = 0; i < count; ++i)
        {
            const auto n = (size_t) i;
            part.feed += turn * ((on ? 1 : 0) - part.feed);
            l[n] = (float) (part.feed * a[n]);
            r[n] = (float) (part.feed * b[n]);
        }
        if (p == 0)
        {
            tanks[0].process (l.data(), r.data(), tL.data(), count);
            tanks[1].process (r.data(), l.data(), tR.data(), count);
            early.process (l.data(), r.data(), eL.data(), eR.data(), count);
        }
        else
        {
            if (p == 1) drift.process (l.data(), r.data(), tL.data(), tR.data(), count);
            else sheet.process (l.data(), r.data(), tL.data(), tR.data(), count);
            eL.fill (0);
            eR.fill (0);
        }
        for (int i = 0; i < count; ++i)
        {
            const auto n = (size_t) i;
            if (! on) part.gain -= part.gain * leave;
            x[n] += part.gain * (tL[n] + eL[n]);
            y[n] += part.gain * (tR[n] + eR[n]);
        }
    }
    if (s.centre > 0) centreNow += (1 - std::exp (-count / (0.03 * rate))) * (s.centre - centreNow);
    const double corner = std::tan (std::numbers::pi * centreNow / rate);
    const double sideGoal = s.width <= 0.7 ? s.width / 0.7 : s.width <= 1 ? 1 : 1 + 2.4 * (s.width - 1);
    for (int i = 0; i < count; ++i)
    {
        const auto n = (size_t) i;
        sideNow += ease * (sideGoal - sideNow);
        const double l = x[n], r = y[n], even = std::sqrt (2 / (1 + sideNow * sideNow)), m = (l + r) / 2 * even, d = (l - r) / 2 * even * sideNow;
        const double high = bass[1].tick (bass[0].tick (d, { corner, 1.8477590650, 1, -1.8477590650, -1 }), { corner, 0.7653668647, 1, -0.7653668647, -1 });
        centred += ease * ((s.centre > 0 ? 1 : 0) - centred);
        const double side = centred < 1e-6 ? d : d + centred * (high - d);
        x[n] = m + side;
        y[n] = m - side;
    }
    tone.process (x.data(), y.data(), count);
    if (room.busy()) room.process (x.data(), y.data(), count);
    const double dryGoal = gain (s.dry) * std::cos (s.mix * std::numbers::pi / 2), wetGoal = gain (s.wet) * s.trim * std::sin (s.mix * std::numbers::pi / 2);
    for (int i = 0; i < count; ++i)
    {
        const auto n = (size_t) i;
        const double want = s.ducking * (1 - s.focus) * std::max (0.0, 10 * std::log10 (2 * level[n] + 1e-20) + 35) / 36.7;
        duck += (want > duck ? quick : slow) * (want - duck);
        if (heard[n] > 0.00224) open = s.hold * 0.001 * rate;
        else if (open > 0) open -= 1;
        shut = std::clamp (shut + (! s.gate || open > 0 ? -95 / (0.004 * rate) : 95 / (0.1 * rate)), 0.0, 120.0);
        dryNow += ease * (dryGoal - dryNow);
        wetNow += ease * (wetGoal - wetNow);
        matchNow += ease * (matchGoal - matchNow);
        const double w = wetNow * matchNow * (duck > 1e-4 || shut > 0 ? gain (-duck - shut) : 1) * (shut >= 95 ? 0 : 1);
        if (tail != nullptr) tail[i] = (float) (matchNow * (x[n] + y[n]) / 2);
        left[i] = dryNow * left[i] + w * x[n];
        right[i] = dryNow * right[i] + w * y[n];
    }
}

// Around the listener

void Halls::prepare (double rate)
{
    ease = 1 - std::exp (-1 / (0.02 * rate));
    fresh = true;
}

void Halls::process (std::span<Seat> seats, int count, double share)
{
    constexpr double copy = 0.3, half = std::numbers::sqrt2 / 2;
    if (std::exchange (fresh, false)) now = share;
    const auto others = (double) std::count_if (seats.begin(), seats.end(), [] (const Seat& s) { return ! s.apart; }) - 1;
    for (int done = 0; done < count;)
    {
        Room::Loud loud {};
        bool bands = false;
        for (const auto& s : seats) bands = bands || s.engine->room.busy() || s.engine->settings.ducking * s.engine->settings.focus > 0;
        for (const auto& s : seats) if (! s.apart) for (size_t b = 0; b < loud.size(); ++b) loud[b] = std::max (loud[b], s.engine->room.heardAt (b));
        int n = 0;
        for (const auto& s : seats) n = s.engine->pace (count - done, s.apart ? nullptr : &loud);

        std::array<double, chunk> level {}, heard {}, left {}, right {};
        for (const auto& s : seats)
        {
            s.engine->listen (s.left + done, s.right + done, n, bands);
            if (s.apart) continue;
            const double part = s.single ? half : 1;
            for (size_t i = 0; i < (size_t) n; ++i)
            {
                level[i] = std::max (level[i], s.engine->level[i]);
                heard[i] = std::max (heard[i], s.engine->heard[i]);
                left[i] += part * s.left[(size_t) done + i];
                right[i] += part * s.right[(size_t) done + i];
            }
        }
        now += (1 - std::pow (1 - ease, n)) * (share - now);
        if (std::abs (now - share) < 1e-6) now = share;
        const double give = copy * now, own = 1 / std::sqrt (1 + others * give * give);
        for (size_t k = 0; k < seats.size(); ++k)
        {
            auto& s = seats[k];
            if (s.apart || give <= 0 || others < 1) continue;
            const double part = s.single ? half : 1;
            for (size_t i = 0; i < (size_t) n; ++i)
            {
                const double l = left[i] - part * s.left[(size_t) done + i], r = right[i] - part * s.right[(size_t) done + i];
                extra[k][0][i] = give * own * (s.single ? half * (l + r) : l);
                extra[k][1][i] = give * own * (s.single ? half * (l + r) : r);
            }
        }
        for (size_t k = 0; k < seats.size(); ++k)
        {
            auto& s = seats[k];
            const bool joins = ! s.apart && give > 0 && others >= 1;
            const Reverb::Extra more { extra[k][0].data(), extra[k][1].data(), own };
            if (! s.apart) { s.engine->level = level; s.engine->heard = heard; }
            s.engine->block (s.left + done, s.right + done, n, s.tail != nullptr ? s.tail + done : nullptr, joins ? &more : nullptr);
        }
        done += n;
    }
}
}
