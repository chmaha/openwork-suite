#include "Lines.h"

namespace openwork::limiter
{
void Lines::prepare (double rate, int size)
{
    cap = (int) (longest * rate);
    room = size;
    line.assign ((size_t) room, 0);
    reset();
}

void Lines::reset()
{
    std::fill (line.begin(), line.end(), 0);
    last = before = need = crest = 0;
    head = since = 0;
}

void Lines::draw (int count, double start, double end, bool decibels)
{
    if (start <= 0 && end <= 0) return;
    if (decibels)
    {
        double gain = 1 - start;
        const double step = std::pow ((1 - end) / gain, 1.0 / count);
        for (int i = 0; i <= count; ++i, gain *= step) raise (count + 1 - i, 1 - gain);
    }
    else
        for (int i = 0; i <= count; ++i) raise (count + 1 - i, start + (end - start) * i / count);
}

void Lines::next (double level, double wanted, bool decibels)
{
    ++since;
    if (last >= before && last > level)
    {
        if (since <= cap) draw (since, crest, need, decibels);
        else draw (cap, 0, need, decibels);
        crest = need;
        since = 0;
    }
    else if (since == cap) draw (cap, crest, 0, decibels);
    since = std::min (since, cap + 1);
    before = last;
    last = level;
    need = wanted;
    line[(size_t) head] = wanted;
    head = head + 1 == room ? 0 : head + 1;
}

void Bell::set (int length)
{
    const int first = std::max (1, (int) (length * 0.62));
    if (first == one.length && std::max (1, length - first) == two.length) return;
    one.length = first;
    two.length = std::max (1, length - first);
    reset();
}
}
