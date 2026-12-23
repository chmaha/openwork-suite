#include "Limiter.h"

namespace openwork::limiter
{
// Peaks between samples

constexpr std::array<std::array<float, 12>, 2> standard {{
    { 0.001708984375f, 0.010986328125f, -0.0196533203125f, 0.033203125f, -0.0594482421875f, 0.1373291015625f, 0.97216796875f, -0.102294921875f, 0.047607421875f, -0.026611328125f, 0.014892578125f, -0.00830078125f },
    { -0.0291748046875f, 0.029296875f, -0.0517578125f, 0.089111328125f, -0.16650390625f, 0.465087890625f, 0.77978515625f, -0.2003173828125f, 0.1015625f, -0.0582275390625f, 0.0330810546875f, -0.0189208984375f } }};

Peaks::Peaks()
{
    const double pi = std::numbers::pi;
    const auto bessel = [] (double x) { double sum = 1, term = 1; for (int k = 1; k < 30; ++k) { term *= x * x / (4.0 * k * k); sum += term; } return sum; };
    for (int p = 0; p < phases; ++p)
    {
        double sum = 0;
        std::array<double, taps> h {};
        for (int i = 0; i < taps; ++i)
        {
            const double t = i - delay + (double) p / phases, w = t / (taps / 2.0);
            h[(size_t) i] = std::abs (w) > 1 ? 0 : (t == 0 ? 1 : std::sin (pi * t) / (pi * t)) * bessel (6.5 * std::sqrt (1 - w * w)) / bessel (6.5);
            sum += h[(size_t) i];
        }
        for (int i = 0; i < taps; ++i) filter[(size_t) i][(size_t) p] = (float) (h[(size_t) i] / sum);
    }
}

double Peaks::next (double x)
{
    past[(size_t) head] = past[(size_t) (head + taps)] = (float) x;
    head = (head + 1) % taps;
    const float* from = past.data() + head;
    std::array<double, phases + 2> y;
    y[0] = last[0];
    y[1] = last[1];
    std::array<float, phases> sum {};
    for (int i = 0; i < taps; ++i)
    {
        const float v = from[taps - 1 - i];
        const float* f = filter[(size_t) i].data();
        for (size_t p = 0; p < phases; ++p) sum[p] += f[p] * v;
    }
    for (size_t p = 0; p < phases; ++p) y[p + 2] = sum[p];
    last = { y[phases], y[phases + 1] };
    double most = 0;
    for (const auto& f : standard)
    {
        float ahead = 0, behind = 0;
        for (int i = 0; i < 12; ++i)
        {
            ahead += f[(size_t) i] * from[delay + 5 - i];
            behind += f[(size_t) (11 - i)] * from[delay + 5 - i];
        }
        most = std::max ({ most, (double) std::abs (ahead), (double) std::abs (behind) });
    }
    for (size_t i = 1; i <= phases; ++i)
    {
        const double a = std::abs (y[i - 1]), b = std::abs (y[i]), c = std::abs (y[i + 1]);
        most = std::max ({ most, b, c });
        if (b >= a && b >= c && a + c < 2 * b) most = std::max (most, b + (a - c) * (a - c) / (8 * (2 * b - a - c)));
    }
    return most;
}

// Highest value in a sliding window

void Highest::prepare (int most)
{
    size_t size = 1;
    while (size < (size_t) most + 2) size *= 2;
    value.assign (size, 0);
    when.assign (size, 0);
    mask = size - 1;
    reset();
}

void Highest::reset() { first = last = now = 0; }

double Highest::next (double x, int window)
{
    while (last > first && value[(size_t) (last - 1) & mask] <= x) --last;
    value[(size_t) last & mask] = x;
    when[(size_t) last++ & mask] = now;
    while (when[(size_t) first & mask] <= now - window) ++first;
    ++now;
    return value[(size_t) first & mask];
}

// Moving average

void Box::reset (int l, double value)
{
    length = l;
    head = 0;
    const double kept = std::floor (value * (double) (1LL << 40));
    std::fill (line.begin(), line.end(), kept / (double) (1LL << 40));
    sum = (long long) kept * length;
}

double Box::next (double x)
{
    constexpr double one = (double) (1LL << 40);
    const double kept = std::floor (x * one);
    sum += (long long) kept - (long long) (line[(size_t) head] * one);
    line[(size_t) head] = kept / one;
    head = head + 1 == length ? 0 : head + 1;
    return (double) sum / one / length;
}

// Limiter

void Limiter::prepare (double r)
{
    rate = r;
    reach = (int) std::ceil (0.005 * rate);
    glide = 1 - std::exp (-1 / (0.02 * rate));
    for (auto& c : channel)
    {
        c.line.assign ((size_t) (reach + Peaks::delay + 1), 0);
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
        c.peaks.reset();
        c.highest.reset();
        c.fast = c.slow = 0;
        c.gain = 1;
    }
    window = 0;
    arrange();
    head = spot = 0;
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
    target = std::pow (10, settings.gain / 20);
    ceiling = std::pow (10, settings.ceiling / 20);
    top = ceiling * (settings.truePeak ? 0.998 : 1);
    const int wanted = std::clamp ((int) std::round (settings.look * rate / 1000), std::max (settings.truePeak ? 12 : 4, (int) (0.0001 * rate)), reach - 5);
    if (wanted == window) return;
    window = wanted;
    const int a = std::max (1, window / 2), b = std::max (1, (window - a) * 2 / 3), c = std::max (1, window - a - b);
    span = a + b + c - 3;
    for (auto& ch : channel) { ch.smooth[0].reset (a, ch.gain); ch.smooth[1].reset (b, ch.gain); ch.smooth[2].reset (c, ch.gain); }
}

double Limiter::tick (double* const* audio, int count, int n)
{
    const int size = reach + Peaks::delay + 1, guard = settings.truePeak ? 4 : 1, hold = span + 1 + 2 * guard + (int) (settings.style.hold * rate / 1000), wait = reach - span - guard;
    level += (target - level) * glide;
    std::array<double, channels> need {};
    double most = 0, slowest = 0, least = 1;
    for (int c = 0; c < count; ++c)
    {
        auto& ch = channel[(size_t) c];
        const double x = audio[c][n] * level;
        ch.line[(size_t) head] = x;
        const double between = ch.peaks.next (x), exact = std::abs (ch.line[(size_t) ((head - Peaks::delay + size) % size)]);
        const double peak = settings.truePeak ? std::max (between, exact) : exact;
        ch.needs[(size_t) spot] = peak > top ? 20 * std::log10 (peak / top) : 0;
        need[(size_t) c] = ch.needs[(size_t) ((spot - wait + reach + 1) % (reach + 1))];
        most = std::max (most, need[(size_t) c]);
    }
    for (int c = 0; c < count; ++c)
    {
        auto& ch = channel[(size_t) c];
        const double linked = std::max (need[(size_t) c], settings.linkFast * most);
        const double held = ch.highest.next (linked, hold);
        ch.slow += (settings.style.share * held - ch.slow) * (settings.style.share * held > ch.slow ? up : down);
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
        const double y = ch.line[(size_t) ((head + 1) % size)] * gain;
        const double kept = std::clamp (y, -ceiling, ceiling);
        audio[c][n] = (settings.removed ? ch.line[(size_t) ((head + 1) % size)] - kept : kept) / (settings.unity ? level : 1);
    }
    head = (head + 1) % size;
    spot = (spot + 1) % (reach + 1);
    return least < 1 ? -20 * std::log10 (least) : 0;
}
}
