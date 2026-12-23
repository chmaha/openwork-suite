#include "Bands.h"
#include <chrono>
#include <cstddef>
#include <cstdio>
using namespace openwork::eq;

int main()
{
    const char* names[] { "bell", "low shelf", "high shelf", "low cut", "high cut", "notch", "band pass", "tilt", "flat tilt", "all pass" };
    bool good = true;
    for (int s = 0; s < 10; ++s)
        for (double rate : { 48000.0, 96000.0 })
        {
            double worst = 0, at = 0, wf = 0, wq = 0, wg = 0, typical = 0;
            double wo = 0;
            for (double f : { 20.0, 100.0, 1000.0, 5000.0, 10000.0, 16000.0, 20000.0 })
                for (double g : { -12.0, 6.0, 12.0 })
                    for (double q : { 0.35, 0.7071, 4.0 })
                        for (double n : { 1., 1.3, 2., 2.5, 3., 4., 5.5, 8., 13.7, 16., brickwall })
                        {
                            const auto shape = (Shape) s;
                            if ((! hasSlope (shape) && n != 2) || (! hasGain (shape) && g != 12) || (isBand (shape) && (n < leastOrder (shape) || n == brickwall)) || (n == brickwall && hasGain (shape))) continue;
                            const auto d = design (shape, n, f, g, q, rate);
                            for (int i = 0; i < d.count; ++i)
                            {
                                const auto& b = d.digital[(size_t) i];
                                if (! (std::abs (b.a2) < 1 && std::abs (b.a1) < 1 + b.a2 + 1e-12) || ! std::isfinite (b.b0 + b.b1 + b.b2)) { good = false; std::printf ("unstable %s %g %g %g %g\n", names[s], f, g, q, n); }
                            }
                            for (int i = 0; i < 400; ++i)
                            {
                                const double hz = 10 * std::pow (std::min (20000.0, rate * 0.49) / 10, i / 399.0), w = 2 * std::numbers::pi * hz / rate;
                                const double an = 10 * std::log10 (analoguePower (d, w) + 1e-30), di = 10 * std::log10 (digitalPower (d, w) + 1e-30);
                                if (an < -48 || (n == brickwall && (shape == Shape::lowCut ? hz < f * 1.01 : hz > f * 0.99))) continue;
                                const double e = std::abs (an - di);
                                if (e > worst) { worst = e; at = hz; wf = f; wq = q; wg = g; wo = n; }
                                if (f <= 5000) typical = std::max (typical, e);
                            }
                        }
            std::printf ("%-10s %6.0f  worst %.3f dB at %5.0f Hz (f %g g %g q %g n %g)  bands to 5 kHz %.3f dB\n", names[s], rate, worst, at, wf, wg, wq, wo, typical);
        }
    double off = 0, between = 0;
    for (auto shape : { Shape::bell, Shape::notch, Shape::bandPass })
        for (double n : { 1., 2., 2.4, 3., 4., 5., 6., 8., 9.5, 12., 14.6, 16. })
            for (double q : { 0.1, 0.7071, 6.0 })
                for (double x = 0.05; x < 20; x *= 1.07)
                {
                    const double bent = n < 2 ? 1 - std::pow (1 - n / 2, 2.4) : 1;
                    const double u = std::pow (q * std::abs (x - 1 / x), n / bent), a = std::pow (10, 9 / 20.0);
                    const double p = shape == Shape::bell ? (u + a) / (u + 1 / a) : shape == Shape::notch ? u / (1 + u) : std::pow (1 + u, -bent);
                    if (p < 1e-6 || (n == 1 && shape != Shape::bandPass)) continue;
                    const auto d = prototype (shape, n, 1000, 9, q, 96000);
                    auto& to = n / 2 != std::floor (n / 2) ? between : off;
                    to = std::max (to, std::abs (10 * std::log10 (analoguePower (d, d.w0 * x) / p)));
                }
    std::printf ("steep bands against the published formula: %.2g dB, in-between slopes %.3f dB\n", off, between);
    good = good && off < 1e-6 && between < 0.2;
    double edge = 0;
    for (double n : { 0.2, 0.6, 1.1, 1.5, 1.9, 2.5, 3.5, 4.3, 6.8, 7.5, 9.4, 12.2, 15.7 })
        for (double x = 0.01; x < 50; x *= 1.1)
            for (double g : { 0.0, 12.0, 30.0 })
            {
                const double bent = n < 1 ? 1 - std::pow (1 - n, 2.4) : 1, u = std::pow (x, 2 * n / bent), a = std::pow (10, g / 20), p = g > 0 ? (u + a) / (u + 1 / a) : std::pow (1 + u, -bent);
                if (p < 1e-8 || (g > 0 && (n < 1 || n > 8))) continue;
                const auto d = prototype (g > 0 ? Shape::lowShelf : Shape::highCut, n, 1000, g, std::numbers::sqrt2 / 2, 96000);
                edge = std::max (edge, std::abs (10 * std::log10 (analoguePower (d, d.w0 * x) / p)));
            }
    std::printf ("in-between cuts and shelves against the ideal: %.3f dB\n", edge);
    good = good && edge < 0.12;
    double high = 0;
    for (int s = 0; s < 8; ++s)
        for (double rate : { 44100.0, 48000.0 })
            for (double f : { 22000.0, 26000.0, 30000.0 })
                for (double n : { 2., 2.7, 8. })
                {
                    const auto d = design ((Shape) s, n, f, 12, 0.7071, rate);
                    for (double hz = 20; hz < 20000; hz *= 1.05)
                    {
                        const double w = 2 * std::numbers::pi * hz / rate, an = 10 * std::log10 (analoguePower (d, w) + 1e-30);
                        if (an > -48) high = std::max (high, std::abs (an - 10 * std::log10 (digitalPower (d, w) + 1e-30)));
                    }
                }
    std::printf ("bands above 20 kHz against their analogue curves: %.2f dB\n", high);
    good = good && high < 0.7;
    double jump = 0;
    for (auto shape : { Shape::bell, Shape::highShelf, Shape::lowCut, Shape::highCut, Shape::bandPass, Shape::notch })
        for (double n = leastOrder (shape); n + 0.1 < (shape == Shape::highShelf ? 8 : 16); n += 0.1)
            for (double hz : { 300.0, 700.0, 1500.0 })
            {
                const auto at = [&] (double order) { const auto d = prototype (shape, order, 1000, 9, 0.7071, 48000); return 10 * std::log10 (analoguePower (d, d.w0 * hz / 1000)); };
                jump = std::max (jump, std::abs (at (n + 0.1) - at (n)));
            }
    std::printf ("largest change for 0.6 dB/oct more slope: %.2f dB\n", jump);
    good = good && jump < 1.4;
    double ripple = 0, stop = -200;
    for (auto shape : { Shape::lowCut, Shape::highCut })
        for (double f : { 100.0, 1000.0, 8000.0, 18000.0 })
        {
            const auto d = design (shape, brickwall, f, 0, 0.7071, 48000);
            for (double hz = 10; hz < 23900; hz *= 1.003)
            {
                const double x = shape == Shape::lowCut ? f / hz : hz / f, v = 10 * std::log10 (digitalPower (d, 2 * std::numbers::pi * hz / 48000) + 1e-30);
                if (x < 1) ripple = std::max (ripple, std::abs (v));
                if (x > 1.2) stop = std::max (stop, v);
            }
        }
    std::printf ("brickwall: %.3f dB ripple, %.1f dB at and beyond 1.2 times the edge\n", ripple, stop);
    good = good && ripple < 0.02 && stop < -85;
    double bend = 0;
    for (double g : { -30.0, 12.0, 30.0 })
        for (double hz = 30; hz < 20000; hz *= 1.1)
            bend = std::max (bend, std::abs (10 * std::log10 (analoguePower (prototype (Shape::flatTilt, 2, 1000, g, 0.7, 48000), 2 * std::numbers::pi * hz / 48000)) - g / 5 * std::log2 (hz / 1000)) / std::abs (g));
    std::printf ("flat tilt away from a straight line: %.2f %% of its gain\n", 100 * bend);
    good = good && bend < 0.05;
    const auto start = std::chrono::steady_clock::now();
    double keep = 0;
    for (int i = 0; i < 20000; ++i) keep += design (Shape::bell, 2, 20 + i * 0.9, 12, 1, 48000).digital[0].b0;
    std::printf ("bell design %.2f us (%.0f)\n", std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now() - start).count() / 20000, keep);
    return good ? 0 : 1;
}
