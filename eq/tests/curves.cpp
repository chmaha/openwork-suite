#include "Bands.h"
#include <chrono>
#include <cstdio>
using namespace openwork::eq;

int main()
{
    const char* names[] { "bell", "low shelf", "high shelf", "low cut", "high cut", "notch", "band pass", "tilt" };
    bool good = true;
    for (int s = 0; s < 8; ++s)
        for (double rate : { 48000.0, 96000.0 })
        {
            double worst = 0, at = 0, wf = 0, wq = 0, wg = 0, typical = 0;
            int wo = 0;
            for (double f : { 20.0, 100.0, 1000.0, 5000.0, 10000.0, 16000.0, 20000.0 })
                for (double g : { -12.0, 6.0, 12.0 })
                    for (double q : { 0.35, 0.7071, 4.0 })
                        for (int n : { 1, 2, 4, 8, 16 })
                        {
                            const auto shape = (Shape) s;
                            if ((! hasSlope (shape) && n != 2) || (! hasGain (shape) && g != 12) || (hasGain (shape) && n > 4)) continue;
                            const auto d = design (shape, n, f, g, q, rate);
                            for (int i = 0; i < d.count; ++i)
                            {
                                const auto& b = d.digital[(size_t) i];
                                if (! (std::abs (b.a2) < 1 && std::abs (b.a1) < 1 + b.a2 + 1e-12) || ! std::isfinite (b.b0 + b.b1 + b.b2)) { good = false; std::printf ("unstable %s %g %g %g %d\n", names[s], f, g, q, n); }
                            }
                            for (int i = 0; i < 400; ++i)
                            {
                                const double hz = 10 * std::pow (std::min (20000.0, rate * 0.49) / 10, i / 399.0), w = 2 * std::numbers::pi * hz / rate;
                                const double an = 10 * std::log10 (analoguePower (d, w) + 1e-30), di = 10 * std::log10 (digitalPower (d, w) + 1e-30);
                                if (an < -48) continue;
                                const double e = std::abs (an - di);
                                if (e > worst) { worst = e; at = hz; wf = f; wq = q; wg = g; wo = n; }
                                if (f <= 5000) typical = std::max (typical, e);
                            }
                        }
            std::printf ("%-10s %6.0f  worst %.3f dB at %5.0f Hz (f %g g %g q %g n %d)  bands to 5 kHz %.3f dB\n", names[s], rate, worst, at, wf, wg, wq, wo, typical);
        }
    const auto start = std::chrono::steady_clock::now();
    double keep = 0;
    for (int i = 0; i < 20000; ++i) keep += design (Shape::bell, 2, 20 + i * 0.9, 12, 1, 48000).digital[0].b0;
    std::printf ("bell design %.2f us (%.0f)\n", std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now() - start).count() / 20000, keep);
    return good ? 0 : 1;
}
