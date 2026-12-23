#include "Bands.h"
#include "Prototypes.h"
#include "Refine.h"
#include <complex>

namespace openwork::eq
{
// Slopes between whole orders, and the brickwall

namespace
{
Analogue flipped (const Analogue& a)
{
    if (a.n2 == 0 && a.d2 == 0) return { 0, a.n0, a.n1, 0, a.d0, a.d1 };
    return { a.n0, a.n1, a.n2, a.d0, a.d1, a.d2 };
}

Analogue settled (Analogue a)
{
    if (a.d2 == 0) return { 0, a.n1 / a.d1, a.n0 / a.d1, 0, 1, a.d0 / a.d1 };
    const double d = a.d2;
    return { a.n2 / d, a.n1 / d, a.n0 / d, 1, a.d1 / d, a.d0 / d };
}

std::array<std::array<double, 2>, 2> bandPair (double w, double z, double q)
{
    if (z >= 1)
    {
        const double root = std::sqrt (z * z - 1);
        return { { { w * (z + root) / q, 1 }, { w * (z - root) / q, 1 } } };
    }
    const std::complex<double> p (-z * w / q, w * std::sqrt (1 - z * z) / q);
    const auto r = std::sqrt (p * p - 4.0), a = (p + r) / 2.0, b = (p - r) / 2.0;
    const auto s = std::abs (a) > std::abs (b) ? a : b;
    const double n = std::norm (s);
    return { { { -2 * s.real(), n }, { -2 * s.real() / n, 1 / n } } };
}

void halfCut (Design& d, int row, bool low, double sharpen)
{
    const auto& t = prototypes::halfCuts[(size_t) row];
    std::array<std::array<double, 2>, 6> firsts;
    int count = 0;
    const auto add = [&] (const Analogue& a) { d.analogue[(size_t) d.count++] = settled (low ? flipped (a) : a); };
    for (size_t i = 0; i < t.pole.size(); ++i) firsts[(size_t) count++] = { t.pole[i], t.zero[i] };
    if (t.reals) firsts[(size_t) count++] = { t.real[0], 0 };
    for (int i = 0; i < count; i += 2)
    {
        const auto [a, b] = firsts[(size_t) i];
        const double x = b > 0 ? 1 / b : 0;
        if (i + 1 == count) { add ({ 0, x * a, a, 0, 1, a }); break; }
        const auto [c, e] = firsts[(size_t) i + 1];
        const double y = e > 0 ? 1 / e : 0, g = a * c;
        add ({ g * x * y, g * (x + y), g, 1, a + c, a * c });
    }
    if (t.pairs) add ({ 0, 0, t.w[0] * t.w[0], 1, 2 * t.z[0] * t.w[0] * sharpen, t.w[0] * t.w[0] });
}

void halfBand (Design& d, int row, bool notch, double q)
{
    const auto& t = prototypes::halfCuts[(size_t) row];
    const auto add = [&] (const Analogue& a) { d.analogue[(size_t) d.count++] = a; };
    if (t.pairs)
    {
        const double w = notch ? 1 / t.w[0] : t.w[0];
        for (const auto& [mid, size] : bandPair (w, t.z[0], q))
            if (notch) add ({ 1, 0, 1, 1, mid, size });
            else add ({ 0, w / q, 0, 1, mid, size });
    }
    if (t.reals)
    {
        const double w = notch ? 1 / t.real[0] : t.real[0];
        if (notch) add ({ 1, 0, 1, 1, w / q, 1 });
        else add ({ 0, w / q, 0, 1, w / q, 1 });
    }
    for (size_t i = 0; i < t.pole.size(); ++i)
    {
        const double a = notch ? 1 / t.pole[i] : t.pole[i], b = notch ? 1 / t.zero[i] : t.zero[i], g = notch ? 1 : a / b;
        add ({ g, g * b / q, g, 1, a / q, 1 });
    }
}

struct Step { double size, damp; bool pair; };

int halfShelf (std::array<Step, 3>& steps, int row, double gain)
{
    const auto& t = prototypes::halfShelves[(size_t) row];
    const double x = std::clamp (gain / 60, 0.0, 1.0);
    const auto read = [x] (const std::array<double, prototypes::shelfTerms>& c) { double v = 0; for (size_t i = c.size(); i-- > 0;) v = v * x + c[i]; return v; };
    double left = gain / 40 * std::numbers::ln10;
    int count = 0;
    for (int i = 0; i < t.pairs; ++i)
    {
        const bool last = i == t.pairs - 1 && ! t.reals;
        const double size = last ? left / 2 : x * read (t.terms[(size_t) i]);
        left -= 2 * size;
        steps[(size_t) count++] = { std::exp (size), 2 * std::exp (read (t.terms[(size_t) (t.pairs + i)])), true };
    }
    if (t.reals) steps[(size_t) count++] = { std::exp (left), 0, false };
    return count;
}
}

Design prototype (Shape shape, double order, double frequency, double gain, double q, double rate)
{
    constexpr double pi = std::numbers::pi;
    order = usableOrder (shape, order);
    Design d;
    d.w0 = 2 * pi * std::clamp (frequency, 1.0, rate * 0.499) / rate;
    const auto add = [&d] (const Analogue& a) { d.analogue[(size_t) d.count++] = a; };
    const bool cut = shape == Shape::lowCut || shape == Shape::highCut;
    const double half2 = isBand (shape) ? order / 2 : order;
    if (cut && order >= brickwall)
    {
        const auto put = [&] (const Analogue& a) { add (settled (shape == Shape::lowCut ? flipped (a) : a)); };
        for (size_t i = 0; i < prototypes::wallPole.size(); ++i)
        {
            const double p = prototypes::wallPole[i], z = prototypes::wallZero[i], g = p * p / (z * z);
            put ({ g, 0, p * p, 1, prototypes::wallDamp[i] * p, p * p });
        }
        put ({ 0, 0, prototypes::wallReal, 0, 1, prototypes::wallReal });
        return d;
    }
    if (half2 < 4 && half2 != std::floor (half2) && shape != Shape::flatTilt && shape != Shape::allPass)
    {
        const int row = (int) half2;
        if (cut) halfCut (d, row, shape == Shape::lowCut, std::numbers::sqrt2 / 2 / q);
        else if (shape == Shape::notch || shape == Shape::bandPass) halfBand (d, row, shape == Shape::notch, q);
        else
        {
            const double total = shape == Shape::tilt ? 2 * gain : gain;
            if (shape == Shape::tilt) d.scale = std::pow (10, -gain / 20);
            d.inverted = total < 0;
            std::array<Step, 3> steps;
            const int count = halfShelf (steps, row - 1, std::abs (total));
            int sharp = 0;
            for (int i = 1; i < count; ++i)
                if (steps[(size_t) i].pair && steps[(size_t) i].damp < steps[(size_t) sharp].damp) sharp = i;
            for (int i = 0; i < count; ++i)
            {
                const auto& [g, z, pair] = steps[(size_t) i];
                if (shape == Shape::bell)
                {
                    if (! pair) { add ({ 1, g / q, 1, 1, 1 / (g * q), 1 }); continue; }
                    const auto up = bandPair (g, z / 2, q), down = bandPair (1 / g, z / 2, q);
                    for (size_t k = 0; k < 2; ++k) add ({ 1, up[k][0], up[k][1], 1, down[k][0], down[k][1] });
                    continue;
                }
                const double damp = z * (i == sharp ? std::pow (std::numbers::sqrt2 / 2 / q, 5 / std::log2 (1600)) : 1);
                const Analogue a = pair ? Analogue { 1, damp * g, g * g, 1, damp / g, 1 / (g * g) } : Analogue { 0, 1, g, 0, 1, 1 / g };
                add (shape == Shape::lowShelf ? a : settled (flipped (a)));
            }
        }
        return d;
    }
    if (shape == Shape::allPass)
    {
        const int n = std::clamp ((int) std::ceil (order), 1, 2 * maxSections);
        if (n % 2) add ({ 0, 1, -1, 0, 1, 1 });
        for (int k = 0; k < n / 2; ++k)
        {
            double damp = 2 * std::cos (n % 2 ? (k + 1) * pi / n : (2 * k + 1) * pi / (2 * n));
            if (k == n / 2 - 1) damp *= std::numbers::sqrt2 / 2 / q;
            add ({ 1, -damp, 1, 1, damp, 1 });
        }
    }
    else if (isBand (shape))
    {
        const int half = std::clamp ((int) std::ceil (order / 2), 1, maxSections);
        const double edge = shape == Shape::bell ? std::pow (10, std::abs (gain) / 40 / half) : 1;
        d.inverted = shape == Shape::bell && gain < 0;
        const auto top = [&] (double middle, double size)
        {
            return shape == Shape::bell ? std::array { 1.0, middle, size } : shape == Shape::notch ? std::array { 1.0, 0.0, 1.0 } : std::array { 0.0, 1 / q, 0.0 };
        };
        if (half % 2)
        {
            const auto n = top (edge / q, 1);
            add ({ n[0], n[1], n[2], 1, 1 / (edge * q), 1 });
        }
        for (int k = 0; k < half / 2; ++k)
        {
            const double angle = pi / 2 + (2 * k + 1) * pi / (2 * half);
            const auto root = [&] (double radius)
            {
                const auto p = std::polar (radius / q, angle), r = std::sqrt (p * p - 4.0);
                const auto a = (p + r) / 2.0, b = (p - r) / 2.0;
                return std::abs (a) > std::abs (b) ? a : b;
            };
            const auto pole = root (1 / edge), zero = root (edge);
            const auto high = top (-2 * zero.real(), std::norm (zero));
            const auto low = top (-2 * zero.real() / std::norm (zero), 1 / std::norm (zero));
            add ({ high[0], high[1], high[2], 1, -2 * pole.real(), std::norm (pole) });
            add ({ low[0], low[1], low[2], 1, -2 * pole.real() / std::norm (pole), 1 / std::norm (pole) });
        }
    }
    else if (shape == Shape::flatTilt)
    {
        constexpr int steps = 14;
        const double k = std::pow (10, std::abs (gain) / 5 / 40);
        d.inverted = gain < 0;
        for (int i = 0; i < steps; i += 2)
        {
            const double a = 7 * std::exp2 (i) / frequency, b = 2 * a;
            add ({ k * k * k * k, k * k * k * (a + b), k * k * a * b, 1, k * (a + b), k * k * a * b });
        }
        double hinge = 1;
        for (int i = 0; i < d.count; ++i) hinge *= d.analogue[(size_t) i].power (1);
        d.scale = std::pow (hinge, d.inverted ? 0.5 : -0.5);
    }
    else
    {
        const int n = std::clamp ((int) std::ceil (order), 1, 2 * maxSections);
        double total = gain;
        if (shape == Shape::tilt)
        {
            total = 2 * gain;
            d.scale = std::pow (10, -gain / 20);
        }
        d.inverted = ! cut && total < 0;
        const double part = std::abs (total) / n;
        if (n % 2)
        {
            const double a = std::pow (10, part / 40);
            if (shape == Shape::lowCut) add ({ 0, 1, 0, 0, 1, 1 });
            else if (shape == Shape::highCut) add ({ 0, 0, 1, 0, 1, 1 });
            else if (shape == Shape::lowShelf) add ({ 0, 1, a, 0, 1, 1 / a });
            else add ({ 0, a * a, a, 0, 1, a });
        }
        for (int k = 0; k < n / 2; ++k)
        {
            const double angle = n % 2 ? (k + 1) * pi / n : (2 * k + 1) * pi / (2 * n);
            double damp = 2 * std::cos (angle);
            if (k == n / 2 - 1) damp *= std::pow (std::numbers::sqrt2 / 2 / q, cut ? 1 : 5 / std::log2 (1600));
            const double a = std::pow (10, 2 * part / 40), r = std::sqrt (a);
            if (shape == Shape::lowCut) add ({ 1, 0, 0, 1, damp, 1 });
            else if (shape == Shape::highCut) add ({ 0, 0, 1, 1, damp, 1 });
            else if (shape == Shape::lowShelf) add ({ 1, r * damp, a, 1, damp / r, 1 / a });
            else add ({ a * a, a * r * damp, a, 1, r * damp, a });
        }
    }
    return d;
}

Design design (Shape shape, double order, double frequency, double gain, double q, double rate, bool exact)
{
    auto d = prototype (shape, order, frequency, gain, q, rate);
    for (int i = 0; i < d.count; ++i)
    {
        auto& s = d.digital[(size_t) i];
        if (shape == Shape::allPass)
        {
            const auto& a = d.analogue[(size_t) i];
            const double t = std::tan (d.w0 / 2), z = a.d2 + a.d1 * t + t * t;
            if (a.d2 == 0) s = { (1 - t) / (t + 1), -1, 0, (t - 1) / (t + 1), 0 };
            else
            {
                const double a1 = 2 * (t * t - 1) / z, a2 = (1 - a.d1 * t + t * t) / z;
                s = { a2, a1, 1, a1, a2 };
            }
            continue;
        }
        if (order >= brickwall)
        {
            const auto& a = d.analogue[(size_t) i];
            const double c = 1 / std::tan (std::min (d.w0, 0.98 * std::numbers::pi) / 2), z = a.d2 * c * c + a.d1 * c + a.d0;
            if (a.d2 == 0) s = { (a.n1 * c + a.n0) / z, (a.n0 - a.n1 * c) / z, 0, (a.d0 - a.d1 * c) / z, 0 };
            else s = { (a.n2 * c * c + a.n1 * c + a.n0) / z, 2 * (a.n0 - a.n2 * c * c) / z, (a.n2 * c * c - a.n1 * c + a.n0) / z, 2 * (a.d0 - a.d2 * c * c) / z, (a.d2 * c * c - a.d1 * c + a.d0) / z };
            continue;
        }
        s = match (d.analogue[(size_t) i], d.w0, 2 * std::numbers::pi * 20500 / rate);
        if (d.inverted) s = s.inverse();
    }
    const double audible = std::min (0.99 * std::numbers::pi, 2 * std::numbers::pi * 20500 / rate);
    if (exact && d.count > 1 && order < brickwall && shape != Shape::flatTilt && shape != Shape::allPass && d.w0 > 0.05 * std::numbers::pi)
        refine<maxSections> (d.digital.data(), d.count, d.w0, audible, [&d] (double w) { return analoguePower (d, w) / (d.scale * d.scale); });
    auto& first = d.digital[0];
    first.b0 *= d.scale;
    first.b1 *= d.scale;
    first.b2 *= d.scale;
    return d;
}

double digitalPower (const Design& d, double w)
{
    double p = 1;
    for (int i = 0; i < d.count; ++i) p *= std::norm (d.digital[(size_t) i].response (w));
    return p;
}

double analoguePower (const Design& d, double w)
{
    double p = 1;
    for (int i = 0; i < d.count; ++i) p *= d.analogue[(size_t) i].power (w / d.w0);
    return (d.inverted ? 1 / p : p) * d.scale * d.scale;
}

double autoGain (const std::array<Band, maxBands>& bands, double rate)
{
    constexpr int points = 96;
    std::array<double, points> power;
    power.fill (1);
    for (const auto& b : bands)
    {
        if (! b.on) continue;
        const auto d = prototype (b.shape, b.order, b.frequency, b.gain, b.q, rate);
        const double share = b.place == Place::stereo ? 1 : 0.5;
        for (int i = 0; i < points; ++i)
        {
            const double hz = 42 * std::pow (14250.0 / 42, i / (points - 1.0));
            power[(size_t) i] *= 1 + share * (analoguePower (d, 2 * std::numbers::pi * hz / rate) - 1);
        }
    }
    double mean = 0;
    for (double p : power) mean += std::sqrt (std::max (p, 0.0)) / points;
    return std::clamp (1 / std::max (mean, 1e-3), 0.03, 30.0);
}
}
