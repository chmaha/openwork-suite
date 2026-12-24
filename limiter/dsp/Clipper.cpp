#include "Clipper.h"
#include <cstddef>

namespace openwork::limiter
{
// Clipper: finds the tops at a higher rate and takes only them away

double Clipper::shape (double x, double top, double soft)
{
    const double size = std::abs (x), from = top * (1 - soft);
    if (size <= from) return x;
    return std::copysign (soft <= 0 ? top : from + (top - from) * std::tanh ((size - from) / (top - from)), x);
}

void Clipper::prepare (double rate)
{
    glide = 1 - std::exp (-1 / (0.02 * rate));
    for (size_t c = 0; c < channels; ++c)
    {
        bass[c].prepare (rate);
        for (auto& p : parts[c]) p.prepare (factor);
        back[c].prepare (factor);
        line[c].assign ((size_t) (2 * Resample::half + bass[c].latency()) + 1, 0);
    }
    reset();
}

void Clipper::reset()
{
    for (size_t c = 0; c < channels; ++c)
    {
        bass[c].reset();
        for (auto& p : parts[c]) p.reset();
        back[c].reset();
        std::fill (line[c].begin(), line[c].end(), 0);
    }
    rest.fill (0);
    head = 0;
    deepest = 0;
    top = target;
    drive = push;
}

void Clipper::set (const Settings& s, bool after)
{
    target = std::pow (10, (s.ceiling + s.clipAt - (after ? 0 : s.gain)) / 20);
    push = std::pow (10, s.clipDrive / 20);
    share = std::clamp (s.clipMix, 0.0, 1.0);
    apart = s.clipApart;
    soft = std::clamp (s.clipSoft, 0.0, 0.7);
    for (auto& b : bass) b.set (std::clamp (s.clipEdge, 80.0, 500.0));
    if (std::exchange (where, std::clamp (s.clipWhere, 0, 2)) != s.clipWhere) reset();
}

void Clipper::tick (double* const* audio, int count, int n, std::array<double, channels>& gone)
{
    const int size = (int) line[0].size();
    const auto at = [&] (int late) { return (size_t) (((head - late) % size + size) % size); };
    top += (target - top) * glide;
    drive += (push - drive) * glide;
    const bool turned = apart && count == 2;
    if (turned)
    {
        const double l = audio[0][n], r = audio[1][n];
        audio[0][n] = (l + r) / 2;
        audio[1][n] = (l - r) / 2;
    }
    for (int c = 0; c < count; ++c)
    {
        const auto k = (size_t) c;
        const double x = audio[c][n] * drive;
        line[k][(size_t) head] = x;
        std::array<std::array<double, factor>, 2> fast;
        int used = 1;
        if (where == 0) parts[k][0].up (x, fast[0].data());
        else
        {
            const double low = bass[k].next (x);
            parts[k][0].up (low, fast[0].data());
            if (where == 1) { parts[k][1].up (line[k][at (bass[k].latency())] - low, fast[1].data()); used = 2; }
        }
        std::array<double, factor> lost {};
        bool any = false;
        for (size_t i = 0; i < factor; ++i)
            for (size_t p = 0; p < (size_t) used; ++p)
            {
                const double v = fast[p][i], y = shape (v, top, soft);
                if (v == y) continue;
                any = true;
                lost[i] += v - y;
                deepest = std::max (deepest, 20 * std::log10 (v / y));
            }
        rest[k] = any ? 2 * Resample::half + 2 : std::max (0, rest[k] - 1);
        gone[k] = share * (rest[k] > 0 ? back[k].down (lost.data()) : 0);
        audio[c][n] = line[k][at (latency())] - gone[k];
    }
    if (turned)
    {
        const double m = audio[0][n], s = audio[1][n], away = gone[0], beside = gone[1];
        audio[0][n] = m + s;
        audio[1][n] = m - s;
        gone = { away + beside, away - beside };
    }
    head = (head + 1) % size;
}
}
