#include "Engine.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace openwork::eq
{
void Engine::prepare (double sampleRate)
{
    rate = sampleRate;
    reset();
}

void Engine::reset()
{
    for (auto& s : slots)
    {
        s.loaded = false;
        s.dirty = true;
        s.wet = 0;
        s.level = -120;
        s.offset = s.held = 0;
        s.usual = -120;
        s.kept = 0;
        s.state = {};
        s.sense = {};
    }
    for (auto& v : live) v = 0;
}

void Engine::setBand (int index, const Band& b)
{
    auto& s = slots[(size_t) index];
    if (b == s.wanted) return;
    s.wanted = b;
    s.dirty = true;
}

namespace
{
std::array<double, 2> edges (const Band& b)
{
    constexpr double octaves[] { 0, 1, 2, 4, 6 }, sharp[] { 1.355, 1.1, 0.918, 0.751, 0.7071 }, wide[] { 1.414, 1.204, 1.069, 1, 1 };
    const double at = std::clamp (std::log2 (std::max (b.high / b.low, 1.0)), 0.0, 6.0);
    int i = 0;
    while (i < 3 && at > octaves[i + 1]) ++i;
    const double f = (at - octaves[i]) / (octaves[i + 1] - octaves[i]);
    return { sharp[i] + f * (sharp[i + 1] - sharp[i]), wide[i] + f * (wide[i + 1] - wide[i]) };
}

double rangeLift (const Band& b, double rate)
{
    const auto [q, widen] = edges (b);
    const auto warp = [rate] (double hz) { return std::tan (std::numbers::pi * std::min (0.49, hz / rate)); };
    const double middle = warp (std::sqrt (b.low * b.high)), x = warp (b.low / widen) / middle, y = middle / warp (b.high * widen);
    const auto loss = [q = q] (double v) { return (1 - v * v) * (1 - v * v) + v * v / (q * q); };
    return 10 * std::log10 (loss (x) * loss (y));
}
}

void Engine::build (Slot& s) const
{
    const auto& b = s.active;
    s.dynamic = hasGain (b.shape) && ! b.spectral && std::abs (b.range) > 0.01;
    s.entries = ! s.dynamic ? 1 : b.order > 4 || b.shape == Shape::flatTilt || b.order != std::round (b.order) ? 9 : tableSize;
    const int before = s.sections;
    for (int i = 0; i < s.entries; ++i)
    {
        const auto d = design (b.shape, b.order, b.frequency, b.gain + b.range * i / std::max (1, s.entries - 1), b.q, rate, ! s.dynamic);
        s.sections = d.count;
        for (int k = 0; k < d.count; ++k) s.table[(size_t) i][(size_t) k] = SvfCoefficients::from (d.digital[(size_t) k]);
    }
    for (int k = s.sections; k < before; ++k)
        for (int i = 0; i < s.entries; ++i) s.table[(size_t) i][(size_t) k] = { s.now[(size_t) k].g, s.now[(size_t) k].k, 1, 0, 0 };
    for (int k = before; k < s.sections; ++k)
    {
        s.now[(size_t) k] = { s.table[0][(size_t) k].g, s.table[0][(size_t) k].k, 1, 0, 0 };
        s.state[0][(size_t) k] = s.state[1][(size_t) k] = {};
    }
    s.sections = std::max (s.sections, before);
    if (s.dynamic)
    {
        s.senseFilter = senseFilters (b, rate);
        const bool shelf = b.shape == Shape::lowShelf || b.shape == Shape::highShelf;
        s.lift = b.ranged ? rangeLift (b, rate) : shelf ? 0.92 : 2.03 / (1 + std::pow (b.q * std::numbers::sqrt2 / 0.44, 3.27)) - 0.12;
    }
}

std::array<SvfCoefficients, 2> senseFilters (const Band& b, double rate)
{
    const auto make = [rate] (Shape shape, double hz, double q)
    {
        const double g = std::tan (std::numbers::pi * std::min (0.49, hz / rate)), k = 1 / q;
        if (shape == Shape::lowCut) return SvfCoefficients { g, k, 1, -k, -1 };
        if (shape == Shape::highCut) return SvfCoefficients { g, k, 0, 0, 1 };
        return SvfCoefficients { g, k, 0, k, 0 };
    };
    if (b.ranged)
    {
        const auto [q, widen] = edges (b);
        return { make (Shape::lowCut, b.low / widen, q), make (Shape::highCut, b.high * widen, q) };
    }
    const auto shape = b.shape == Shape::lowShelf ? Shape::highCut : b.shape == Shape::highShelf ? Shape::lowCut : Shape::bandPass;
    const double shown = b.q * std::numbers::sqrt2, q = shape == Shape::bandPass ? shown : 1.072 * std::pow (shown, 0.925);
    return { make (shape, b.frequency, q / std::cbrt (1 + std::pow (q / 7.69, 3))), SvfCoefficients {} };
}

void Engine::follow (Slot& s, const double* a, const double* b, int n, bool encode) const
{
    const auto place = heardPlace (s.active);
    const bool useA = place != Place::right && place != Place::side, useB = place != Place::left && place != Place::mid;
    double peak = 0;
    const auto hear = [&s] (size_t c, double x)
    {
        x = s.sense[c][0].tick (x, s.senseFilter[0]);
        return std::abs (s.active.ranged ? s.sense[c][1].tick (x, s.senseFilter[1]) : x);
    };
    for (int i = 0; i < n; ++i)
    {
        const double x = encode ? (a[i] + b[i]) / 2 : a[i], y = encode ? (a[i] - b[i]) / 2 : b[i];
        if (useA) peak = std::max (peak, hear (0, x));
        if (useB) peak = std::max (peak, hear (1, y));
    }
    const auto& band = s.active;
    const auto pace = timesOf (band);
    const double r = std::abs (band.range), passed = 1000 * n / rate;
    const auto glide = [passed] (double milliseconds) { return 1 - std::exp (-passed / milliseconds); };
    const double fall = std::clamp (709 / band.frequency, 0.23, 60.0);
    peak *= std::pow (10, s.lift / 20);
    const double top = std::pow (10, s.level / 20);
    s.kept = peak >= top ? 0.7 + 117 / band.frequency : s.kept - passed;
    s.level = 20 * std::log10 (std::max (std::max (peak, top * std::exp (-std::clamp (-s.kept, 0.0, passed) / fall)), 1e-6));
    constexpr double root = 6.3 / 20;
    const double now = std::pow (10, root * s.level), old = std::pow (10, root * s.usual), slower = 1 + 432 / band.frequency;
    s.usual = std::max (-120.0, std::log10 (old + (now - old) * glide ((now > old ? 17.9 : 2334) * slower)) / root);
    const double threshold = band.automatic ? std::max (s.usual, -41.54) - r + 1.54 : band.threshold;
    const double goal = softKnee (s.level - threshold, r) / std::max (r, 1e-3);
    s.held += (goal - s.held) * glide (goal > s.held ? pace.attack : pace.hold);
    s.offset = s.held > s.offset ? s.held : s.offset + (s.held - s.offset) * glide (pace.release);
}

void Engine::sense (const double* left, const double* right, int count, const double* sideLeft, const double* sideRight)
{
    for (size_t k = 0; k < slots.size(); ++k)
    {
        auto& s = slots[k];
        if (s.dirty)
        {
            s.active = s.wanted;
            s.dirty = false;
            s.dynamic = false;
            if (s.active.on) build (s);
        }
        if (! s.dynamic)
        {
            s.offset = s.held = 0;
            live[k].store (0, std::memory_order_relaxed);
            heard[k].store (-120, std::memory_order_relaxed);
            continue;
        }
        const bool side = s.active.external && sideLeft != nullptr, mid = s.active.place == Place::mid || s.active.place == Place::side;
        for (int at = 0; at < count; at += step) follow (s, (side ? sideLeft : left) + at, (side ? sideRight : right) + at, std::min (step, count - at), mid);
        live[k].store (s.offset * s.active.range, std::memory_order_relaxed);
        heard[k].store (s.level, std::memory_order_relaxed);
    }
}

void Engine::run (Slot& s, double* left, double* right, int count, const double* sideLeft, const double* sideRight, std::atomic<double>& shown)
{
    if (! s.loaded && ! s.wanted.on) return;
    const bool swap = ! s.loaded || ! sameKind (s.wanted, s.active);
    if (s.dirty && (! swap || s.wet == 0))
    {
        const bool fresh = swap || s.wet == 0;
        s.active = s.wanted;
        s.dirty = false;
        if (fresh) s.sections = 0;
        build (s);
        if (fresh)
        {
            s.now = s.table[0];
            s.state = {};
            s.sense = {};
            s.offset = s.held = 0;
            s.level = s.usual = -120;
        }
        s.loaded = true;
    }
    const double wetTarget = s.wanted.on && ! (s.dirty && swap) ? 1 : 0;
    if (wetTarget == 0 && s.wet == 0)
    {
        s.loaded = s.wanted.on;
        s.dirty = true;
        shown.store (0, std::memory_order_relaxed);
        return;
    }

    const double glide = 1 - std::exp (-step / (0.004 * rate)), wetStep = 1 / (0.006 * rate);
    const auto place = s.active.place;
    const bool mid = place == Place::mid || place == Place::side;
    const bool useA = place != Place::right && place != Place::side, useB = place != Place::left && place != Place::mid;
    const double range = s.active.range;

    for (int at = 0; at < count; at += step)
    {
        const int n = std::min (step, count - at);
        auto* l = left + at;
        auto* r = right + at;
        if (mid)
            for (int i = 0; i < n; ++i)
            {
                const double m = (l[i] + r[i]) / 2, d = (l[i] - r[i]) / 2;
                l[i] = m;
                r[i] = d;
            }
        Set goal = s.table[0];
        if (s.dynamic)
        {
            if (s.active.external && sideLeft != nullptr) follow (s, sideLeft + at, sideRight + at, n, mid);
            else follow (s, l, r, n, false);
            const double place17 = std::clamp (s.offset, 0.0, 1.0) * (s.entries - 1);
            const int low = std::min ((int) place17, s.entries - 2);
            const double f = place17 - low;
            for (int k = 0; k < s.sections; ++k)
            {
                const auto &a = s.table[(size_t) low][(size_t) k], &b = s.table[(size_t) low + 1][(size_t) k];
                goal[(size_t) k] = { a.g + f * (b.g - a.g), a.k + f * (b.k - a.k), a.m0 + f * (b.m0 - a.m0), a.m1 + f * (b.m1 - a.m1), a.m2 + f * (b.m2 - a.m2) };
            }
        }
        const double pull = s.dynamic ? std::max (glide, 0.5) : glide;
        double dryA[step], dryB[step];
        std::copy_n (l, n, dryA);
        std::copy_n (r, n, dryB);
        for (int k = 0; k < s.sections; ++k)
        {
            auto& c = s.now[(size_t) k];
            const auto& t = goal[(size_t) k];
            const double u = pull / n;
            const double dg = (t.g - c.g) * u, dk = (t.k - c.k) * u, d0 = (t.m0 - c.m0) * u, d1 = (t.m1 - c.m1) * u, d2 = (t.m2 - c.m2) * u;
            auto &a = s.state[0][(size_t) k], &b = s.state[1][(size_t) k];
            for (int i = 0; i < n; ++i)
            {
                c.g += dg;
                c.k += dk;
                c.m0 += d0;
                c.m1 += d1;
                c.m2 += d2;
                if (useA) l[i] = a.tick (l[i], c);
                if (useB) r[i] = b.tick (r[i], c);
            }
        }
        for (int i = 0; i < n; ++i)
        {
            s.wet = std::clamp (s.wet + (wetTarget > 0 ? wetStep : -wetStep), 0.0, 1.0);
            const double a = dryA[i] + s.wet * (l[i] - dryA[i]), b = dryB[i] + s.wet * (r[i] - dryB[i]);
            l[i] = mid ? a + b : a;
            r[i] = mid ? a - b : b;
        }
    }
    shown.store (s.dynamic ? s.offset * range : 0, std::memory_order_relaxed);
}

void Engine::process (double* left, double* right, int count, const double* sideLeft, const double* sideRight)
{
    for (int i = 0; i < maxBands; ++i)
    {
        const auto& s = slots[(size_t) i];
        run (slots[(size_t) i], left, right, count, sideLeft, sideRight, live[(size_t) i]);
        heard[(size_t) i].store (s.loaded && s.dynamic ? s.level : -120, std::memory_order_relaxed);
    }
}
}
