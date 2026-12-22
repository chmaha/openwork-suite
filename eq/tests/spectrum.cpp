#include "Engine.h"
#include "Linear.h"
#include "Natural.h"
#include <chrono>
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

    for (int resolution = 0; resolution < 3; ++resolution)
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
        for (int i = 1; i < centre; ++i) skew = std::max (skew, std::abs (l[(size_t) (centre - i)] - l[(size_t) (centre + i)]));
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

    // Spectral dynamics

    std::mt19937 random (4);
    std::uniform_real_distribution<double> flat (-1, 1);
    std::array<Band, maxBands> bands;
    bands[0].on = bands[0].spectral = true;
    bands[0].frequency = 3000; bands[0].q = 0.5; bands[0].range = -12; bands[0].threshold = -50;
    const auto fill = [&] { for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = 0.1 * std::sin (2 * pi * 3000 * i / rate) + 0.003 * flat (random); };
    const auto noise = [&] (const std::vector<double>& v, double from, double to) { double s = 0; int c = 0; for (double hz = from; hz < to; hz += 7.3, ++c) s += std::pow (10, level (v, hz) / 10); return 10 * std::log10 (s / c); };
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

        s.reset();
        for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = 1e-4 * flat (random);
        const auto a = l;
        s.process (l.data(), r.data(), n, nullptr, nullptr, true);
        double d = 0;
        const int late = s.latency();
        for (int i = 0; i < n; ++i) d = std::max (d, std::abs (l[(size_t) i] - (i < late ? 0 : a[(size_t) (i - late)])));
        check ("spectral: quiet audio is only delayed, by the stated time", d, 1e-14);

        s.reset();
        const int start = n / 2;
        for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = i < start ? 0 : 0.1 * std::sin (2 * pi * 3000 * i / rate);
        s.process (l.data(), r.data(), n, nullptr, nullptr, true);
        double jump = 0, early = 0;
        for (int i = 0; i < start + late - 960; ++i) early = std::max (early, std::abs (l[(size_t) i]));
        for (int i = start + late; i < start + late + 4800; ++i) jump = std::max (jump, std::abs (l[(size_t) i]));
        std::printf ("     spectral: first 100 ms of a sudden tone peak at %+.1f dB, before it %.0f dB\n", 20 * std::log10 (jump / 0.1), 20 * std::log10 (early / 0.1 + 1e-9));
        check ("spectral: a sudden tone is caught from the start, dB", 20 * std::log10 (jump / 0.1), -3);
        check ("spectral: sound more than 20 ms ahead of it, dB", 20 * std::log10 (early / 0.1 + 1e-9), -30);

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
    }
    {
        std::array<Band, maxBands> some;
        some[0].on = true; some[0].shape = Shape::highShelf; some[0].frequency = 20; some[0].gain = 6;
        check ("auto gain undoes a broad boost, dB from -6", std::abs (20 * std::log10 (autoGain (some, rate)) + 6), 0.5);
    }

    // Speed

    const auto time = [&] (auto&& work) { const auto t = std::chrono::steady_clock::now(); work(); return 100 * std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count() * rate / n; };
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
        for (int resolution = 0; resolution < 3; ++resolution)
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
