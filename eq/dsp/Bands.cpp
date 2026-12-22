#include "Bands.h"

namespace openwork::eq
{
Design prototype (Shape shape, int order, double frequency, double gain, double q, double rate)
{
    constexpr double pi = std::numbers::pi;
    Design d;
    d.w0 = 2 * pi * std::clamp (frequency, 1.0, rate * 0.499) / rate;
    const auto add = [&d] (const Analogue& a) { d.analogue[(size_t) d.count++] = a; };
    if (shape == Shape::bell)
    {
        const double a = std::pow (10, std::abs (gain) / 40);
        d.inverted = gain < 0;
        add ({ 1, a / q, 1, 1, 1 / (a * q), 1 });
    }
    else if (shape == Shape::notch) add ({ 1, 0, 1, 1, 1 / q, 1 });
    else if (shape == Shape::bandPass) add ({ 0, 1 / q, 0, 1, 1 / q, 1 });
    else
    {
        const bool cut = shape == Shape::lowCut || shape == Shape::highCut;
        const int n = std::clamp (order, 1, cut ? 2 * maxSections : 4);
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
            if (k == n / 2 - 1) damp *= std::numbers::sqrt2 / 2 / q;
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
    constexpr int points = 64;
    std::array<double, points> power;
    power.fill (1);
    for (const auto& b : bands)
    {
        if (! b.on) continue;
        const auto d = prototype (b.shape, b.order, b.frequency, b.gain, b.q, rate);
        const double share = b.place == Place::stereo ? 1 : 0.5;
        for (int i = 0; i < points; ++i)
        {
            const double hz = 50 * std::pow (240, i / (points - 1.0));
            power[(size_t) i] *= 1 + share * (analoguePower (d, 2 * std::numbers::pi * hz / rate) - 1);
        }
    }
    double mean = 0;
    for (double p : power) mean += p / points;
    return std::clamp (1 / std::sqrt (std::max (mean, 1e-6)), 0.03, 30.0);
}
}
