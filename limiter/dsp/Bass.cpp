#include "Bass.h"
#include <algorithm>
#include <cmath>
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
}
