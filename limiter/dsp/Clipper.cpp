#include "Clipper.h"
#include <cstddef>

namespace openwork::limiter
{
// Low pass for the bass: four moving averages. A new edge starts on a second lane and fades in once it has settled

int Bass::lengthFor (double hertz) const
{
    const double width = 0.18739 * rate / hertz;
    return std::max (1, (int) std::round (std::sqrt (3 * width * width + 1)));
}

void Bass::prepare (double r)
{
    rate = r;
    most = wanted = lengthFor (80);
    fades = std::max (1, (int) (0.01 * rate));
    for (auto& l : lanes)
    {
        for (auto& a : l.line) a.assign ((size_t) most + 1, 0);
        l.wait.assign ((size_t) latency() + 1, 0);
    }
    reset();
}

void Bass::reset()
{
    now = settle = fade = 0;
    lanes[0].start (std::min (wanted, most));
}

void Bass::Lane::start (int l)
{
    for (auto& a : line) std::fill (a.begin(), a.end(), 0);
    std::fill (wait.begin(), wait.end(), 0);
    sum.fill (0);
    length = l;
    head = 0;
}

double Bass::Lane::next (double x)
{
    const int size = (int) line[0].size(), room = (int) wait.size();
    const auto here = (size_t) (head % size), old = (size_t) (((head - length) % size + size) % size);
    double y = x;
    for (size_t i = 0; i < passes; ++i)
    {
        const auto v = (long long) std::llround (std::clamp (y, -64.0, 64.0) * fine);
        sum[i] += v - line[i][old];
        line[i][here] = v;
        y = (double) sum[i] / fine / length;
    }
    wait[(size_t) (head % room)] = y;
    y = wait[(size_t) (((head - 2 * (size - 1 - length)) % room + room) % room)];
    if (++head >= size * room) head -= size * room;
    return y;
}

double Bass::next (double x)
{
    const double y = lanes[(size_t) now].next (x);
    if (settle == 0 && fade == 0)
    {
        const int to = std::min (wanted, most);
        if (lanes[(size_t) now].length == to) return y;
        lanes[(size_t) (1 - now)].start (to);
        settle = 6 * most;
    }
    const double z = lanes[(size_t) (1 - now)].next (x);
    if (settle > 0)
    {
        if (--settle == 0) fade = fades;
        return y;
    }
    const double part = (double) fade / fades;
    if (--fade == 0) now = 1 - now;
    return z + (y - z) * part;
}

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
}

void Clipper::set (const Settings& s)
{
    target = std::pow (10, (s.ceiling + s.clipAt - s.gain) / 20);
    soft = std::clamp (s.clipSoft, 0.0, 0.7);
    for (auto& b : bass) b.set (std::clamp (s.clipEdge, 80.0, 500.0));
    if (std::exchange (where, std::clamp (s.clipWhere, 0, 2)) != s.clipWhere) reset();
}

void Clipper::tick (double* const* audio, int count, int n, std::array<double, channels>& gone)
{
    const int size = (int) line[0].size();
    const auto at = [&] (int late) { return (size_t) (((head - late) % size + size) % size); };
    top += (target - top) * glide;
    for (int c = 0; c < count; ++c)
    {
        const auto k = (size_t) c;
        const double x = audio[c][n];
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
        gone[k] = rest[k] > 0 ? back[k].down (lost.data()) : 0;
        audio[c][n] = line[k][at (latency())] - gone[k];
    }
    head = (head + 1) % size;
}

// Clipper first, limiter last

void Master::prepare (double rate)
{
    clipper.prepare (rate);
    chain.prepare (rate);
    glide = 1 - std::exp (-1 / (0.02 * rate));
    const auto room = (size_t) std::max (chain.longest(), clipper.latency()) + (size_t) (0.05 * rate) + 256;
    for (auto* all : { &lost, &beside })
        for (auto& l : *all) l.assign (room, 0);
    reset();
}

void Master::reset()
{
    clipper.reset();
    chain.reset();
    for (auto* all : { &lost, &beside })
        for (auto& l : *all) std::fill (l.begin(), l.end(), 0);
    head = 0;
    level = target;
}

void Master::set (const Settings& s, int doublings)
{
    target = std::pow (10, s.gain / 20);
    removed = s.removed;
    unity = s.unity;
    chain.set (s, doublings);
    const int before = clipper.latency();
    clipper.set (s);
    if (std::exchange (on, s.clip) != s.clip || (on && clipper.latency() != before)) reset();
}

double Master::tick (double* const* audio, const double* const* key, int count, int n)
{
    const int size = (int) lost[0].size();
    const auto at = [&] (int late) { return (size_t) ((head - late + size) % size); };
    std::array<double, channels> gone {}, near {};
    double* sound[channels];
    const double* side[channels];
    level += (target - level) * glide;
    clipper.tick (audio, count, n, gone);
    for (int c = 0; c < count; ++c)
    {
        const auto k = (size_t) c;
        lost[k][(size_t) head] = gone[k];
        beside[k][(size_t) head] = key != nullptr ? key[c][n] : 0;
        near[k] = beside[k][at (clipper.latency())];
        sound[c] = audio[c] + n;
        side[c] = &near[k];
    }
    double most = 0;
    chain.process (sound, key != nullptr ? side : nullptr, count, 1, [&] (int, double d) { most = d; });
    if (removed)
        for (int c = 0; c < count; ++c) audio[c][n] += lost[(size_t) c][at (chain.latency())] * (unity ? 1 : level);
    head = (head + 1) % size;
    return most;
}
}
