#include "Bands.h"

namespace openwork::eq
{
Design prototype (Shape shape, int order, double frequency, double gain, double q, double rate)
{
    constexpr double pi = std::numbers::pi;
    Design d;
    d.w0 = 2 * pi * std::clamp (frequency, 1.0, rate * 0.499) / rate;
    const auto add = [&d] (const Analogue& a) { d.analogue[(size_t) d.count++] = a; };
    if (isBand (shape))
    {
        const int half = std::clamp (order / 2, 1, maxSections);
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
        const bool cut = shape == Shape::lowCut || shape == Shape::highCut;
        const int n = std::clamp (order, 1, 2 * maxSections);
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

Design design (Shape shape, int order, double frequency, double gain, double q, double rate)
{
    auto d = prototype (shape, order, frequency, gain, q, rate);
    for (int i = 0; i < d.count; ++i)
    {
        auto& s = d.digital[(size_t) i];
        s = match (d.analogue[(size_t) i], d.w0, 2 * std::numbers::pi * 20500 / rate);
        if (d.inverted) s = s.inverse();
    }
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
