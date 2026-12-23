#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>

namespace openwork
{
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;

    std::complex<double> response (double w) const
    {
        const auto z = std::polar (1.0, -w);
        return (b0 + z * (b1 + z * b2)) / (1.0 + z * (a1 + z * a2));
    }

    Biquad inverse() const { return { 1 / b0, a1 / b0, a2 / b0, b1 / b0, b2 / b0 }; }
};

struct Analogue
{
    double n2 = 0, n1 = 0, n0 = 1, d2 = 1, d1 = 1, d0 = 1;

    std::complex<double> response (double s) const { return std::complex<double> (n0 - n2 * s * s, n1 * s) / std::complex<double> (d0 - d2 * s * s, d1 * s); }

    double power (double s) const
    {
        const double nr = n0 - n2 * s * s, ni = n1 * s, dr = d0 - d2 * s * s, di = d1 * s;
        return (nr * nr + ni * ni) / (dr * dr + di * di);
    }
};

inline Biquad match (Analogue h, double w0, double audible = std::numbers::pi)
{
    if (h.d2 != 0 && h.d0 < h.d2)
    {
        const double own = std::sqrt (h.d0 / h.d2);
        h = { h.n2 / h.d2, h.n1 / own / h.d2, h.n0 / (own * own) / h.d2, 1, h.d1 / own / h.d2, 1 };
        w0 *= own;
    }
    constexpr double pi = std::numbers::pi;
    constexpr int points = 44, unknowns = 4;
    const bool second = h.d2 != 0;
    const double t0 = std::tan (std::min (w0, 0.9 * pi) / 2), dc = std::sqrt (h.power (0)), top = std::sqrt (h.power (pi / w0));
    const double tiny = 1e-9;

    const double centre = second ? std::sqrt (h.d0 / h.d2) : h.d0 / h.d1;
    const double peak = w0 * centre, spread = second ? std::min (0.8, h.d1 / h.d2 / centre / 2) : 0.8;
    const double dip = second && h.n0 > 0 && h.n2 > 0 ? w0 * std::sqrt (h.n0 / h.n2) : peak;
    const bool zero = second && h.n1 == 0 && h.n0 > 0 && h.n2 > 0, null = zero && dip < pi, beyond = zero && ! null;
    const double dipSpread = null || dip == peak ? spread : std::min (0.8, h.n1 / h.n2 / (dip / w0) / 2);
    const double pinned = null ? t0 / std::tan (std::min (dip, 0.999 * pi) / 2) : 0;
    constexpr double offsets[] { -1, -0.5, -0.2, 0, 0, 0.2, 0.5, 1 };

    std::array<double, points> t {}, target {}, weight {};
    for (int i = 0; i < points; ++i)
    {
        const double low = std::min (w0 / 16, 0.05 * pi);
        double w = low * std::pow (0.99 * pi / low, i / 21.0);
        if (i >= 36 && dip >= pi) w = audible * (0.3 + 0.1 * (i - 36));
        else if (i >= 36) w = std::min (0.99 * pi, dip * (1 + dipSpread * offsets[i - 36]));
        else if (i >= 28) w = std::min (0.99 * pi, peak * (1 + spread * offsets[i - 28]));
        else if (i >= 22) w = pi * (0.45 + 0.09 * (i - 22));
        const double p = h.power (w / w0);
        t[(size_t) i] = std::tan (w / 2) / t0;
        target[(size_t) i] = std::log (p + 1e-30);
        weight[(size_t) i] = p / (p + 1e-4) * (w > audible ? 0.02 : 1);
    }

    std::array<double, unknowns> x {};
    std::array<bool, unknowns> open { true, second, beyond || h.n1 != 0 || (h.n0 != 0 && h.n2 == 0), second && ! null && ! (h.n2 == 0 && top <= 0) };
    if (! second && h.n0 == 0) open[2] = true;
    x[0] = std::log (h.d1);
    x[1] = std::log (h.d0);
    x[2] = std::log (h.n1 > 0 ? h.n1 : std::max (tiny, top * h.d1));
    x[3] = std::log (h.n2 > 0 ? h.n2 : std::max (tiny, top));

    struct Terms { double d2, d1, d0, n2, n1, n0; };
    const auto terms = [&] (const std::array<double, unknowns>& v)
    {
        Terms c { second ? 1.0 : 0.0, std::exp (v[0]), second ? std::exp (v[1]) : h.d0, open[3] ? std::exp (v[3]) : 0.0, open[2] ? std::exp (v[2]) : 0.0, 0.0 };
        c.n0 = h.n0 != 0 ? dc * c.d0 : 0.0;
        if (null) c.n2 = c.n0 * pinned * pinned;
        return c;
    };
    const auto evaluate = [&] (const std::array<double, unknowns>& v, double* jt, double* rhs)
    {
        const auto c = terms (v);
        double cost = 0;
        for (int i = 0; i < points; ++i)
        {
            const double s = t[(size_t) i], s2 = s * s;
            const double nr = c.n0 - c.n2 * s2, dr = c.d0 - c.d2 * s2, ni = c.n1 * c.n1 * s2, di = c.d1 * c.d1 * s2;
            const double n = nr * nr + ni + 1e-30, d = dr * dr + di + 1e-30;
            const double e = std::log (n / d) - target[(size_t) i], g = weight[(size_t) i];
            cost += g * e * e;
            if (! jt) continue;
            const std::array<double, unknowns> j { -2 * di / d, second ? 2 * (null ? nr * nr : nr * c.n0) / n - 2 * dr * c.d0 / d : 0, 2 * ni / n, -2 * nr * c.n2 * s2 / n };
            for (int a = 0; a < unknowns; ++a)
            {
                if (! open[(size_t) a]) continue;
                rhs[a] -= g * j[(size_t) a] * e;
                for (int b = 0; b < unknowns; ++b)
                    if (open[(size_t) b]) jt[a * unknowns + b] += g * j[(size_t) a] * j[(size_t) b];
            }
        }
        return cost;
    };

    double damping = 1e-3, cost = evaluate (x, nullptr, nullptr);
    for (int pass = 0; pass < 40; ++pass)
    {
        double m[unknowns * unknowns] {}, r[unknowns] {};
        evaluate (x, m, r);
        for (int a = 0; a < unknowns; ++a) m[a * unknowns + a] = open[(size_t) a] ? m[a * unknowns + a] * (1 + damping) + 1e-12 : 1;
        for (int a = 0; a < unknowns; ++a)
            for (int b = a + 1; b < unknowns; ++b)
            {
                const double f = m[b * unknowns + a] / m[a * unknowns + a];
                for (int c = a; c < unknowns; ++c) m[b * unknowns + c] -= f * m[a * unknowns + c];
                r[b] -= f * r[a];
            }
        for (int a = unknowns; --a >= 0;)
        {
            for (int b = a + 1; b < unknowns; ++b) r[a] -= m[a * unknowns + b] * r[b];
            r[a] /= m[a * unknowns + a];
        }
        auto next = x;
        for (int a = 0; a < unknowns; ++a) next[(size_t) a] = std::clamp (x[(size_t) a] + std::clamp (r[a], -1.0, 1.0), -25.0, 25.0);
        const double trial = evaluate (next, nullptr, nullptr);
        if (trial < cost)
        {
            const bool done = cost - trial < 1e-9 * (cost + 1e-12);
            x = next;
            cost = trial;
            damping = std::max (1e-9, damping * 0.2);
            if (done || cost < 1e-14) break;
        }
        else if ((damping *= 8) > 1e8) break;
    }

    const auto c = terms (x);
    const double d2 = c.d2 / (t0 * t0), n2 = c.n2 / (t0 * t0), d1 = c.d1 / t0, n1 = c.n1 / t0;
    if (! second) return { (c.n0 + n1) / (c.d0 + d1), (c.n0 - n1) / (c.d0 + d1), 0, (c.d0 - d1) / (c.d0 + d1), 0 };
    const double z = d2 + d1 + c.d0;
    return { (n2 + n1 + c.n0) / z, 2 * (c.n0 - n2) / z, (n2 - n1 + c.n0) / z, 2 * (c.d0 - d2) / z, (d2 - d1 + c.d0) / z };
}

struct SvfCoefficients
{
    double g = 1, k = 2, m0 = 1, m1 = 0, m2 = 0;

    static SvfCoefficients from (const Biquad& q)
    {
        SvfCoefficients c;
        const double alt = 1 - q.a1 + q.a2, d = 4 / alt;
        c.g = std::sqrt (std::max (1e-18, (1 + q.a1 + q.a2) / alt));
        c.k = (1 - q.a2) * d / (2 * c.g);
        const double hp = (q.b0 - q.b1 + q.b2) * d / 4, bp = (q.b0 - q.b2) * d / (2 * c.g), lp = (q.b0 + q.b1 + q.b2) * d / (4 * c.g * c.g);
        c.m0 = hp;
        c.m1 = bp - c.k * hp;
        c.m2 = lp - hp;
        return c;
    }
};

struct SvfState
{
    double s1 = 0, s2 = 0;

    double tick (double x, const SvfCoefficients& c)
    {
        const double a = 1 / (1 + c.g * (c.g + c.k)), v3 = x - s2;
        const double v1 = a * (s1 + c.g * v3), v2 = s2 + c.g * v1;
        s1 = 2 * v1 - s1;
        s2 = 2 * v2 - s2;
        return c.m0 * x + c.m1 * v1 + c.m2 * v2;
    }
};
}
