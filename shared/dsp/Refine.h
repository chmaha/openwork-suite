#pragma once
#include "Matched.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace openwork
{
template <int most, typename Target>
void refine (Biquad* digital, int count, double w0, double audible, const Target& target)
{
    constexpr int points = 96, unknowns = 4 * most;
    constexpr double pi = std::numbers::pi;
    struct Part { double n2, n1, n0, d1, d0, hold; bool null, tied; };
    struct Knob { int part, kind; };
    std::array<Part, most> parts;
    std::array<Knob, unknowns> knobs;
    int size = 0;
    for (int i = 0; i < count; ++i)
    {
        const auto& q = digital[i];
        const double top = 1 - q.a1 + q.a2;
        if (top < 1e-12) return;
        const auto tidy = [top] (double v) { return std::abs (v) < 1e-12 ? 0.0 : v / top; };
        auto& p = parts[(size_t) i];
        p = { tidy (q.b0 - q.b1 + q.b2), tidy (2 * (q.b0 - q.b2)), tidy (q.b0 + q.b1 + q.b2), 2 * (1 - q.a2) / top, (1 + q.a1 + q.a2) / top, 0, false, false };
        if (p.d1 <= 0 || p.d0 <= 0 || p.n2 < 0 || p.n1 < 0 || p.n0 < 0) return;
        p.null = p.n1 == 0 && p.n2 > 0 && p.n0 > 0;
        p.tied = p.n0 > 0;
        p.hold = p.tied ? p.n0 / p.d0 : 0;
        if (p.null) p.n2 /= p.n0;
        knobs[(size_t) size++] = { i, 0 };
        knobs[(size_t) size++] = { i, 1 };
        if (p.n1 > 0) knobs[(size_t) size++] = { i, 2 };
        if (p.n2 > 0 && ! p.null) knobs[(size_t) size++] = { i, 3 };
    }

    std::array<double, points> t, want, weight, error;
    for (int i = 0; i < points; ++i)
    {
        const double x = (i % 48 + 0.5) / 48, w = i < 48 ? 0.02 * pi * std::pow (audible / (0.02 * pi), x) : i < 80 ? audible * (0.3 + 0.7 * (i - 47) / 32) : std::min (audible, w0 * std::exp2 ((i - 87.5) / 24));
        const double power = target (w);
        t[(size_t) i] = std::tan (w / 2);
        want[(size_t) i] = std::log (power + 1e-30);
        weight[(size_t) i] = power / (power + 1e-4);
    }

    using Vector = std::array<double, unknowns>;
    std::array<std::array<double, points>, unknowns> slope;
    const auto evaluate = [&] (const std::array<Part, most>& v, bool slopes)
    {
        double cost = 0;
        for (int i = 0; i < points; ++i)
        {
            const double s = t[(size_t) i] * t[(size_t) i];
            double sum = -want[(size_t) i];
            int at = 0;
            for (int k = 0; k < count; ++k)
            {
                const auto& p = v[(size_t) k];
                const double n0 = p.tied ? p.hold * p.d0 : 0, n2 = p.null ? p.n2 * n0 : p.n2;
                const double nr = n0 - n2 * s, dr = p.d0 - s, ni = p.n1 * p.n1 * s, di = p.d1 * p.d1 * s, n = nr * nr + ni + 1e-30, d = dr * dr + di + 1e-30;
                sum += std::log (n / d);
                if (! slopes) continue;
                slope[(size_t) at++][(size_t) i] = -2 * di / d;
                slope[(size_t) at++][(size_t) i] = 2 * (p.null ? nr * nr : nr * n0) / n - 2 * dr * p.d0 / d;
                if (p.n1 > 0) slope[(size_t) at++][(size_t) i] = 2 * ni / n;
                if (p.n2 > 0 && ! p.null) slope[(size_t) at++][(size_t) i] = -2 * nr * n2 * s / n;
            }
            error[(size_t) i] = sum;
            cost += weight[(size_t) i] * sum * sum;
        }
        return cost;
    };

    double damping = 1e-3, cost = evaluate (parts, false);
    const double enough = points * 1e-7;
    for (int pass = 0; pass < 10 && cost > enough; ++pass)
    {
        cost = evaluate (parts, true);
        std::array<Vector, unknowns> normal {};
        Vector right {};
        for (int a = 0; a < size; ++a)
        {
            for (int i = 0; i < points; ++i) right[(size_t) a] -= weight[(size_t) i] * slope[(size_t) a][(size_t) i] * error[(size_t) i];
            for (int b = 0; b <= a; ++b)
            {
                double sum = 0;
                for (int i = 0; i < points; ++i) sum += weight[(size_t) i] * slope[(size_t) a][(size_t) i] * slope[(size_t) b][(size_t) i];
                normal[(size_t) a][(size_t) b] = sum;
            }
        }
        bool better = false, done = false;
        for (int attempt = 0; attempt < 6 && ! better; ++attempt)
        {
            auto m = normal;
            auto x = right;
            for (int a = 0; a < size; ++a) m[(size_t) a][(size_t) a] = m[(size_t) a][(size_t) a] * (1 + damping) + 1e-6 * damping + 1e-12;
            for (int a = 0; a < size; ++a)
            {
                for (int b = 0; b <= a; ++b)
                {
                    double v = m[(size_t) a][(size_t) b];
                    for (int c = 0; c < b; ++c) v -= m[(size_t) a][(size_t) c] * m[(size_t) b][(size_t) c];
                    m[(size_t) a][(size_t) b] = a == b ? std::sqrt (std::max (v, 1e-15)) : v / m[(size_t) b][(size_t) b];
                }
                for (int c = 0; c < a; ++c) x[(size_t) a] -= m[(size_t) a][(size_t) c] * x[(size_t) c];
                x[(size_t) a] /= m[(size_t) a][(size_t) a];
            }
            for (int a = size; --a >= 0;)
            {
                for (int c = a + 1; c < size; ++c) x[(size_t) a] -= m[(size_t) c][(size_t) a] * x[(size_t) c];
                x[(size_t) a] /= m[(size_t) a][(size_t) a];
            }
            auto next = parts;
            for (int a = 0; a < size; ++a)
            {
                auto& p = next[(size_t) knobs[(size_t) a].part];
                double* v[] { &p.d1, &p.d0, &p.n1, &p.n2 };
                double& value = *v[knobs[(size_t) a].kind];
                value = std::clamp (value * std::exp (std::clamp (x[(size_t) a], -0.7, 0.7)), 1e-7, 1e7);
            }
            const double trial = evaluate (next, false);
            if (trial < cost)
            {
                done = cost - trial < 1e-3 * cost;
                parts = next;
                cost = trial;
                damping = std::max (1e-7, damping * 0.2);
                better = true;
            }
            else damping *= 6;
        }
        if (! better || done) break;
    }

    for (int i = 0; i < count; ++i)
    {
        const auto& p = parts[(size_t) i];
        const double n0 = p.tied ? p.hold * p.d0 : 0, n2 = p.null ? p.n2 * n0 : p.n2, z = 1 + p.d1 + p.d0;
        digital[i] = { (n2 + p.n1 + n0) / z, 2 * (n0 - n2) / z, (n2 - p.n1 + n0) / z, 2 * (p.d0 - 1) / z, (1 - p.d1 + p.d0) / z };
    }
}
}
