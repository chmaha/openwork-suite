#include "Engine.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <random>
#include <utility>
using namespace openwork::eq;

static bool good = true;
static void check (const char* name, double value, double limit)
{
    const bool ok = value <= limit;
    good = good && ok;
    std::printf ("%-4s %-46s %.3g (limit %.3g)\n", ok ? "ok" : "FAIL", name, value, limit);
}

int main()
{
    constexpr double rate = 48000, pi = std::numbers::pi;
    constexpr int n = 48000;
    std::mt19937 random (1);
    std::uniform_real_distribution<double> flat (-1, 1);
    std::vector<double> l (n), r (n);
    const auto run = [&] (Engine& e) { for (int i = 0; i < n; i += 480) e.process (&l[(size_t) i], &r[(size_t) i], 480); };
    const auto rms = [] (const std::vector<double>& v) { double s = 0; for (int i = n / 2; i < n; ++i) s += v[(size_t) i] * v[(size_t) i]; return std::sqrt (s / (n / 2)); };
    const auto sine = [&] (double hz, double level) { for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = level * std::sin (2 * pi * hz * i / rate); };
    {
        Engine e;
        e.prepare (rate);
        for (int i = 0; i < n; ++i) { l[(size_t) i] = flat (random); r[(size_t) i] = flat (random); }
        const auto a = l, b = r;
        run (e);
        double worst = 0;
        for (int i = 0; i < n; ++i) worst = std::max ({ worst, std::abs (l[(size_t) i] - a[(size_t) i]), std::abs (r[(size_t) i] - b[(size_t) i]) });
        check ("no bands leaves the audio untouched", worst, 0);
    }
    double worst = 0;
    for (int shape = 0; shape < 8; ++shape)
        for (double hz : { 60.0, 900.0, 7000.0, 18000.0 })
        {
            Engine e;
            e.prepare (rate);
            Band b;
            b.on = true; b.shape = (Shape) shape; b.gain = 9; b.frequency = 1500; b.order = 4;
            e.setBand (0, b);
            sine (hz, 0.1);
            const double before = rms (l);
            run (e);
            const double expected = std::sqrt (digitalPower (design (b.shape, 4, 1500, 9, b.q, rate), 2 * pi * hz / rate));
            if (expected > 1e-4) worst = std::max (worst, std::abs (20 * std::log10 (rms (l) / before / expected)));
        }
    check ("sine level matches the drawn curve, dB", worst, 0.02);
    {
        double still = 0, moved = 0, kept = 0;
        for (auto place : { Place::left, Place::right, Place::mid, Place::side })
            for (int way = 0; way < 4; ++way)
            {
                const bool crossed = (way & 1) != 0, ownLoud = (way & 2) != 0;
                Engine e;
                e.prepare (rate);
                Band b;
                b.on = true; b.range = -12; b.threshold = -30; b.place = place; b.crossed = crossed;
                e.setBand (0, b);
                const bool parts = place == Place::mid || place == Place::side, first = place == Place::left || place == Place::mid;
                for (int i = 0; i < n; ++i)
                {
                    const double x = 0.5 * std::sin (2 * pi * 1000 * i / rate), quiet = 0.001 * x, one = first == ownLoud ? x : quiet, two = first == ownLoud ? quiet : x;
                    l[(size_t) i] = parts ? one + two : one;
                    r[(size_t) i] = parts ? one - two : two;
                }
                const auto part = [&] (bool one) { std::vector<double> v (n); for (size_t i = 0; i < v.size(); ++i) v[i] = parts ? (one ? l[i] + r[i] : l[i] - r[i]) / 2 : one ? l[i] : r[i]; return rms (v); };
                const double ownBefore = part (first), farBefore = part (! first);
                run (e);
                const double change = 20 * std::log10 (part (first) / ownBefore);
                kept = std::max (kept, std::abs (20 * std::log10 (part (! first) / farBefore)));
                const bool loud = crossed != ownLoud;
                (loud ? moved : still) = std::max (loud ? moved : still, std::abs (change + (loud ? 12 : 0)));
            }
        check ("a band moves when the part it hears is loud, dB from -12", moved, 0.1);
        check ("a band rests when the part it hears is quiet, dB", still, 0.01);
        check ("the part it only listens to stays, dB", kept, 1e-9);
    }
    {
        Engine e;
        e.prepare (rate);
        Band b;
        b.on = true; b.shape = Shape::lowCut; b.frequency = 300; b.order = 1;
        sine (1000, 0.5);
        double step = 0;
        const double steepest = 0.5 * 2 * pi * 1000 / rate, fastest = steepest * 2 * pi * 1000 / rate;
        for (int i = 0; i < n; i += 480)
        {
            b.order = 1 + 7.0 * i / n;
            e.setBand (0, b);
            e.process (&l[(size_t) i], &r[(size_t) i], 480);
        }
        for (int i = 4802; i < n; ++i) step = std::max (step, std::abs (l[(size_t) i] - 2 * l[(size_t) i - 1] + l[(size_t) i - 2]) / fastest);
        check ("the slope moves without clicks, bend against a sine", step, 1.3);
    }
    for (auto [place, name] : { std::pair { Place::mid, "mid band leaves the side alone" }, { Place::left, "left band leaves the right alone" } })
    {
        Engine e;
        e.prepare (rate);
        Band b;
        b.on = true; b.gain = 12; b.place = place;
        e.setBand (3, b);
        for (int i = 0; i < n; ++i) { l[(size_t) i] = place == Place::left ? 0 : flat (random); r[(size_t) i] = place == Place::left ? flat (random) : -l[(size_t) i]; }
        const auto a = r;
        run (e);
        double d = 0;
        for (int i = 0; i < n; ++i) d = std::max (d, std::abs (r[(size_t) i] - a[(size_t) i]));
        check (name, d, 1e-12);
    }
    {
        double out[2];
        int i = 0;
        for (double level : { 0.003, 0.9 })
        {
            Engine e;
            e.prepare (rate);
            Band b;
            b.on = true; b.range = -10; b.threshold = -30;
            e.setBand (0, b);
            sine (1000, level);
            const double before = rms (l);
            run (e);
            out[i++] = 20 * std::log10 (rms (l) / before);
        }
        std::printf ("     dynamic band: quiet %.2f dB, loud %.2f dB\n", out[0], out[1]);
        check ("dynamic band rests when quiet, dB", std::abs (out[0]), 0.05);
        check ("dynamic band cuts when loud, dB from -10", std::abs (out[1] + 10), 0.05);
    }
    {
        double off = 0;
        for (double above : { -8.0, -3.0, 0.0, 3.0, 8.0, 20.0 })
        {
            Engine e;
            e.prepare (rate);
            Band b;
            b.on = true; b.range = -12; b.threshold = -40; b.attack = 0;
            e.setBand (0, b);
            sine (1000, std::pow (10, (above - 40) / 20));
            const double before = rms (l);
            run (e);
            off = std::max (off, std::abs (20 * std::log10 (rms (l) / before) + softKnee (above, 12)));
        }
        check ("band follows the soft knee curve, dB", off, 0.15);
        double cut[2];
        int i = 0;
        for (double level : { 0.05, 0.8 })
        {
            Engine e;
            e.prepare (rate);
            Band b;
            b.on = b.automatic = true; b.range = -9;
            e.setBand (0, b);
            sine (1000, level);
            const double before = rms (l);
            run (e);
            cut[i++] = 20 * std::log10 (rms (l) / before);
        }
        check ("automatic threshold works alike at any loud level, dB", std::abs (cut[0] - cut[1]), 0.05);
    }
    {
        Engine e;
        e.prepare (rate);
        double peak = 0;
        for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = 0.25 * flat (random);
        for (int at = 0; at < n; at += 48)
        {
            for (int k = 0; k < maxBands; ++k)
            {
                Band b;
                b.on = flat (random) > -0.5; b.shape = (Shape) (at / 4800 % 9); b.order = 1 + (int) (8 * std::abs (flat (random)));
                b.frequency = 20 * std::pow (1000, std::abs (flat (random))); b.gain = 3 * flat (random); b.q = std::pow (4, flat (random)); b.range = 3 * flat (random);
                if (at % 480 == 0) e.setBand (k, b);
            }
            e.process (&l[(size_t) at], &r[(size_t) at], 48);
        }
        for (int i = 0; i < n; ++i) peak = std::isfinite (l[(size_t) i]) ? std::max (peak, std::abs (l[(size_t) i])) : 1e9;
        check ("random automation stays finite and bounded", peak, 100);
    }
    {
        Engine e;
        e.prepare (rate);
        for (int k = 0; k < maxBands; ++k)
        {
            Band b;
            b.on = true; b.gain = 1; b.frequency = 40 * std::pow (400, k / 23.0); b.range = -3;
            e.setBand (k, b);
        }
        for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = flat (random);
        const auto t = std::chrono::steady_clock::now();
        run (e);
        check ("24 dynamic bands, percent of one core", 100 * std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count(), 15);
    }
    return good ? 0 : 1;
}
