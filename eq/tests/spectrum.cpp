#include "Engine.h"
#include "Linear.h"
#include "Natural.h"
#include "Character.h"
#include <chrono>
#include <complex>
#include <cstdio>
#include <random>
using namespace openwork;
using namespace openwork::eq;

static bool good = true;
static void check (const char* name, double value, double limit)
{
    const bool ok = value <= limit;
    good = good && ok;
    std::printf ("%-4s %-52s %.3g (limit %.3g)\n", ok ? "ok" : "FAIL", name, value, limit);
}

int main()
{
    constexpr double rate = 48000, pi = std::numbers::pi;
    constexpr int n = 65536;
    std::vector<double> l (n), r (n);
    const auto level = [&] (const std::vector<double>& v, double hz)
    {
        Complex sum;
        double total = 0;
        for (int i = n / 2; i < n; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (2 * pi * (i - n / 2) / (n / 2));
            sum += v[(size_t) i] * w * std::polar (1.0, -2 * pi * hz * i / rate);
            total += w;
        }
        return 20 * std::log10 (2 * std::abs (sum) / total + 1e-12);
    };
    const auto none = [] (int) { return 0.0; };

    // Linear phase

    for (int resolution = 0; resolution < Linear::resolutions; ++resolution)
    {
        Linear f;
        f.prepare (rate);
        f.choose (resolution);
        std::array<Band, maxBands> bands;
        std::fill (l.begin(), l.end(), 0);
        r = l;
        l[0] = r[0] = 1;
        f.setBands (bands);
        for (int i = 0; i < n; i += 256) f.process (&l[(size_t) i], &r[(size_t) i], 256, none, nullptr);
        double error = 0;
        for (int i = 0; i < n; ++i) error = std::max (error, std::abs (l[(size_t) i] - (i == f.latency (resolution) ? 1 : 0)));
        check ("linear: flat is a pure delay of the stated latency", error, 1e-12);

        bands[0].on = bands[1].on = bands[2].on = true;
        bands[0].frequency = 1000; bands[0].gain = 9; bands[0].q = 2;
        bands[1].shape = Shape::highShelf; bands[1].frequency = 6000; bands[1].gain = -7;
        bands[2].shape = Shape::lowShelf; bands[2].frequency = 300; bands[2].gain = 5; bands[2].place = Place::mid;
        f.reset();
        f.setBands (bands);
        std::fill (l.begin(), l.end(), 0);
        r = l;
        l[0] = r[0] = 1;
        for (int i = 0; i < n; i += 256) f.process (&l[(size_t) i], &r[(size_t) i], 256, none, nullptr);
        const int centre = f.latency (resolution);
        double skew = 0;
        for (int i = 1; i < centre && centre + i < n; ++i) skew = std::max (skew, std::abs (l[(size_t) (centre - i)] - l[(size_t) (centre + i)]));
        check ("linear: response is symmetric", skew, 1e-10);
        Fft fft (n);
        std::vector<Complex> x (l.begin(), l.end());
        fft.forward (x.data());
        double worst = 0;
        for (int k = 60; k < n * 20 / 48; ++k)
        {
            double want = 1;
            for (int b = 0; b < 3; ++b) want *= analoguePower (prototype (bands[(size_t) b].shape, 2, bands[(size_t) b].frequency, bands[(size_t) b].gain, bands[(size_t) b].q, rate), 2 * pi * k / n);
            worst = std::max (worst, std::abs (20 * std::log10 (std::abs (x[(size_t) k])) - 10 * std::log10 (want)));
        }
        check ("linear: matches the analogue curve, dB", worst, 0.1);

        bands[1].on = bands[2].on = false;
        bands[0].frequency = 30; bands[0].gain = 12; bands[0].q = 5;
        f.reset();
        f.setBands (bands);
        constexpr int longer = 4 * n;
        std::vector<double> a (longer), b (longer);
        a[0] = b[0] = 1;
        for (int i = 0; i < longer; i += 256) f.process (&a[(size_t) i], &b[(size_t) i], 256, none, nullptr);
        double deep = 0;
        for (double hz = 15; hz < 80; hz += 0.5)
        {
            Complex sum = 0;
            for (int i = 0; i < longer; ++i) sum += a[(size_t) i] * std::polar (1.0, -2 * pi * hz * i / rate);
            deep = std::max (deep, std::abs (20 * std::log10 (std::abs (sum)) - 10 * std::log10 (analoguePower (prototype (Shape::bell, 2, 30, 12, 5, rate), 2 * pi * hz / rate))));
        }
        std::printf ("     narrow boost at 30 Hz: off by %.3f dB with %.0f ms of delay\n", deep, 1000 * f.latency (resolution) / rate);
        if (resolution == Linear::resolutions - 1) check ("linear: the finest setting holds deep bass, dB", deep, 0.05);
    }

    // Natural phase

    {
        double worst = 0, level2 = 0, before = 0;
        struct Case { Shape shape; double order, frequency, gain, q; Place place; };
        for (const auto& c : { Case { Shape::bell, 2, 1000, 12, 0.7071, Place::stereo }, Case { Shape::bell, 2, 12000, 12, 0.7071, Place::mid }, Case { Shape::highCut, 2, 10000, 0, 0.7071, Place::stereo }, Case { Shape::highShelf, 4, 8000, -9, 0.7071, Place::stereo }, Case { Shape::lowCut, 4, 100, 0, 0.7071, Place::left }, Case { Shape::allPass, 4, 6000, 0, 0.7071, Place::stereo } })
        {
            std::array<Band, maxBands> one;
            auto& b = one[0];
            b.on = true; b.shape = c.shape; b.order = c.order; b.frequency = c.frequency; b.gain = c.gain; b.q = c.q; b.place = c.place;
            Engine e;
            e.prepare (rate);
            Natural f;
            f.prepare (rate);
            f.setBands (one);
            e.setBand (0, b);
            std::vector<double> x (n), y (n);
            e.process (x.data(), y.data(), 4800);
            f.process (x.data(), y.data(), 4800, none);
            std::fill (x.begin(), x.end(), 0);
            y = x;
            x[0] = y[0] = 1;
            e.process (x.data(), y.data(), n);
            const auto plain = x;
            f.process (x.data(), y.data(), n, none);
            Fft fft (n);
            std::vector<Complex> a (x.begin(), x.end()), z (plain.begin(), plain.end());
            fft.forward (a.data());
            fft.forward (z.data());
            const auto d = prototype (b.shape, b.order, b.frequency, b.gain, b.q, rate);
            for (int k = 40; k < n * 20 / 48; k += 7)
            {
                const double w = 2 * pi * k / n;
                Complex want = d.scale;
                for (int s = 0; s < d.count; ++s) { const auto h = d.analogue[(size_t) s].response (w / d.w0); want *= d.inverted ? 1.0 / h : h; }
                if (std::abs (want) < 0.01) continue;
                worst = std::max (worst, 180 / pi * std::abs (std::arg (a[(size_t) k] * std::polar (1.0, w * Natural::latency) * std::conj (want))));
                before = std::max (before, 180 / pi * std::abs (std::arg (z[(size_t) k] * std::conj (want))));
                level2 = std::max (level2, std::abs (20 * std::log10 (std::abs (a[(size_t) k]) / std::abs (z[(size_t) k]))));
            }
        }
        std::printf ("     natural: phase error up to 20 kHz without it %.0f degrees\n", before);
        check ("natural: phase follows analogue to 20 kHz, degrees", worst, 1);
        check ("natural: level is unchanged, dB", level2, 0.05);
    }

    // Character

    {
        const auto shaped = [&] (int kind, double hz, double db, bool check2 = false)
        {
            Character c;
            c.prepare (rate);
            for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = std::pow (10, db / 20) * std::sin (2 * pi * hz * i / rate);
            const auto dry = l;
            c.process (l.data(), r.data(), n, kind);
            double off = 0;
            if (check2) for (int i = 0; i < n; ++i) off = std::max (off, std::abs (l[(size_t) i] - dry[(size_t) i]));
            return off;
        };
        shaped (Character::warm, 1000, 0);
        std::printf ("     warm at full scale, 1 kHz: harmonics %.1f %.1f %.1f dB\n", level (l, 1000), level (l, 2000), level (l, 3000));
        check ("character: warm second harmonic at 1 kHz, dB from -27.9", std::abs (level (l, 2000) + 27.9), 0.3);
        shaped (Character::warm, 100, 0);
        check ("character: warm second harmonic at 100 Hz, dB from -21.9", std::abs (level (l, 200) + 21.9), 0.3);
        shaped (Character::warm, 15000, 0);
        check ("character: a high tone leaves no false tone, dB", level (l, 18000), -80);
        check ("character: subtle leaves quiet sound alone", shaped (Character::subtle, 1000, -4, true), 1e-9);
        shaped (Character::subtle, 1000, 6);
        std::printf ("     subtle at +6 dB, 1 kHz: harmonics %.1f %.1f %.1f dB\n", level (l, 1000) - 6, level (l, 2000) - 6, level (l, 3000) - 6);
        check ("character: subtle third harmonic at +6 dB, from -32.1", std::abs (level (l, 3000) - 6 + 32.1), 4);
        shaped (Character::subtle, 11000, 12);
        double stray = -200;
        for (double hz : { 3000.0, 4000.0, 7000.0, 15000.0, 18000.0 }) stray = std::max (stray, level (l, hz) - 12);
        check ("character: hard driven high tone, false tones, dB", stray, -50);
        check ("character, percent of one core", 100 * [&] { Character c; c.prepare (rate); const auto t = std::chrono::steady_clock::now(); c.process (l.data(), r.data(), n, Character::warm); return std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count() * rate / n; }(), 5);
    }

    // Spectral dynamics

    std::mt19937 random (4);
    std::uniform_real_distribution<double> flat (-1, 1);
    std::array<Band, maxBands> bands;
    bands[0].on = bands[0].spectral = true;
    bands[0].frequency = 3000; bands[0].q = 0.5; bands[0].range = -12; bands[0].threshold = -50;
    const auto fill = [&] { for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = 0.1 * std::sin (2 * pi * 3000 * i / rate) + 0.003 * flat (random); };
    const auto noise = [&] (const std::vector<double>& v, double from, double to) { double s = 0; int c = 0; for (double hz = from; hz < to; hz += 7.3, ++c) s += std::pow (10, level (v, hz) / 10); return 10 * std::log10 (s / c); };
    {
        auto deep = bands;
        deep[0].frequency = 80; deep[0].q = 0.2; deep[0].threshold = -30; deep[0].density = 100;
        double loud[2] {}, quiet[2] {};
        for (int which = 0; which < 2; ++which)
        {
            Spectral s;
            s.prepare (rate);
            s.choose (2 + which);
            s.setBands (deep);
            for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = 0.3 * std::sin (2 * pi * 80 * i / rate) + 0.003 * std::sin (2 * pi * 100 * i / rate);
            const double a = level (l, 80), b = level (l, 100);
            for (int i = 0; i < n; i += 200) s.process (&l[(size_t) i], &r[(size_t) i], std::min (200, n - i), nullptr, nullptr, true);
            loud[which] = level (l, 80) - a;
            quiet[which] = level (l, 100) - b;
        }
        std::printf ("     loud 80 Hz and quiet 100 Hz: High %+.2f and %+.2f dB, Very high %+.2f and %+.2f dB\n", loud[0], quiet[0], loud[1], quiet[1]);
        check ("spectral: Very high cuts a bass note, dB from -12", std::abs (loud[1] + 12), 1);
        check ("  and leaves its quiet neighbour alone, dB", std::abs (quiet[1]), 0.3);
    }
    {
        Spectral s;
        s.prepare (rate);
        s.setBands (bands);
        fill();
        const double peak = level (l, 3000), near = noise (l, 3400, 3900);
        for (int i = 0; i < n; i += 200) s.process (&l[(size_t) i], &r[(size_t) i], std::min (200, n - i), nullptr, nullptr, true);
        std::printf ("     spectral: peak %+.2f dB, nearby noise %+.2f dB\n", level (l, 3000) - peak, noise (l, 3400, 3900) - near);
        check ("spectral: peak is cut, dB from -12", std::abs (level (l, 3000) - peak + 12), 3);
        check ("spectral: nearby noise is left alone, dB", std::abs (noise (l, 3400, 3900) - near), 1);
        for (const bool automatic : { false, true })
            for (const bool around : { false, true })
            {
                auto ranged = bands;
                ranged[0].ranged = true;
                ranged[0].automatic = automatic;
                ranged[0].low = around ? 1000 : 50;
                ranged[0].high = around ? 9000 : 200;
                s.reset();
                s.setBands (ranged);
                fill();
                const double start = level (l, 3000);
                for (int i = 0; i < n; i += 200) s.process (&l[(size_t) i], &r[(size_t) i], std::min (200, n - i), nullptr, nullptr, true);
                const double moved = level (l, 3000) - start;
                std::printf ("     spectral, %s threshold, range %s the tone: %+.2f dB\n", automatic ? "automatic" : "fixed", around ? "around" : "away from", moved);
                if (around) check ("spectral: a range around the tone cuts it, dB from -12", std::abs (moved + 12), 3);
                else if (! automatic) check ("spectral: a range away from the tone leaves it alone, dB", std::abs (moved), 0.1);
            }
        s.setBands (bands);

        s.reset();
        for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = 1e-4 * flat (random);
        const auto a = l;
        s.process (l.data(), r.data(), n, nullptr, nullptr, true);
        double d = 0;
        const int late = s.latency();
        for (int i = 0; i < n; ++i) d = std::max (d, std::abs (l[(size_t) i] - (i < late ? 0 : a[(size_t) (i - late)])));
        check ("spectral: quiet audio is only delayed, by the stated time", d, 1e-14);

        const int start = n / 2;
        for (const double attack : { 0.0, 50.0 })
        {
        bands[0].attack = attack;
        s.setBands (bands);
        s.reset();
        for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = i < start ? 0 : 0.1 * std::sin (2 * pi * 3000 * i / rate);
        s.process (l.data(), r.data(), n, nullptr, nullptr, true);
        double jump = 0, early = 0;
        for (int i = 0; i < start + late - 960; ++i) early = std::max (early, std::abs (l[(size_t) i]));
        for (int i = start + late; i < start + late + 4800; ++i) jump = std::max (jump, std::abs (l[(size_t) i]));
        std::printf ("     spectral: first 100 ms of a sudden tone peak at %+.1f dB, before it %.0f dB\n", 20 * std::log10 (jump / 0.1), 20 * std::log10 (early / 0.1 + 1e-9));
        if (attack == 0) check ("spectral: fastest attack catches a sudden tone from the start, dB", 20 * std::log10 (jump / 0.1), -4);
        else check ("spectral: medium attack is well under way at the start, dB", 20 * std::log10 (jump / 0.1), -2);
        check ("spectral: sound more than 20 ms ahead of it, dB", 20 * std::log10 (early / 0.1 + 1e-9), -30);
        }
        bands[0].attack = 50;

        Linear f;
        f.prepare (rate);
        auto still = bands;
        f.setBands (still);
        s.reset();
        fill();
        for (int i = 0; i < n; i += 256)
        {
            auto a2 = std::vector<double> (l.begin() + i, l.begin() + i + 256), b2 = a2;
            s.process (a2.data(), b2.data(), 256, nullptr, nullptr, false);
            f.process (&l[(size_t) i], &r[(size_t) i], 256, none, &s);
        }
        check ("spectral in linear phase: peak is cut, dB from -12", std::abs (level (l, 3000) - peak + 12), 3);
    }
    {
        Engine e;
        e.prepare (rate);
        Band b;
        b.on = b.external = true; b.range = -12; b.threshold = -40;
        e.setBand (0, b);
        std::vector<double> quiet (n), loud (n);
        for (int i = 0; i < n; ++i) { l[(size_t) i] = r[(size_t) i] = 0.5 * std::sin (2 * pi * 1000 * i / rate); loud[(size_t) i] = l[(size_t) i]; }
        const double before = level (l, 1000);
        auto a = l, c = r;
        e.process (a.data(), c.data(), n, quiet.data(), quiet.data());
        check ("sidechain: silent key leaves the band at rest, dB", std::abs (level (a, 1000) - before), 0.01);
        a = l; c = r;
        e.process (a.data(), c.data(), n, loud.data(), loud.data());
        check ("sidechain: loud key moves the band, dB from -12", std::abs (level (a, 1000) - before + 12), 2);
        b.ranged = true; b.low = 4000; b.high = 9000;
        e.setBand (0, b);
        a = l; c = r;
        e.process (a.data(), c.data(), n, loud.data(), loud.data());
        const double shut = level (a, 1000) - before;
        b.low = 500; b.high = 2000;
        e.setBand (0, b);
        a = l; c = r;
        e.process (a.data(), c.data(), n, loud.data(), loud.data());
        std::printf ("     sidechain range away from the key %.1f dB, around it %.1f dB\n", shut, level (a, 1000) - before);
        check ("sidechain: a range away from the key eases the band", -shut, 11);
        check ("sidechain: a range around the key moves it, dB from -12", std::abs (level (a, 1000) - before + 12), 2);
    }
    {
        const auto cut = [&] (bool crossed, bool middleLoud)
        {
            Spectral s;
            s.prepare (rate);
            std::array<Band, maxBands> one;
            auto& b = one[0];
            b.on = b.spectral = true; b.range = -12; b.threshold = -50; b.place = Place::side; b.crossed = crossed;
            s.setBands (one);
            for (int i = 0; i < n; ++i)
            {
                const double x = 0.5 * std::sin (2 * pi * 1000 * i / rate), m = middleLoud ? x : 0.0001 * x, d = middleLoud ? 0.0001 * x : x;
                l[(size_t) i] = m + d;
                r[(size_t) i] = m - d;
            }
            const auto sides = [&] { auto v = l; for (size_t i = 0; i < v.size(); ++i) v[i] = (l[i] - r[i]) / 2; return level (v, 1000); };
            const double before = sides();
            for (int i = 0; i + 256 <= n; i += 256) s.process (&l[(size_t) i], &r[(size_t) i], 256, nullptr, nullptr, true);
            return sides() - before;
        };
        check ("spectral: a loud middle turns the sides down, dB from -12", std::abs (cut (true, true) + 12), 1);
        check ("spectral: the sides themselves then do nothing, dB", std::abs (cut (true, false)), 0.05);
        check ("spectral: without crossing the sides move themselves, dB from -12", std::abs (cut (false, true)) + std::abs (cut (false, false) + 12), 1);
    }
    {
        double levels = 0, phases = 0, straight = 0;
        const auto tone = [&] (const std::vector<double>& v, double hz)
        {
            Complex sum = 0;
            for (int i = n / 2; i < n; ++i) sum += v[(size_t) i] * std::polar (0.5 - 0.5 * std::cos (4 * pi * (i - n / 2) / n), -2 * pi * hz * i / rate);
            return sum * (8.0 / n);
        };
        for (double hz : { 30.0, 60.0, 120.0, 240.0, 1000.0, 8000.0 })
        {
            const auto fillBoth = [&] { for (int i = 0; i < n; ++i) { const double x = std::sin (2 * pi * hz * i / rate); l[(size_t) i] = 0.4 * x; r[(size_t) i] = 0.1 * x; } };
            const auto part = [&] (double sign) { auto v = l; for (size_t i = 0; i < v.size(); ++i) v[i] = (l[i] + sign * r[i]) / 2; return tone (v, hz); };
            LowMono m;
            m.prepare (rate);
            fillBoth();
            for (int i = 0; i + 100 <= n; i += 100) m.process (&l[(size_t) i], &r[(size_t) i], 100, 120);
            levels = std::max ({ levels, std::abs (20 * std::log10 (std::abs (part (1)) / 0.25)), std::abs (20 * std::log10 (std::abs (part (-1)) / 0.15 / lowMonoGain (hz, 120))) });
            phases = std::max (phases, std::abs (std::arg (part (-1) / part (1))) * 180 / pi);
            Linear f;
            f.prepare (rate);
            f.choose (2);
            f.setLowMono (120);
            fillBoth();
            for (int i = 0; i + 256 <= n; i += 256) f.process (&l[(size_t) i], &r[(size_t) i], 256, none, nullptr);
            straight = std::max (straight, std::abs (20 * std::log10 (std::abs (part (1)) / 0.25)));
            if (hz >= 60) straight = std::max (straight, std::abs (20 * std::log10 (std::abs (part (-1)) / 0.15 / lowMonoGain (hz, 120))));
            straight = std::max (straight, std::abs (std::arg (part (-1) / part (1))) * 180 / pi / 10);
        }
        check ("low mono: middle keeps its level, sides fall as drawn, dB", levels, 0.05);
        check ("low mono: sides stay in phase with the middle, degrees", phases, 0.1);
        check ("low mono in linear phase: levels as drawn from 60 Hz, dB", straight, 0.1);
        LowMono off;
        off.prepare (rate);
        fill();
        const auto same = l;
        off.process (l.data(), r.data(), n, 0);
        check ("low mono: nothing happens when it is off", l == same ? 0 : 1, 0);
    }
    {
        std::array<Band, maxBands> some;
        some[0].on = true; some[0].shape = Shape::highShelf; some[0].frequency = 20; some[0].gain = 6;
        check ("auto gain undoes a broad boost, dB from -6", std::abs (20 * std::log10 (autoGain (some, rate)) + 6), 0.5);
    }

    // Speed

    const auto time = [&] (auto&& work)
    {
        double best = 1e9;
        for (int turn = 0; turn < 3; ++turn)
        {
            const auto t = std::chrono::steady_clock::now();
            work();
            best = std::min (best, 100 * std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count() * rate / n);
        }
        return best;
    };
    fill();
    {
        Spectral s;
        s.prepare (rate);
        s.setBands (bands);
        check ("spectral, percent of one core", time ([&] { for (int i = 0; i < n; i += 256) s.process (&l[(size_t) i], &r[(size_t) i], 256, nullptr, nullptr, true); }), 12);
        {
            Natural f;
            f.prepare (rate);
            auto many = bands;
            for (auto& b : many) b.on = true;
            f.setBands (many);
            double move = 0;
            check ("natural, 24 moving bands, percent of one core", time ([&] { for (int i = 0; i < n; i += 256) { move += 0.1; f.process (&l[(size_t) i], &r[(size_t) i], 256, [&] (int b) { return 6 * std::sin (move + b); }); } }), 40);
        }
        for (int resolution = 0; resolution < Linear::resolutions; ++resolution)
        {
            Linear f;
            f.prepare (rate);
            f.choose (resolution);
            for (auto& b : bands) b.on = true;
            f.setBands (bands);
            double move = 0, slow = 0;
            check ("linear, 24 moving bands, percent of one core", time ([&] {
                for (int i = 0; i < n; i += 256)
                {
                    move += 0.01;
                    const auto t = std::chrono::steady_clock::now();
                    f.process (&l[(size_t) i], &r[(size_t) i], 256, [&] (int b) { return std::sin (move + b); }, nullptr);
                    slow = std::max (slow, std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t).count());
                }
            }), 40);
            std::printf ("     slowest 256-sample block %.2f ms of 5.33\n", slow);
        }
    }
    return good ? 0 : 1;
}
