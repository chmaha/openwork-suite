#include "Natural.h"
#include <cmath>
#include <complex>
#include <numbers>

namespace openwork::eq
{
void Natural::prepare (double sampleRate)
{
    rate = sampleRate;
    for (auto& t : turn) t.assign ((size_t) size / 2 + 1, 0);
    work.assign ((size_t) size, {});
    for (int i = 0; i < taps; ++i)
    {
        const double x = std::abs (i - latency) / (latency + 1.0);
        window[(size_t) i] = x < 0.5 ? 1 : 0.5 + 0.5 * std::cos (2 * std::numbers::pi * (x - 0.5));
    }
    reset();
}

void Natural::reset()
{
    now = old = {};
    for (auto& c : past) c.fill (0);
    filled = head = 0;
    stale = true;
    moving = false;
}

void Natural::refresh()
{
    bool changed = stale;
    const bool start = stale;
    for (size_t i = 0; i < bands.size(); ++i)
    {
        const auto& b = bands[i];
        if (! stale && b == used[i] && std::abs (lift[i] - usedLift[i]) < 0.05) continue;
        if (! b.on && ! used[i].on && ! stale) { used[i] = b; continue; }
        used[i] = b;
        usedLift[i] = lift[i];
        changed = true;
        if (! b.on) continue;
        const auto d = design (b.shape, b.order, b.frequency, b.gain + lift[i], b.q, rate);
        const double edge = std::min (20500.0, rate * 0.42) / rate * size;
        for (int k = 0; k <= size / 2; ++k)
        {
            const double w = 2 * std::numbers::pi * k / size, part = std::clamp ((size / 2.0 - k) / (size / 2.0 - edge), 0.0, 1.0);
            double angle = 0;
            if (b.order < brickwall)
                for (int s = 0; s < d.count; ++s)
                {
                    const auto& a = d.analogue[(size_t) s];
                    const Complex target = a.response (std::max (w, 1e-6) / d.w0), have = d.digital[(size_t) s].response (std::max (w, 1e-6));
                    angle += std::arg ((d.inverted ? 1.0 / target : target) * std::conj (have));
                }
            turn[i][(size_t) k] = angle * part;
        }
    }
    stale = false;
    moving = false;
    if (! changed) return;
    old = now;
    now.plain = true;
    now.crossed = false;
    for (const auto& b : used)
    {
        if (! b.on) continue;
        now.plain = false;
        now.crossed = now.crossed || b.place == Place::mid || b.place == Place::side;
    }
    for (size_t half = 0; half < (now.crossed ? 2u : 1u); ++half)
    {
        for (int k = 0; k <= size / 2; ++k)
        {
            double left = 0, right = 0, mid = 0, side = 0;
            for (size_t i = 0; i < used.size(); ++i)
            {
                if (! used[i].on) continue;
                const double angle = turn[i][(size_t) k];
                const auto place = used[i].place;
                if (place == Place::stereo || place == Place::left) left += angle;
                if (place == Place::stereo || place == Place::right) right += angle;
                if (place == Place::mid) mid += angle;
                if (place == Place::side) side += angle;
            }
            const auto m = std::polar (0.5, mid), s = std::polar (0.5, side), l = std::polar (1.0, left), r = std::polar (1.0, right);
            const Complex a = l * (half == 0 ? m + s : m - s), b = r * (half == 0 ? m + s : m - s);
            const auto at = (size_t) k, mirror = (size_t) ((size - k) % size);
            work[at] = { a.real() - b.imag(), a.imag() + b.real() };
            if (mirror != at) work[mirror] = { a.real() + b.imag(), b.real() - a.imag() };
        }
        fft.inverse (work.data());
        for (int i = 0; i < taps; ++i)
        {
            const auto x = work[(size_t) ((i - latency + size) % size)] * window[(size_t) i];
            now.tap[2 * half][(size_t) i] = x.real();
            now.tap[2 * half + 1][(size_t) i] = x.imag();
        }
    }
    if (start) old = now;
    moving = ! start;
}

void Natural::convolve (double* left, double* right, int count)
{
    const auto sum = [] (const std::array<double, taps>& h, const double* x)
    {
        double s[4] {};
        int t = 0;
        for (; t + 4 <= taps; t += 4)
            for (int u = 0; u < 4; ++u) s[u] += h[(size_t) (t + u)] * x[t + u];
        for (; t < taps; ++t) s[0] += h[(size_t) t] * x[t];
        return s[0] + s[1] + s[2] + s[3];
    };
    const auto run = [&] (const Kernel& k, double& l, double& r)
    {
        const auto *a = past[0].data() + head, *b = past[1].data() + head;
        if (k.plain) { l = a[latency]; r = b[latency]; return; }
        l = sum (k.tap[0], a);
        r = sum (k.tap[1], b);
        if (! k.crossed) return;
        l += sum (k.tap[2], b);
        r += sum (k.tap[3], a);
    };
    for (int i = 0; i < count; ++i)
    {
        head = head == 0 ? taps - 1 : head - 1;
        past[0][(size_t) head] = past[0][(size_t) (head + taps)] = left[i];
        past[1][(size_t) head] = past[1][(size_t) (head + taps)] = right[i];
        run (now, left[i], right[i]);
        if (! moving) continue;
        double l = 0, r = 0;
        run (old, l, r);
        const double f = (filled + i + 1.0) / hop;
        left[i] = l + (left[i] - l) * f;
        right[i] = r + (right[i] - r) * f;
    }
}
}
