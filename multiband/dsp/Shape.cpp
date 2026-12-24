#include "Shape.h"

namespace openwork::multiband
{

// A band as one minimum phase filter

void Shaper::reset()
{
    for (auto& pass : cells)
        for (auto& c : pass) c.s1 = c.s2 = {};
}

void Shaper::place (const Edges& e)
{
    edges = e;
    half = e.half();
    moved = true;
    count = e.whole() ? 0 : e.fromBottom || e.toTop ? (half + 1) / 2 : half;
    ratio = e.fromBottom || e.toTop ? 1 : std::pow (e.low.at / e.high.at, 2 * half);
    const int pairs = half / 2;
    for (auto& pass : cells)
    {
        if (e.fromBottom || e.toTop)
        {
            const double corner = e.fromBottom ? e.high.at : e.low.at;
            for (int i = 0; i < pairs; ++i) pass[(size_t) i].tune (corner, damping (half, i));
            if (half % 2) pass[(size_t) pairs].tune (corner, 2);
            continue;
        }
        for (int i = 0; i < pairs; ++i)
        {
            pass[(size_t) (2 * i)].tune (e.low.at, damping (half, i));
            pass[(size_t) (2 * i + 1)].tune (e.high.at, damping (half, i));
        }
        const double middle = std::sqrt (e.low.at * e.high.at);
        if (half % 2) pass[(size_t) (2 * pairs)].tune (middle, (e.low.at + e.high.at) / middle);
    }
}

Shaper::Mix Shaper::solve (double gain) const
{
    Mix all {};
    const int n = half, pairs = n / 2;
    const auto pole = [&] (size_t cell, double top, double middle, double bottom)
    {
        const double k = cells[0][cell].k;
        all[cell] = { top, middle - k * top, bottom - top };
    };
    if (edges.fromBottom)
    {
        const double r = std::pow (gain, 0.5 / n);
        for (int i = 0; i < pairs; ++i) pole ((size_t) i, 1, r * damping (n, i), r * r);
        if (n % 2) pole ((size_t) pairs, 1, 1 + r, r);
        return all;
    }
    if (edges.toTop)
    {
        const double r = std::pow (gain, 0.5 / n);
        for (int i = 0; i < pairs; ++i) pole ((size_t) i, r * r, r * damping (n, i), 1);
        if (n % 2) pole ((size_t) pairs, r, 1 + r, 1);
        return all;
    }
    const double b = gain + ratio, inside = b * b - 4 * ratio;
    double first = 1, second = 1, turn = 0;
    if (inside >= 0)
    {
        const double far = (b + std::sqrt (inside)) / 2;
        first = std::pow (far, 0.5 / n);
        second = 1 / first;
    }
    else
    {
        turn = std::acos (std::clamp (b / (2 * std::sqrt (ratio)), -1.0, 1.0)) / (2 * n);
        first = std::pow (ratio, 0.25 / n);
        second = 1 / first;
    }
    for (int i = 0; i < pairs; ++i)
    {
        const double at = angle (n, i);
        pole ((size_t) (2 * i), first * first, -2 * first * std::cos (at + turn), 1);
        pole ((size_t) (2 * i + 1), second * second, -2 * second * std::cos (at - turn), 1);
    }
    if (n % 2)
    {
        const double step = std::sqrt (edges.low.at / edges.high.at);
        pole ((size_t) (2 * pairs), 1, inside >= 0 ? step / first + first / step : 2 * std::cos (turn), 1);
    }
    return all;
}

void Shaper::aim (double left, double right, bool now)
{
    const std::array<double, 2> wanted { left, right };
    if (! moved && ! now && wanted == aimed)
    {
        for (auto& c : change) c = {};
        flatStep = {};
        const auto settle = [&] (size_t c) { if (edges.whole()) flat[c] = aimed[c]; };
        settle (0);
        settle (1);
        return;
    }
    const double share = now ? 0 : 1.0 / steps;
    Mix mix;
    for (size_t c = 0; c < 2; ++c)
    {
        const double g = std::clamp (wanted[c], 1e-5, 1e5);
        if (edges.whole())
        {
            flatStep[c] = (g - flat[c]) * share;
            if (now) flat[c] = g;
            continue;
        }
        flatStep[c] = 0;
        flat[c] = 1;
        if (c == 0 || wanted[1] != wanted[0]) mix = solve (g);
        for (size_t i = 0; i < (size_t) count; ++i)
        {
            auto& s = cells[0][i];
            change[i][0][c] = (mix[i][0] - s.m0[c]) * share;
            change[i][1][c] = (mix[i][1] - s.m1[c]) * share;
            change[i][2][c] = (mix[i][2] - s.m2[c]) * share;
            if (now)
                for (auto& pass : cells)
                {
                    pass[i].m0[c] = mix[i][0];
                    pass[i].m1[c] = mix[i][1];
                    pass[i].m2[c] = mix[i][2];
                }
        }
    }
    aimed = wanted;
    moved = false;
}

// Crossovers that add up to an allpass

static int fill (Cell* cells, int n, double corner, double top, double bottom)
{
    int at = 0;
    for (int i = 0; i < n / 2; ++i)
        for (int twice = 0; twice < 2; ++twice, ++at)
        {
            cells[at].tune (corner, damping (n, i));
            cells[at].shape (top, 0, bottom);
        }
    if (n % 2)
    {
        cells[at].tune (corner, 2);
        cells[at++].shape (-top, 0, bottom);
    }
    return at;
}

static int gentle (Cell* cells, double corner, double top, double bottom)
{
    cells[0].tune (corner, 2);
    cells[0].shape (top, 1, bottom);
    return 1;
}

int lowPass (Cell* cells, int order, double corner) { return order == 1 ? gentle (cells, corner, 0, 1) : fill (cells, order / 2, corner, 0, 1); }
int highPass (Cell* cells, int order, double corner) { return order == 1 ? gentle (cells, corner, 1, 0) : fill (cells, order / 2, corner, 1, 0); }

int allPass (Cell* cells, int order, double corner)
{
    const int n = order / 2;
    for (int i = 0; i < n / 2; ++i)
    {
        cells[i].tune (corner, damping (n, i));
        cells[i].shape (1, -damping (n, i), 1);
    }
    if (n % 2)
    {
        cells[n / 2].tune (corner, 2);
        cells[n / 2].shape (-1, 0, 1);
    }
    return (n + 1) / 2;
}
}
