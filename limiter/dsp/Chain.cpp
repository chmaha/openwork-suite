#include "Chain.h"
#include <cstddef>

namespace openwork::limiter
{
// Change of rate

void Resample::prepare (int f, int p)
{
    factor = f;
    pad = p;
    const double pi = std::numbers::pi, beta = 10.06;
    const auto bessel = [] (double x) { double sum = 1, term = 1; for (int k = 1; k < 40; ++k) { term *= x * x / (4.0 * k * k); sum += term; } return sum; };
    filter.assign ((size_t) (2 * half * factor + 1), 0);
    double sum = 0;
    for (size_t i = 0; i < filter.size(); ++i)
    {
        const double t = (double) i / factor - half, w = t / half;
        filter[i] = (std::abs (t) < 1e-12 ? 1 : std::sin (pi * t) / (pi * t)) * bessel (beta * std::sqrt (std::max (0.0, 1 - w * w))) / bessel (beta);
        sum += filter[i];
    }
    for (auto& v : filter) v *= factor / sum;
    low.assign (2 * (2 * half + 1), 0);
    high.assign (2 * (filter.size() + (size_t) pad), 0);
    reset();
}

void Resample::reset()
{
    std::fill (low.begin(), low.end(), 0);
    std::fill (high.begin(), high.end(), 0);
    atLow = atHigh = 0;
}

void Resample::up (double x, double* to)
{
    constexpr int size = 2 * half + 1;
    low[(size_t) atLow] = low[(size_t) (atLow + size)] = x;
    atLow = (atLow + 1) % size;
    const double* newest = low.data() + atLow + size - 1;
    for (int p = 0; p < factor; ++p)
    {
        double y = 0;
        for (int i = 0; i * factor + p < (int) filter.size(); ++i) y += filter[(size_t) (i * factor + p)] * newest[-i];
        to[p] = y;
    }
}

double Resample::down (const double* from)
{
    const int size = (int) high.size() / 2;
    double y = 0;
    for (int p = 0; p < factor; ++p)
    {
        high[(size_t) atHigh] = high[(size_t) (atHigh + size)] = from[p];
        atHigh = (atHigh + 1) % size;
        if (p > 0) continue;
        const double* oldest = high.data() + atHigh;
        for (size_t i = 0; i < filter.size(); ++i) y += filter[i] * oldest[i];
    }
    return y / factor;
}

// Limiter at a higher rate, then a last check at the original rate

void Chain::prepare (double rate)
{
    plain.prepare (rate);
    glide = 1 - std::exp (-1 / (0.02 * rate));
    for (size_t i = 0; i < stages.size(); ++i)
    {
        auto& s = stages[i];
        s.factor = 2 << i;
        s.inner.prepare (rate * s.factor);
        s.guard.prepare (rate);
        const int late = s.inner.latency(), pad = (s.factor - late % s.factor) % s.factor;
        for (auto& r : s.sound) r.prepare (s.factor, pad);
        for (auto& r : s.beside) r.prepare (s.factor, 0);
        s.latency = 2 * Resample::half + (late + pad) / s.factor + s.guard.latency();
        for (auto& l : s.line) l.assign ((size_t) s.latency + 1, 0);
    }
    set (settings, over);
    reset();
}

void Chain::reset()
{
    plain.reset();
    for (auto& s : stages)
    {
        s.inner.reset();
        s.guard.reset();
        for (auto* all : { &s.sound, &s.beside })
            for (auto& r : *all) r.reset();
        for (auto& l : s.line) std::fill (l.begin(), l.end(), 0);
    }
    head = 0;
    level = target;
}

void Chain::set (const Settings& s, int doublings)
{
    settings = s;
    target = std::pow (10, s.gain / 20);
    plain.set (s);
    const int wanted = std::clamp (doublings, 0, most);
    const bool moved = wanted != std::exchange (over, wanted);
    if (over > 0)
    {
        auto inner = s;
        inner.gain = 0;
        inner.truePeak = inner.unity = inner.removed = false;
        auto guard = inner;
        guard.truePeak = s.truePeak;
        guard.steady = false;
        guard.look = 0.25;
        guard.style = { 0.3, 0, 0 };
        stages[(size_t) over - 1].inner.set (inner);
        stages[(size_t) over - 1].guard.set (guard);
    }
    if (moved) reset();
}

double Chain::cut (int c)
{
    if (over == 0) return plain.cut (c);
    auto& s = stages[(size_t) over - 1];
    return s.inner.cut (c) + s.guard.cut (c);
}

double Chain::tick (double* const* audio, const double* const* key, int count, int n)
{
    auto& s = stages[(size_t) over - 1];
    std::array<std::array<double, 1 << most>, channels> many, others;
    std::array<double, channels> one {};
    double* inner[channels];
    double* outer[channels];
    const double* keys[channels];
    level += (target - level) * glide;
    for (int c = 0; c < count; ++c)
    {
        const auto k = (size_t) c;
        const double x = audio[c][n] * level;
        s.line[k][(size_t) head] = x;
        s.sound[k].up (x, many[k].data());
        if (key != nullptr) s.beside[k].up (key[c][n] * level, others[k].data());
        inner[c] = many[k].data();
        keys[c] = others[k].data();
        outer[c] = &one[k];
    }
    double first = 0, last = 0;
    s.inner.process (inner, key != nullptr ? keys : nullptr, count, s.factor, [&] (int, double d) { first = std::max (first, d); });
    for (int c = 0; c < count; ++c) one[(size_t) c] = s.sound[(size_t) c].down (many[(size_t) c].data());
    s.guard.process (outer, nullptr, count, 1, [&] (int, double d) { last = d; });
    head = (head + 1) % (s.latency + 1);
    for (int c = 0; c < count; ++c)
    {
        const double y = one[(size_t) c];
        audio[c][n] = (settings.removed ? s.line[(size_t) c][(size_t) head] - y : y) / (settings.unity ? level : 1);
    }
    return first + last;
}
}
