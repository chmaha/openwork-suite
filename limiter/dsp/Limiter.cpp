#include "Limiter.h"
#include <cstddef>

namespace openwork::limiter
{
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
    up = part (settings.attack * settings.style.attack);
    down = part (settings.release * settings.style.release);
    brisk = part (settings.style.quickBack);
    extraUp = part (settings.style.extraAttack);
    extraDown = part (settings.style.extraRelease);
    crest = part (200);
    target = std::pow (10, settings.gain / 20);
    ceiling = std::pow (10, settings.ceiling / 20);
    int wanted = std::clamp ((int) std::ceil (settings.look * rate / 1000 - 1e-6), std::max (1, (int) ((settings.truePeak ? 0.0001 : 0.00005) * rate)), brief - factor);
    const auto& style = settings.style;
    const bool draws = style.draw != Style::Draw::none;
    if (draws && ! style.rounded) wanted = 1;
    reach = draws ? far : brief;
    const double most = style.limit * (1 - std::min (1.0, std::pow (10, -settings.drive / 20)));
    limit = style.limit <= 0 ? 1e9 : style.draw == Style::Draw::decibels ? -std::log (1 - most) : most;
    for (auto& c : channel)
    {
        c.bell.set ((int) (style.soft * rate / 1000));
        c.ring.set ((int) (style.quick * rate / 1000));
    }
    late = (int) (style.ahead * rate / 1000) + channel[0].bell.length() / 2;
    sharp = (int) (style.quick * rate / 1000);
    const int holds = wanted + (factor > 1 ? 1 : 0);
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

double Limiter::drawn (Channel& ch, double recover)
{
    const auto& s = settings.style;
    const int room = 2 * far + 2;
    const bool decibels = s.draw == Style::Draw::decibels;
    const auto part = [&] (double ms) { return std::max (1, (int) (ms * rate / 1000)); };
    const auto raw = [&] (const std::vector<double>& from, int ahead) { return from[(size_t) ((spot - wait + ahead + room) % room)]; };
    const double line = ch.lines.at (wait);
    double held = ch.highest.next (line, hold), sustained = raw (ch.raw, late);
    const double now = ch.recent.next (line, repeat), before = std::exchange (ch.earlier[(size_t) turn], now);
    if (settings.steady) { held = std::max (held, std::min (now, before)); sustained = std::max (sustained, std::min (now, before)); }
    sustained = ch.whole.next (sustained, part (s.hold));
    if (decibels && sustained > 0) sustained = -std::log (1 - sustained);
    sustained = std::min (sustained, limit);
    const double rest = ch.rests.next (sustained, part (s.wait));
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

double Limiter::tick (double* const* audio, const double* const* key, int count, int n)
{
    const int size = reach + Peaks::delay + 1, room = 2 * far + 2;
    const bool draws = settings.style.draw != Style::Draw::none;
    level += (target - level) * glide;
    std::array<double, channels> peak {};
    double most = 0, power = 0;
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
    average += (power - average) * crest;
    tallest = std::max (power, tallest + (power - tallest) * crest);
    const double recover = ! settings.automatic ? down : std::min (1.0, 1000 / (std::max (0.01, settings.release * settings.style.release) * rate) * std::clamp (average > 1e-20 ? tallest / average : usualCrest, leastCrest, mostCrest) / usualCrest);
    const auto away = [] (double p) { return p > 1 ? 1 - 1 / p : 0; };
    const bool due = factor == 1 || n == (reach + Peaks::delay) % factor;
    const auto oldest = (size_t) ((head + 1) % size);
    double least = 1;
    for (int c = 0; c < count; ++c)
    {
        auto& ch = channel[(size_t) c];
        const double own = peak[(size_t) c];
        ch.needs[(size_t) spot] = away (own + (most - own) * settings.linkFast);
        ch.raw[(size_t) spot] = away (own + (most - own) * settings.linkSlow);
        if (draws)
        {
            ch.lines.next (own + (most - own) * settings.linkFast, ch.needs[(size_t) spot], settings.style.draw == Style::Draw::decibels);
            const double taken = drawn (ch, recover);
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
        ch.gain = 1 - smoothed (ch);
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
