#include "Limiter.h"
#include <cstddef>

namespace openwork::limiter
{
void Limiter::prepare (double r, int f)
{
    factor = f;
    rate = r;
    reach = (int) std::ceil (0.005 * rate);
    glide = 1 - std::exp (-1 / (0.02 * rate));
    repeat = std::max (1, (int) (0.014 * rate));
    for (auto& c : channel)
    {
        c.line.assign ((size_t) (reach + Peaks::delay + 1), 0);
        c.beside.assign (c.line.size(), 0);
        c.earlier.assign ((size_t) repeat, 0);
        c.recent.prepare (repeat);
        c.needs.assign ((size_t) (reach + 1), 0);
        c.highest.prepare (2 * reach + (int) (0.05 * rate));
        for (auto& b : c.smooth) b.prepare (reach + 1);
    }
    window = 0;
    arrange();
    reset();
}

void Limiter::reset()
{
    for (auto& c : channel)
    {
        std::fill (c.line.begin(), c.line.end(), 0);
        std::fill (c.needs.begin(), c.needs.end(), 0);
        std::fill (c.beside.begin(), c.beside.end(), 0);
        std::fill (c.earlier.begin(), c.earlier.end(), 0);
        c.recent.reset();
        c.peaks.reset();
        c.highest.reset();
        c.fast = c.slow = 0;
        c.gain = 1;
    }
    window = 0;
    arrange();
    head = spot = turn = 0;
    tallest = average = 0;
    level = target;
}

void Limiter::set (const Settings& s)
{
    settings = s;
    arrange();
}

void Limiter::arrange()
{
    const auto part = [this] (double ms) { return ms <= 0 ? 1.0 : 1 - std::exp (-1000 / (ms * rate)); };
    up = part (settings.attack);
    down = part (settings.release);
    quick = part (settings.style.fall);
    crest = part (200);
    target = std::pow (10, settings.gain / 20);
    ceiling = std::pow (10, settings.ceiling / 20);
    top = ceiling * (settings.truePeak ? below : 1);
    const int wanted = std::clamp ((int) std::round (settings.look * rate / 1000), std::max (settings.truePeak ? 12 * factor : 4, (int) (0.0001 * rate)), reach - 4 * factor - 1);
    if (wanted == window) return;
    window = wanted;
    const int a = std::max (1, window / 2), b = std::max (1, (window - a) * 2 / 3), c = std::max (1, window - a - b);
    span = a + b + c - 3;
    for (auto& ch : channel) { ch.smooth[0].reset (a, ch.gain); ch.smooth[1].reset (b, ch.gain); ch.smooth[2].reset (c, ch.gain); }
}

double Limiter::tick (double* const* audio, const double* const* key, int count, int n)
{
    const int size = reach + Peaks::delay + 1, guard = settings.truePeak ? 4 * factor : 1, hold = span + 1 + 2 * guard + (int) (settings.style.hold * rate / 1000), wait = reach - span - guard;
    level += (target - level) * glide;
    std::array<double, channels> need {};
    double most = 0, slowest = 0, least = 1, power = 0;
    for (int c = 0; c < count; ++c)
    {
        auto& ch = channel[(size_t) c];
        const double x = audio[c][n] * level;
        ch.line[(size_t) head] = x;
        power = std::max (power, x * x);
        ch.beside[(size_t) head] = key != nullptr ? std::abs (key[c][n] * level) : 0;
        const auto then = (size_t) ((head - Peaks::delay + size) % size);
        const double between = settings.truePeak ? ch.peaks.next (x) : 0, exact = std::max (std::abs (ch.line[then]), ch.beside[then]);
        const double peak = settings.truePeak ? std::max (between, exact) : exact;
        ch.needs[(size_t) spot] = peak > top ? 20 * std::log10 (peak / top) : 0;
        need[(size_t) c] = ch.needs[(size_t) ((spot - wait + reach + 1) % (reach + 1))];
        most = std::max (most, need[(size_t) c]);
    }
    average += (power - average) * crest;
    tallest = std::max (power, tallest + (power - tallest) * crest);
    const double recover = ! settings.automatic ? down : std::min (1.0, 1000 / (std::max (0.01, settings.release) * rate) * std::clamp (average > 1e-20 ? tallest / average : usualCrest, leastCrest, mostCrest) / usualCrest);
    for (int c = 0; c < count; ++c)
    {
        auto& ch = channel[(size_t) c];
        const double linked = std::max (need[(size_t) c], settings.linkFast * most);
        double held = ch.highest.next (linked, hold);
        const double now = ch.recent.next (linked, repeat), before = std::exchange (ch.earlier[(size_t) turn], now);
        if (settings.steady) held = std::max (held, std::min (now, before));
        ch.slow += (settings.style.share * held - ch.slow) * (settings.style.share * held > ch.slow ? up : recover);
        slowest = std::max (slowest, ch.slow);
        ch.fast = held > ch.fast ? held : ch.fast + (held - ch.fast) * quick;
    }
    for (int c = 0; c < count; ++c)
    {
        auto& ch = channel[(size_t) c];
        double gain = std::pow (10, -std::max ({ ch.fast, ch.slow, settings.linkSlow * slowest }) / 20);
        for (auto& b : ch.smooth) gain = b.next (gain);
        ch.gain = gain;
        least = std::min (least, gain);
        lowest[(size_t) c] = std::min (lowest[(size_t) c], gain);
        const double y = ch.line[(size_t) ((head + 1) % size)] * gain;
        const double kept = std::clamp (y, -ceiling, ceiling);
        audio[c][n] = (settings.removed ? ch.line[(size_t) ((head + 1) % size)] - kept : kept) / (settings.unity ? level : 1);
    }
    turn = (turn + 1) % repeat;
    head = (head + 1) % size;
    spot = (spot + 1) % (reach + 1);
    return least < 1 ? -20 * std::log10 (least) : 0;
}
}
