#include "Blend.h"
#include <utility>

namespace openwork::multiband
{

// A band whose two edges differ, or that ends with 6 dB per octave. The wanted
// curve fixes the minimum phase response, which is then built from fixed poles

namespace
{
constexpr std::array<double, 8> spots { 0.0036, 0.0301, 0.1537, 0.5716, 1.7495, 6.5072, 33.2585, 279.55 };
}

void Blend::prepare()
{
    table.assign (grid, {});
    for (auto* set : { &value, &slant })
        for (auto& v : *set) v.assign (nodes, {});
}

void Blend::reset()
{
    for (auto& p : parts) p.s1 = p.s2 = {};
}

void Blend::place (const Edges& e)
{
    const bool other = count == 0 || e.fromBottom != edges.fromBottom || e.toTop != edges.toTop || e.low.order != edges.low.order || e.high.order != edges.high.order;
    edges = e;
    if (other)
    {
        count = 0;
        const auto add = [&] (int order, bool upper)
        {
            if (order == 1)
            {
                for (double t : spots) { auto& p = parts[(size_t) count++]; p.pole = t; p.times = t; p.pair = p.twin = false; p.upper = upper; }
                return;
            }
            const int n = order / 2;
            for (int i = 0; i < (n + 1) / 2; ++i)
                for (int twin = 0; twin < 2; ++twin)
                {
                    auto& p = parts[(size_t) count++];
                    p.pair = i < n / 2;
                    p.twin = twin == 1;
                    p.upper = upper;
                    p.times = 1;
                    p.k = p.pair ? damping (n, i) : 0;
                    p.pole = p.pair ? std::polar (1.0, std::numbers::pi - angle (n, i)) : Complex (1);
                }
        };
        if (! e.fromBottom) add (e.low.order, false);
        if (! e.toTop) add (e.high.order, true);
        ratio = 0;
        wait = 0;
        moved = true;
    }
    for (int i = 0; i < count; ++i)
    {
        auto& p = parts[(size_t) i];
        p.g = p.times * (p.upper ? e.high.at : e.low.at);
        p.a = p.pair ? 1 / (1 + p.g * (p.g + p.k)) : p.g / (1 + p.g);
    }
    wanted = e.fromBottom || e.toTop ? 1 : e.high.at / e.low.at;
    moving = moving || wanted != ratio;
}

void Blend::nodesFor (double r)
{
    ratio = r;
    known = {};
    const double low = 1 / std::sqrt (r), high = std::sqrt (r), from = std::log (low) - tail;
    used = std::min (nodes, (int) std::ceil ((std::log (r) + 2 * tail) / width));
    for (int j = 0; j < used; ++j)
    {
        const double w = std::exp (from + j * width), w2 = w * w;
        weight[(size_t) j] = (edges.fromBottom ? 1 : 1 / (1 + std::pow (low / w, edges.low.order))) * (edges.toTop ? 1 : 1 / (1 + std::pow (w / high, edges.high.order)));
        bend[(size_t) j] = w2 / (w2 + 1);
        for (int i = 0; i < count; ++i)
        {
            const auto& p = parts[(size_t) i];
            if (p.twin) continue;
            const Complex s = p.pole * (p.upper ? high : low), under = 1.0 / (s * s + w2);
            const double share = 2 / std::numbers::pi * width * w;
            value[(size_t) i][(size_t) j] = share * s * under;
            slant[(size_t) i][(size_t) j] = share * (w2 - s * s) * under * under;
        }
    }
}

Blend::Mix Blend::solve (double gain) const
{
    const double log = std::log (gain), first = edges.fromBottom ? log : 0, last = edges.toTop ? log : 0, low = 1 / std::sqrt (ratio), high = std::sqrt (ratio);
    std::array<double, nodes> u;
    for (size_t j = 0; j < (size_t) used; ++j) u[j] = std::log1p ((gain - 1) * weight[j]) - first - (last - first) * bend[j];
    Mix m {};
    m[0] = std::exp (last);
    Complex full, tilt;
    for (int i = 0; i < count; ++i)
    {
        const auto& p = parts[(size_t) i];
        const Complex s = p.pole * (p.upper ? high : low);
        if (! p.twin)
        {
            Complex sum = 0, lean = 0;
            for (size_t j = 0; j < (size_t) used; ++j)
            {
                sum += u[j] * value[(size_t) i][j];
                lean += u[j] * slant[(size_t) i][j];
            }
            full = std::exp (first + (last - first) * s / (s + 1.0) + sum);
            tilt = full * ((last - first) / ((s + 1.0) * (s + 1.0)) + lean);
        }
        Complex v = m[0], dv = 0, all = 1, dall = 0;
        for (int k = 0; k < i; ++k)
        {
            const auto& q = parts[(size_t) k];
            const double c = q.times * (q.upper ? high : low), one = m[(size_t) (2 * k + 1)], two = m[(size_t) (2 * k + 2)];
            Complex x, dx, b, db;
            if (q.pair)
            {
                const Complex under = 1.0 / (s * s + q.k * c * s + c * c), dq = 2.0 * s + q.k * c, top = one * c * s + two * c * c, back = s * s - q.k * c * s + c * c;
                x = top * under;
                dx = (one * c - x * dq) * under;
                b = back * under;
                db = (2.0 * s - q.k * c - b * dq) * under;
            }
            else
            {
                const Complex under = 1.0 / (s + c);
                x = one * c * under;
                dx = -x * under;
                b = (s - c) * under;
                db = (1.0 - b) * under;
            }
            v += all * x;
            dv += dall * x + all * dx;
            dall = dall * b + all * db;
            all *= b;
        }
        const Complex rest = p.twin ? (tilt - dv) / dall : (full - v) / all;
        const double c = p.times * (p.upper ? high : low);
        if (p.pair)
        {
            const Complex z = rest * (s * s + p.k * c * s + c * c);
            const double one = z.imag() / (c * s.imag());
            m[(size_t) (2 * i + 1)] = one;
            m[(size_t) (2 * i + 2)] = (z.real() - one * c * s.real()) / (c * c);
        }
        else m[(size_t) (2 * i + 1)] = 2 * rest.real();
    }
    return m;
}

const Blend::Mix& Blend::entry (int i)
{
    if (! std::exchange (known[(size_t) i], true)) table[(size_t) i] = solve (std::exp ((i - middle) * apart));
    return table[(size_t) i];
}

Blend::Mix Blend::look (double gain)
{
    const double at = std::clamp (std::log (gain) / apart + middle, 1.0, grid - 2.001);
    const int i = (int) at;
    const double t = at - i;
    const std::array<double, 4> share { -t * (t - 1) * (t - 2) / 6, (t + 1) * (t - 1) * (t - 2) / 2, -(t + 1) * t * (t - 2) / 2, (t + 1) * t * (t - 1) / 6 };
    Mix m {};
    for (int k = 0; k < 4; ++k)
    {
        const auto& e = entry (i - 1 + k);
        for (size_t n = 0; n <= (size_t) (2 * count); ++n) m[n] += share[(size_t) k] * e[n];
    }
    return m;
}

void Blend::aim (double left, double right, bool now)
{
    const std::array<double, 2> goal { left, right };
    if (moving && (now || --wait < 0))
    {
        nodesFor (wanted);
        moving = false;
        moved = true;
        wait = 3;
    }
    if (! moved && ! now && goal == aimed)
    {
        step = {};
        return;
    }
    Mix m {};
    for (size_t c = 0; c < 2; ++c)
    {
        const double g = std::clamp (goal[c], 1e-5, 1e5);
        if (c == 0 || goal[1] != goal[0]) m = moved && ! now ? solve (g) : look (g);
        for (size_t n = 0; n <= (size_t) (2 * count); ++n) step[c][n] = (m[n] - mix[c][n]) / Shaper::steps;
        if (now)
        {
            mix[c] = m;
            step[c] = {};
        }
    }
    aimed = goal;
    moved = false;
}
}
