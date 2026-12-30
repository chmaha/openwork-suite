#include "Rest.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace openwork::eq
{
namespace
{
constexpr double probe = -12;
double decibels (double power) { return 10 * std::log10 (power + 1e-14); }
bool meets (Place a, Place b) { return a == b || a == Place::stereo || b == Place::stereo; }
double middle (const Band& b, double rate) { return b.shape == Shape::lowShelf ? std::max (10.0, b.frequency / 6) : b.shape == Shape::highShelf ? std::min (rate * 0.45, b.frequency * 6) : b.frequency; }
}

double Rest::cover (const Band& b, double hz, double rate)
{
    const auto d = prototype (b.shape, b.order, b.frequency, probe, b.q, rate);
    return std::clamp (decibels (analoguePower (d, 2 * std::numbers::pi * hz / rate)) / probe, 0.0, 1.0);
}

Rest::Shares Rest::shares (const std::array<Band, maxBands>& bands, double rate)
{
    Shares s {};
    std::array<size_t, maxBands> used {};
    size_t count = 0;
    for (size_t i = 0; i < bands.size(); ++i) if (covers (bands[i])) used[count++] = i;
    std::array<std::array<double, maxBands>, maxBands> at {};
    for (size_t a = 0; a < count; ++a)
    {
        const auto& own = bands[used[a]];
        s[used[a]] = 1;
        for (size_t b = 0; b < count; ++b)
            if (a != b && meets (own.place, bands[used[b]].place)) at[a][b] = cover (bands[used[b]], middle (own, rate), rate);
    }
    for (int turn = 0; turn < 24; ++turn)
        for (size_t a = 0; a < count; ++a)
        {
            double others = 0;
            for (size_t b = 0; b < count; ++b) others += s[used[b]] * at[a][b];
            s[used[a]] = std::clamp (1 - others, 0.0, 1.0);
        }
    return s;
}

double Rest::wanted (const Wish& w, double level)
{
    constexpr double knee = 6;
    const double slope = 1 - 1 / std::max (1.0, w.ratio), past = w.kind == Kind::down ? level - w.threshold : w.threshold - level;
    const double bent = past <= -knee / 2 ? 0 : past >= knee / 2 ? past : (past + knee / 2) * (past + knee / 2) / (2 * knee);
    const double most = std::min (bent * (w.kind == Kind::expand ? w.ratio - 1 : slope), w.range);
    return w.kind == Kind::up ? most * std::clamp ((level + 80) / 20, 0.0, 1.0) : -most;
}

Band Rest::bare (Band b)
{
    Band c;
    c.on = b.on;
    c.shape = b.shape;
    c.place = b.place;
    c.order = b.order;
    c.frequency = b.frequency;
    c.q = b.q;
    c.range = b.range != 0 ? 1 : 0;
    return c;
}

void Rest::prepare (double sampleRate, int block)
{
    rate = sampleRate;
    gains.assign ((size_t) (block / step) + 2, 0);
    heardLeft.assign ((size_t) block, 0);
    heardRight.assign ((size_t) block, 0);
    for (auto& c : list) c.loaded = false;
    reset();
}

void Rest::reset()
{
    for (auto& c : list)
    {
        c.state = c.earState = {};
        c.share = 0;
        c.dirty = true;
    }
    level = -120;
    kept = held = wet = 0;
    running = false;
    fresh = true;
    live = 0;
}

void Rest::build (Cover& c) const
{
    const auto& b = c.band;
    for (int i = 1; i < entries; ++i)
    {
        const auto d = design (b.shape, b.order, b.frequency, -span * i / (entries - 1), b.q, rate, false);
        c.sections = d.count;
        for (int k = 0; k < d.count; ++k) c.table[(size_t) i][(size_t) k] = SvfCoefficients::from (d.digital[(size_t) k]);
    }
    for (int k = 0; k < c.sections; ++k) c.table[0][(size_t) k] = flat (c.table[1][(size_t) k]);
}

void Rest::set (const Wish& w, const std::array<Band, maxBands>& bands)
{
    const double sign = w.kind == Kind::up ? 1 : -1, reach = sign * std::max (0.1, w.range);
    const bool respan = reach != span;
    wish = w;
    span = reach;
    if (! w.on && ! running) return;
    bool changed = false;
    std::array<Band, maxBands> own;
    for (size_t i = 0; i < own.size(); ++i)
    {
        own[i] = bare (bands[i]);
        own[i].on = covers (bands[i]);
        auto& c = list[i];
        if (own[i] == c.next && ! fresh) { c.dirty = c.dirty || (respan && own[i].on); continue; }
        changed = c.dirty = true;
        c.next = own[i];
        if (own[i].on)
        {
            const auto d = prototype (own[i].shape, own[i].order, own[i].frequency, probe, own[i].q, rate);
            for (int p = 0; p < points; ++p) c.weight[(size_t) p] = (float) std::clamp (decibels (analoguePower (d, 2 * std::numbers::pi * std::min (hertz (p), rate / 2) / rate)) / probe, 0.0, 1.0);
        }
    }
    if (! changed) return;
    const auto s = shares (own, rate);
    for (size_t i = 0; i < list.size(); ++i) list[i].goal = s[i];
    fresh = false;
}

template <typename Pick>
void Rest::through (Cover& c, double* l, double* r, int n, Set& now, std::array<std::array<SvfState, maxSections>, 2>& state, Pick&& goal, double pull) const
{
    const auto place = c.band.place;
    const bool coded = place == Place::mid || place == Place::side, useA = place != Place::right && place != Place::side, useB = place != Place::left && place != Place::mid;
    if (coded) for (int i = 0; i < n; ++i) { const double m = (l[i] + r[i]) / 2; r[i] = (l[i] - r[i]) / 2; l[i] = m; }
    for (int k = 0; k < c.sections; ++k)
    {
        auto& x = now[(size_t) k];
        const SvfCoefficients t = goal ((size_t) k);
        const double u = pull / n, dg = (t.g - x.g) * u, dk = (t.k - x.k) * u, d0 = (t.m0 - x.m0) * u, d1 = (t.m1 - x.m1) * u, d2 = (t.m2 - x.m2) * u;
        for (int i = 0; i < n; ++i)
        {
            x = { x.g + dg, x.k + dk, x.m0 + d0, x.m1 + d1, x.m2 + d2 };
            if (useA) l[i] = state[0][(size_t) k].tick (l[i], x);
            if (useB) r[i] = state[1][(size_t) k].tick (r[i], x);
        }
    }
    if (coded) for (int i = 0; i < n; ++i) { const double m = l[i]; l[i] = m + r[i]; r[i] = m - r[i]; }
}

// The bands as they are now: another shape fades out first and the new one fades in

void Rest::refresh (Cover& c) const
{
    const bool swap = c.loaded && ! (c.next.on && sameKind (c.next, c.band));
    if (! c.dirty || (swap && c.share > 1e-4)) return;
    const bool begins = ! c.loaded || swap;
    c.dirty = false;
    c.loaded = c.next.on;
    c.band = c.next;
    if (begins) c.share = 0;
    if (! c.loaded) return;
    const int before = begins ? 0 : c.sections;
    build (c);
    c.tuned = -1;
    tune (c);
    for (auto k = (size_t) before; k < (size_t) c.sections; ++k)
    {
        c.now[k] = c.table[0][k];
        c.ear[k] = flat (c.earGoal[k]);
        for (size_t side = 0; side < 2; ++side) c.state[side][k] = c.earState[side][k] = {};
    }
}

// The deep cut for listening is squeezed until it takes 6 dB where the band covers half

Band Rest::narrowed (Band b, double rate)
{
    const auto at = [rate] (const Band& x, double gain, double hz) { return decibels (analoguePower (prototype (x.shape, x.order, x.frequency, gain, x.q, rate), 2 * std::numbers::pi * hz / rate)); };
    const double away = b.shape == Shape::lowShelf ? 1 : b.shape == Shape::highShelf ? -1 : 0;
    double low = 0, high = 8;
    const auto edge = [&] (double octaves) { return b.frequency * std::exp2 (away == 0 ? octaves : 0); };
    if (away == 0)
        for (int i = 0; i < 14; ++i) { const double m = (low + high) / 2; (at (b, probe, edge (m)) < probe / 2 ? low : high) = m; }
    const double half = edge (low);
    const auto squeezed = [&] (double by) { auto x = b; if (away == 0) x.q = b.q * std::exp2 (by); else x.frequency = b.frequency * std::exp2 (-away * by); return x; };
    low = 0;
    high = 6;
    for (int i = 0; i < 14; ++i) { const double m = (low + high) / 2; (at (squeezed (m), -deep, half) < -6 ? low : high) = m; }
    return squeezed (low);
}

void Rest::tune (Cover& c) const
{
    if (std::abs (c.goal - c.tuned) < 1e-3) return;
    c.tuned = c.goal;
    const auto b = narrowed (c.band, rate);
    const auto d = design (b.shape, b.order, b.frequency, -deep * std::max (0.02, c.goal), b.q, rate, false);
    for (int k = 0; k < d.count; ++k) c.earGoal[(size_t) k] = SvfCoefficients::from (d.digital[(size_t) k]);
}

void Rest::sense (const double* left, const double* right, int count)
{
    if (! active()) return;
    if (! running)
    {
        reset();
        running = true;
        for (auto& c : list) c.loaded = false;
    }
    std::copy_n (left, count, heardLeft.begin());
    std::copy_n (right, count, heardRight.begin());
    for (int at = 0, slot = 0; at < count; at += step, ++slot)
    {
        const int n = std::min (step, count - at);
        const double passed = 1000 * n / rate;
        for (auto& c : list)
        {
            refresh (c);
            if (! c.loaded) continue;
            if (sameKind (c.next, c.band) && c.next.on) tune (c);
            through (c, heardLeft.data() + at, heardRight.data() + at, n, c.ear, c.earState, [&c] (size_t k) { return c.earGoal[k]; }, 0.1);
        }
        double peak = 0;
        for (int i = at; i < at + n; ++i) peak = std::max (std::max (peak, std::abs (heardLeft[(size_t) i])), std::abs (heardRight[(size_t) i]));
        hear (peak, passed);
        gains[(size_t) slot] = held;
    }
    live.store (held, std::memory_order_relaxed);
    if (! wish.on && std::abs (held) < 1e-3) { held = 0; running = false; live = 0; std::fill (gains.begin(), gains.end(), 0); }
}

void Rest::hear (double peak, double passed)
{
    const double now = 20 * std::log10 (peak + 1e-6);
    if (now >= level) { level = now; kept = 25; }
    else if ((kept -= passed) < 0) level = std::max (now, level - passed * 0.9);
    constexpr double toNinety = 2.302585;
    const double goal = wish.on ? wanted (wish, level) : 0, before = held;
    const bool louder = wish.kind == Kind::down ? std::abs (goal) > std::abs (held) : std::abs (goal) < std::abs (held);
    const double time = wish.on ? std::max (0.05, louder ? wish.attack : wish.release) : 20;
    held = goal + (before - goal) * std::exp (-passed * toNinety / time);
}

void Rest::process (double* left, double* right, int count)
{
    if (! active()) return;
    double last = wet;
    for (int at = 0, slot = 0; at < count; at += step, ++slot)
    {
        const int n = std::min (step, count - at);
        auto *l = left + at, *r = right + at;
        const double gain = gains[(size_t) slot], to = std::pow (10, gain / 20) - 1, by = (to - last) / n;
        for (int i = 0; i < n; ++i)
        {
            last += by;
            l[i] += l[i] * last;
            r[i] += r[i] * last;
        }
        last = to;
        for (auto& c : list)
        {
            if (! c.loaded) continue;
            const double aim = c.next.on && sameKind (c.next, c.band) ? c.goal : 0;
            c.share += (aim - c.share) * (1 - std::exp (-n / (0.008 * rate)));
            const double place = std::clamp (gain / span, 0.0, 1.0) * c.share * (entries - 1), f = place - std::min ((int) place, entries - 2);
            const auto low = (size_t) std::min ((int) place, entries - 2);
            through (c, l, r, n, c.now, c.state, [&] (size_t k)
            {
                const auto &a = c.table[low][k], &b = c.table[low + 1][k];
                return SvfCoefficients { a.g + f * (b.g - a.g), a.k + f * (b.k - a.k), a.m0 + f * (b.m0 - a.m0), a.m1 + f * (b.m1 - a.m1), a.m2 + f * (b.m2 - a.m2) };
            }, 1);
        }
    }
    wet = last;
}

// The same change as a curve, for linear phase

void Rest::add (std::array<std::vector<double>, 4>& curves) const
{
    const double gain = shown();
    if (gain == 0) return;
    std::array<std::array<double, points>, 4> sum {};
    for (const auto& c : list)
    {
        if (! c.next.on) continue;
        const auto place = c.next.place;
        const std::array<bool, 4> into { place == Place::stereo || place == Place::left, place == Place::stereo || place == Place::right, place == Place::mid, place == Place::side };
        for (size_t k = 0; k < 4; ++k)
            if (into[k]) for (size_t p = 0; p < points; ++p) sum[k][p] += c.goal * c.weight[p];
    }
    const double most = std::log (2400.0) / (points - 1);
    for (size_t k = 0; k < 4; ++k)
        for (size_t i = 0; i < curves[k].size(); ++i)
        {
            const double hz = std::max (10.0, (double) i * rate / 2 / (double) (curves[k].size() - 1)), at = std::clamp (std::log (hz / 10) / most, 0.0, points - 1.001), f = at - std::floor (at);
            const auto low = (size_t) at;
            curves[k][i] += gain * ((k < 2 ? 1 : 0) - sum[k][low] - f * (sum[k][low + 1] - sum[k][low]));
        }
}
}
