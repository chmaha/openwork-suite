#include "Limiter.h"
#include <cstddef>

namespace openwork::limiter
{
// Measured lengths in ms, by lookahead and by attack

using Table = std::array<std::array<double, 2>, 12>;
static constexpr Table stretches {{ { 0.1, 0.02 }, { 0.2, 0.02 }, { 0.3, 0.02 }, { 0.4, 0.02 }, { 0.5, 0.03 }, { 0.7, 0.13 }, { 1, 0.44 }, { 1.5, 1.1 }, { 2, 2.02 }, { 3, 3.02 }, { 4, 4.02 }, { 5, 5.02 } }};
static constexpr Table leads {{ { 0, 0 }, { 0.2, 0.104 }, { 0.3, 0.146 }, { 0.4, 0.208 }, { 0.5, 0.292 }, { 0.7, 0.479 }, { 1, 0.792 }, { 1.5, 1.27 }, { 2, 1.77 }, { 3, 2.667 }, { 4, 3.542 }, { 5, 4.438 } }};
static constexpr Table sustains {{ { 0.1, 0.02 }, { 0.2, 0.03 }, { 0.3, 0.063 }, { 0.4, 0.125 }, { 0.5, 0.23 }, { 0.7, 0.6 }, { 1, 0.96 }, { 1.5, 1.36 }, { 2, 1.72 }, { 3, 2.29 }, { 4, 2.7 }, { 5, 2.93 } }};
static constexpr std::array<std::array<double, 2>, 5> rests {{ { 0.2, 7 }, { 0.5, 20 }, { 1, 39 }, { 3, 34 }, { 5, 34 } }};
static constexpr std::array<std::array<double, 2>, 9> starts {{ { 0, 0 }, { 2.2, 4.2 }, { 8.2, 20 }, { 36, 36 }, { 56, 46 }, { 112, 80 }, { 247, 200 }, { 570, 870 }, { 1750, 200000 } }};
static constexpr std::array<std::array<double, 2>, 6> paces {{ { 0.3, 1 }, { 2.2, 16 }, { 8.2, 81 }, { 36, 256 }, { 1750, 625 }, { 2000, 1296 } }};

template <typename T> static double between (const T& table, double x)
{
    size_t i = 1;
    while (i + 1 < table.size() && table[i][0] < x) ++i;
    const auto &a = table[i - 1], &b = table[i];
    return a[1] + (b[1] - a[1]) * std::clamp ((x - a[0]) / (b[0] - a[0]), 0.0, 1.0);
}

void Limiter::prepare (double r, int f)
{
    factor = f;
    rate = r;
    reach = brief = (int) std::ceil (0.005 * rate);
    far = (int) std::ceil (0.055 * rate) + 2 * factor + 2;
    glide = 1 - std::exp (-1 / (0.02 * rate));
    repeat = std::max (1, (int) (0.014 * rate));
    kernel.assign ((size_t) (brief + factor), 0);
    for (auto& c : channel)
    {
        c.line.assign ((size_t) (far + Peaks::delay + 1), 0);
        c.beside.assign (c.line.size(), 0);
        c.earlier.assign ((size_t) repeat, 0);
        c.recent.prepare (repeat);
        c.needs.assign ((size_t) (2 * far + 2), 0);
        c.lines.prepare (rate, 2 * far + 2);
        c.rests.prepare (far);
        c.sudden.prepare (far);
        c.bell.prepare (far);
        c.ring.prepare (far);
        c.raw.assign (c.needs.size(), 0);
        c.held.assign (2 * kernel.size(), 0);
        c.highest.prepare (2 * brief);
        c.whole.prepare (far);
    }
    window = 0;
    arrange();
    reset();
}

void Limiter::reset()
{
    for (auto& c : channel)
    {
        for (auto* all : { &c.line, &c.needs, &c.raw, &c.beside, &c.earlier, &c.held }) std::fill (all->begin(), all->end(), 0);
        c.recent.reset();
        c.peaks.reset();
        c.highest.reset();
        c.whole.reset();
        c.rests.reset();
        c.sudden.reset();
        c.lines.reset();
        c.bell.reset();
        c.ring.reset();
        c.brisk = 0;
        c.last.fill (0);
        c.fast = c.slow = c.extra = 0;
        c.gain = 1;
        c.quiet = 0;
    }
    window = 0;
    arrange();
    head = spot = turn = at = 0;
    tallest = average = 0;
    level = target;
}

void Limiter::set (const Settings& s)
{
    const bool other = (s.style.draw != Style::Draw::none) != (settings.style.draw != Style::Draw::none);
    settings = s;
    arrange();
    if (other) reset();
}

void Limiter::arrange()
{
    const auto part = [this] (double ms) { return ms <= 0 ? 1.0 : 1 - std::exp (-1000 / (ms * rate)); };
    const double pressed = settings.style.held ? 36 * between (paces, settings.attack) / between (paces, 36) : settings.style.attack != 1 ? between (starts, settings.attack) : settings.attack;
    up = part (pressed * settings.style.attack);
    down = part (settings.release * settings.style.release);
    brisk = part (settings.style.quickBack);
    extraUp = part (settings.style.extraAttack);
    extraDown = part (settings.style.extraRelease);
    back = settings.release * settings.style.release;
    if (settings.style.draw != Style::Draw::none)
    {
        const double pace = between (paces, settings.attack);
        back = settings.style.down.at (settings.release);
        up = part (settings.style.up.at (pace));
        down = part (back);
        extraUp = part (settings.style.extraUp.at (pace));
        extraDown = part (settings.style.extraDown.at (settings.release));
    }
    crest = part (200);
    target = std::pow (10, settings.gain / 20);
    ceiling = std::pow (10, settings.ceiling / 20);
    int wanted = std::clamp ((int) std::ceil (settings.look * rate / 1000 - 1e-6), std::max (1, (int) ((settings.truePeak ? 0.0001 : 0.00005) * rate)), brief - factor);
    const auto& style = settings.style;
    const bool draws = style.draw != Style::Draw::none;
    if (draws && style.round == Style::Round::none) wanted = 1;
    reach = draws ? far : brief;
    const double most = style.limit * (1 - std::min (1.0, std::pow (10, -settings.drive / 20)));
    limit = style.limit <= 0 ? 1e9 : style.draw == Style::Draw::decibels ? -std::log (1 - most) : most;
    for (auto& c : channel)
    {
        c.bell.set ((int) (style.soft * rate / 1000));
        c.ring.set ((int) (style.quick * rate / 1000));
    }
    late = (int) (std::min (style.ahead.at (between (paces, settings.attack)), 44 - style.soft / 2) * rate / 1000) + channel[0].bell.length() / 2;
    sustain = std::max (1, (int) std::lround ((style.early ? between (sustains, settings.look) : style.hold) * rate / 1000));
    eased = std::max (1, (int) ((style.early ? between (rests, settings.look) : style.wait) * rate / 1000));
    if (style.early) late = sustain;
    sharp = (int) (style.quick * rate / 1000);
    const int holds = wanted + (factor > 1 ? 1 : 0);
    flat = reach - (factor > 1 ? factor / 2 : 0);
    still = factor > 1 ? 2 : 1;
    stretch = std::max (1, (int) std::lround (between (stretches, settings.look) * rate / 1000));
    lead = (int) std::lround (between (leads, settings.look) * rate / 1000);
    if (wanted == window && holds == hold && wait == reach - (hold + taps - 2) / 2) return;
    window = wanted;
    hold = holds;
    taps = window + factor - 1;
    wait = reach - (hold + taps - 2) / 2;
    shape (kernel, window, factor);
    for (auto& c : channel) std::fill (c.held.begin(), c.held.end(), 1 - c.gain);
    for (auto& c : channel) c.quiet = 0;
}

void Limiter::shape (std::vector<double>& to, int length, int repeats)
{
    const auto bessel = [] (double x) { double sum = 1, term = 1; for (int k = 1; k < 30; ++k) { term *= x * x / (4.0 * k * k); sum += term; } return sum; };
    std::fill (to.begin(), to.end(), 0);
    double sum = 0;
    for (int i = 0; i < length; ++i)
    {
        const double w = 2.0 * (i + 1) / (length + 1) - 1, v = bessel (bell * std::sqrt (1 - w * w));
        for (int k = 0; k < repeats; ++k) to[(size_t) (i + k)] += v;
        sum += v * repeats;
    }
    for (auto& v : to) v /= sum;
}

double Limiter::smoothed (const Channel& c) const
{
    if (c.quiet >= taps) return 0;
    const double* x = c.held.data() + at + (int) kernel.size() - taps;
    const double* k = kernel.data();
    std::array<double, 8> sums {};
    int i = 0;
    for (; i + 8 <= taps; i += 8)
        for (int j = 0; j < 8; ++j) sums[(size_t) j] += x[i + j] * k[i + j];
    double sum = 0;
    for (; i < taps; ++i) sum += x[i] * k[i];
    for (double v : sums) sum += v;
    return sum;
}

double Limiter::drawn (Channel& ch, double recover, int from, int length)
{
    const auto& s = settings.style;
    const int room = 2 * far + 2;
    const bool decibels = s.draw == Style::Draw::decibels;
    const auto raw = [&] (const std::vector<double>& all, int ahead) { return all[(size_t) ((spot - from + ahead + room) % room)]; };
    const double line = ch.lines.at (from);
    double held = ch.highest.next (line, length), sustained = raw (ch.raw, late);
    const double now = ch.recent.next (line, repeat), before = std::exchange (ch.earlier[(size_t) turn], now);
    if (settings.steady) { held = std::max (held, std::min (now, before)); sustained = std::max (sustained, std::min (now, before)); }
    sustained = ch.whole.next (sustained, sustain);
    if (decibels && sustained > 0) sustained = -std::log (1 - sustained);
    sustained = std::min (sustained, limit);
    const double rest = ch.rests.next (sustained, eased);
    const auto follow = [] (double& z, double to, double floor, double up, double down) { if (to > z) z += (to - z) * up; else if (floor < z) z += (floor - z) * down; if (z < 1e-12) z = 0; };
    follow (ch.slow, sustained, rest, up, recover);
    follow (ch.extra, sustained * s.extra, rest * s.extra, extraUp, extraDown);
    double slow = ch.bell.next (std::max (ch.slow, ch.extra));
    if (decibels) slow = slow > 0 ? 1 - std::exp (-slow) : 0;
    if (s.quick > 0)
    {
        const double top = ch.sudden.next (raw (ch.needs, sharp - 1), sharp);
        ch.brisk = top > ch.brisk ? top : ch.brisk + (top - ch.brisk) * brisk;
        if (ch.brisk < 1e-12) ch.brisk = 0;
        slow = std::max (slow, ch.ring.next (ch.brisk));
    }
    return std::max (held, std::min (0.9999, slow));
}

bool Limiter::settled (int count) const
{
    for (size_t c = 0; c < (size_t) count; ++c)
        if (const auto& ch = channel[c]; ch.slow > 0 || ch.extra > 0 || (settings.style.quick > 0 && ch.brisk > 0) || ch.gain < 1 || ch.quiet < taps) return false;
    return true;
}

void Limiter::idle (int samples)
{
    most = power = calm = 0;
    for (int n = 0; n < samples; ++n)
    {
        level += (target - level) * glide;
        drift();
    }
}

void Limiter::measure (const double* const* audio, const double* const* key, int count, int n)
{
    const int size = reach + Peaks::delay + 1;
    level += (target - level) * glide;
    most = power = 0;
    for (int c = 0; c < count; ++c)
    {
        auto& ch = channel[(size_t) c];
        const double x = audio[c][n] * level;
        ch.line[(size_t) head] = x;
        power = std::max (power, x * x);
        ch.beside[(size_t) head] = key != nullptr ? std::abs (key[c][n] * level) : 0;
        const auto then = (size_t) ((head - Peaks::delay + size) % size);
        const double exact = std::max (std::abs (ch.line[then]), ch.beside[then]);
        peak[(size_t) c] = (settings.truePeak ? std::max (ch.peaks.next (x), exact) : exact) / ceiling;
        most = std::max (most, peak[(size_t) c]);
    }
    calm = most;
}

double Limiter::act (double* const* audio, int count, int n, double pairing, double calmPairing)
{
    const int size = reach + Peaks::delay + 1, room = 2 * far + 2;
    const bool draws = settings.style.draw != Style::Draw::none;
    const double linkFast = settings.linkFast * pairing, linkSlow = settings.linkSlow * calmPairing;
    drift();
    const double recover = ! settings.automatic ? down : std::min (1.0, 1000 / (std::max (0.01, back) * rate) * std::clamp (average > 1e-20 ? tallest / average : usualCrest, leastCrest, mostCrest) / usualCrest);
    const auto away = [] (double p) { return p > 1 ? 1 - 1 / p : 0; };
    const bool due = factor == 1 || n == (reach + Peaks::delay) % factor;
    const auto oldest = (size_t) ((head + 1) % size);
    double least = 1;
    for (int c = 0; c < count; ++c)
    {
        auto& ch = channel[(size_t) c];
        const double own = peak[(size_t) c];
        ch.needs[(size_t) spot] = away (own + (most - own) * linkFast);
        ch.raw[(size_t) spot] = away (own + (calm - own) * linkSlow);
        if (draws)
        {
            ch.lines.next (own + (most - own) * linkFast, ch.needs[(size_t) spot], settings.style.draw == Style::Draw::decibels);
            const bool beside = settings.style.round == Style::Round::beside;
            double taken = drawn (ch, recover, beside ? flat : wait, beside ? still : hold);
            if (beside)
            {
                ch.last[(size_t) (n % factor)] = taken;
                taken = ch.sudden.next (ch.lines.at (reach - lead), stretch);
            }
            ch.quiet = taken > 0 ? 0 : std::min (ch.quiet + 1, taps);
            ch.held[(size_t) at] = ch.held[(size_t) at + kernel.size()] = taken;
            continue;
        }
        const double linked = ch.needs[(size_t) ((spot - wait + room) % room)];
        double held = ch.highest.next (linked, hold), sustained = settings.style.held ? ch.whole.next (ch.raw[(size_t) ((spot - wait + room) % room)], hold) : ch.raw[(size_t) ((spot - wait - hold + 1 + room) % room)];
        const double now = ch.recent.next (linked, repeat), before = std::exchange (ch.earlier[(size_t) turn], now);
        if (settings.steady) { held = std::max (held, std::min (now, before)); sustained = std::max (sustained, std::min (now, before)); }
        const double brief = settings.style.extra * sustained;
        sustained *= settings.style.share;
        ch.slow += (sustained - ch.slow) * (sustained > ch.slow ? up : recover);
        ch.extra += (brief - ch.extra) * (brief > ch.extra ? extraUp : extraDown);
        if (ch.slow < 1e-12) ch.slow = 0;
        if (ch.extra < 1e-12) ch.extra = 0;
        const double taken = std::max (held, std::min (1.0, ch.slow + ch.extra));
        ch.quiet = taken > 0 ? 0 : std::min (ch.quiet + 1, taps);
        ch.held[(size_t) at] = ch.held[(size_t) at + kernel.size()] = taken;
    }
    at = (at + 1) % (int) kernel.size();
    for (int c = 0; due && c < count; ++c)
    {
        auto& ch = channel[(size_t) c];
        double away = smoothed (ch);
        if (settings.style.draw != Style::Draw::none && settings.style.round == Style::Round::beside)
        {
            double sum = 0;
            for (int i = 0; i < factor; ++i) sum += ch.last[(size_t) i];
            away = std::max (away, sum / factor);
        }
        ch.gain = 1 - away;
        least = std::min (least, ch.gain);
        lowest[(size_t) c] = std::min (lowest[(size_t) c], ch.gain);
        const double x = ch.line[oldest], kept = std::clamp (x * ch.gain, -ceiling, ceiling);
        audio[c][n] = (settings.removed ? x - kept : kept) / (settings.unity ? level : 1);
    }
    turn = (turn + 1) % repeat;
    head = (head + 1) % size;
    spot = (spot + 1) % room;
    return least < 1 ? -20 * std::log10 (least) : 0;
}
}
