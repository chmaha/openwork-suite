#include "Chain.h"
#include <cstddef>

namespace openwork::limiter
{
// Change of rate

void Resample::prepare (int f)
{
    factor = f;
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
    high.assign (2 * filter.size(), 0);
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
    const auto size = filter.size();
    const auto put = [&] (double x)
    {
        high[(size_t) atHigh] = high[(size_t) atHigh + size] = x;
        atHigh = (atHigh + 1) % (int) size;
    };
    put (from[0]);
    const double* oldest = high.data() + atHigh;
    double y = 0;
    for (size_t i = 0; i < size; ++i) y += filter[i] * oldest[i];
    for (int p = 1; p < factor; ++p) put (from[p]);
    return y / factor;
}

// Works out the gain at a higher rate and applies it once to the original sound

void Chain::prepare (double rate)
{
    plain.prepare (rate);
    glide = 1 - std::exp (-1 / (0.02 * rate));
    for (size_t i = 0; i < stages.size(); ++i)
    {
        auto& s = stages[i];
        s.factor = 2 << i;
        s.inner.prepare (rate * s.factor, s.factor);
        const int late = s.inner.latency();
        s.pick = late % s.factor;
        for (auto& r : s.sound) r.prepare (s.factor);
        for (auto& r : s.beside) r.prepare (s.factor);
        s.latency = Resample::half + late / s.factor;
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
        for (auto* all : { &s.sound, &s.beside })
            for (auto& r : *all) r.reset();
        for (auto& l : s.line) std::fill (l.begin(), l.end(), 0);
    }
    for (auto& p : peaks) p.reset();
    head = 0;
    level = target;
}

void Chain::set (const Settings& s, int doublings)
{
    settings = s;
    target = std::pow (10, s.gain / 20);
    ceiling = std::pow (10, s.ceiling / 20);
    plain.set (s);
    const int wanted = std::clamp (doublings, 0, most);
    const bool moved = wanted != std::exchange (over, wanted);
    if (over > 0)
    {
        auto inner = s;
        inner.gain = 0;
        inner.unity = inner.removed = false;
        stages[(size_t) over - 1].inner.set (inner);
    }
    if (moved) reset();
}

double Chain::cut (int c)
{
    if (over == 0) return plain.cut (c);
    return stages[(size_t) over - 1].inner.cut (c);
}

double Chain::tick (double* const* audio, const double* const* key, int count, int n)
{
    auto& s = stages[(size_t) over - 1];
    std::array<std::array<double, 1 << most>, channels> many, others;
    double* inner[channels];
    const double* keys[channels];
    level += (target - level) * glide;
    for (int c = 0; c < count; ++c)
    {
        const auto k = (size_t) c;
        const double x = audio[c][n] * level;
        s.line[k][(size_t) head] = x;
        s.sound[k].up (x, many[k].data());
        if (key != nullptr) s.beside[k].up (key[c][n] * level, others[k].data());
        else others[k].fill (0);
        const double between = settings.truePeak ? peaks[k].next (x) : 0;
        for (auto& v : others[k]) v = std::max (std::abs (v), between);
        inner[c] = many[k].data();
        keys[c] = others[k].data();
    }
    double most = 0;
    std::array<double, channels> gain { 1, 1 };
    s.inner.process (inner, keys, count, s.factor, [&] (int i, double d)
    {
        most = std::max (most, d);
        if (i == s.pick) for (int c = 0; c < count; ++c) gain[(size_t) c] = s.inner.gain (c);
    });
    head = (head + 1) % (s.latency + 1);
    for (int c = 0; c < count; ++c)
    {
        const double x = s.line[(size_t) c][(size_t) head], y = std::clamp (x * gain[(size_t) c], -ceiling, ceiling);
        audio[c][n] = (settings.removed ? x - y : y) / (settings.unity ? level : 1);
    }
    return most;
}
}
