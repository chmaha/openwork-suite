#include "Compressor.h"
#include <chrono>
#include <complex>
#include <cstdio>
#include <functional>
#include <numbers>
#include <random>
#include <utility>

using namespace openwork::compressor;
using Sound = std::array<std::vector<double>, 2>;

double db (double x) { return 20 * std::log10 (std::abs (x) + 1e-15); }

double tone (const std::vector<double>& x, size_t from, size_t count, double hz, double rate)
{
    std::complex<double> sum = 0;
    double weight = 0;
    for (size_t i = 0; i < count; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2 * std::numbers::pi * (double) i / (double) count);
        sum += w * x[from + i] * std::polar (1.0, -2 * std::numbers::pi * hz * (double) (from + i) / rate);
        weight += w;
    }
    return 2 * std::abs (sum) / weight;
}

int main()
{
    bool good = true;
    const auto check = [&] (const char* name, double value, double limit) { const bool ok = value <= limit; good = good && ok; std::printf ("%-4s %-62s %.4g (limit %.4g)\n", ok ? "ok" : "FAIL", name, value, limit); };
    std::vector<double> down;
    const auto run = [&] (Sound x, const Settings& s, double rate = 48000, int channels = 2, int block = 256)
    {
        Compressor c;
        c.set (s);
        c.prepare (rate);
        down.assign (x[0].size(), 0);
        for (size_t i = 0; i < x[0].size(); i += (size_t) block)
        {
            double* p[] { x[0].data() + i, x[1].data() + i };
            const double* k[] { p[0], p[1] };
            c.process (p, k, channels, (int) std::min ((size_t) block, x[0].size() - i), [&] (int n, const Compressor::Seen& v) { down[i + (size_t) n] = v.down; });
        }
        return x;
    };
    const auto flat = [] (std::vector<std::pair<double, double>> parts, double rate = 48000, double hz = 0)
    {
        Sound s;
        for (auto [seconds, level] : parts)
            for (int i = 0, n = (int) (seconds * rate); i < n; ++i)
            {
                const double v = std::pow (10, level / 20) * (hz > 0 ? std::sin (2 * std::numbers::pi * hz * (double) s[0].size() / rate) : 1);
                s[0].push_back (v);
                s[1].push_back (v);
            }
        return s;
    };
    const auto plain = [] (double threshold, double ratio) { Settings s; s.threshold = threshold; s.ratio = ratio; s.knee = 0; s.attack = 1; s.release = 100; return s; };

    // Curve

    double worst = 0;
    for (double ratio : { 1.0, 2.0, 3.5, 10.0, 100.0 })
        for (double l : { -50.0, -31.0, -20.0, -10.0, 0.0 })
        {
            const auto y = run (flat ({ { 0.3, l } }), plain (-30, ratio));
            worst = std::max (worst, std::abs (db (y[0].back()) - (l - std::max (0.0, l + 30) * (1 - 1 / ratio))));
        }
    check ("steady levels follow threshold and ratio, dB", worst, 0.001);
    auto s = plain (-30, 4);
    s.knee = 12;
    run (flat ({ { 0.3, -30 } }), s);
    check ("knee is centred on the threshold, dB", std::abs (down.back() - 0.75 * 1.5), 0.001);
    s = plain (-30, 4);
    s.range = 10;
    run (flat ({ { 0.3, 0 } }), s);
    check ("range caps the reduction, dB", std::abs (down.back() - 10), 0.001);
    s.range = 60;
    s.autoGain = true;
    auto y = run (flat ({ { 0.3, -40 } }), s);
    check ("auto gain is a third of the full-scale reduction, dB", std::abs (db (y[0].back()) + 40 - 7.5), 0.001);

    // Timing

    worst = 0;
    for (double ms : { 0.1, 1.0, 10.0, 100.0 })
            for (int style : { 0, 3 })
            {
                s = plain (-20, 2);
                s.attack = ms;
                s.style = styles[(size_t) style].style;
                s.style.knee = 0;
                run (flat ({ { 0.2, -60 }, { 1, 0 } }), s);
                size_t i = 9600;
                while (i < down.size() && down[i] < 9) ++i;
                worst = std::max (worst, std::abs ((double) (i - 9600) / 48 - ms) / std::max (0.3, ms));
            }
    check ("attack reaches 90 % in the set time, error", worst, 0.12);
    s = plain (-20, 2);
    s.attack = 0.01;
    s.release = 200;
    run (flat ({ { 0.5, 0 }, { 1, -60 } }), s);
    size_t at = 24000;
    while (down[at] > 1) ++at;
    check ("release recovers 90 % in the set time, ms off", std::abs ((double) (at - 24000) / 48 - 200), 1);
    s.hold = 100;
    run (flat ({ { 0.5, 0 }, { 1, -60 } }), s);
    at = 24000;
    while (down[at] > 1) ++at;
    check ("hold waits before recovery, ms off", std::abs ((double) (at - 24000) / 48 - 300), 1);
    const auto recovery = [&] (double loud, bool automatic)
    {
        auto q = plain (-20, 4);
        q.autoRelease = automatic;
        run (flat ({ { 1, -60 }, { loud, 0 }, { 2, -60 } }), q);
        size_t i = (size_t) (48000 * (1 + loud));
        const double top = down[i - 1];
        while (down[i] > top / 10) ++i;
        return ((double) i / 48000 - 1 - loud) * 1000;
    };
    const double brief = recovery (0.01, true), sustained = recovery (1, true);
    std::printf ("     auto release at 100 ms: %.0f ms after a 10 ms hit, %.0f ms after a second\n", brief, sustained);
    check ("auto release recovers sooner after a short hit, ratio", brief / sustained, 0.6);

    // Lookahead and delay

    int wrong = 0;
    for (double look : { 0.0, 0.5, 3.0, 20.0 })
        for (int steps : { 0, 1, 2, 3 })
        {
            s = plain (-20, 4);
            s.look = look;
            s.oversample = steps;
            Compressor c;
            c.set (s);
            c.prepare (48000);
            const int late = c.latency();
            auto x = flat ({ { 0.2, -300 }, { 0.2, -40 } }, 48000, 500);
            y = run (x, s);
            double most = 0, dot = 0;
            int best = 0;
            for (int d = late - 6; d <= late + 6; ++d)
            {
                dot = 0;
                for (size_t i = 12000; i < 18000; ++i) if ((int) i - d < 19200) dot += y[0][i] * x[0][(size_t) ((int) i - d)];
                if (dot > most) { most = dot; best = d; }
            }
            wrong = std::max (wrong, std::abs (best - late));
        }
    check ("delay is what is reported, samples off", wrong, 0);
    check ("no delay without lookahead", Compressor::room (0), 0);
    s = plain (-20, 10);
    s.attack = 3;
    s.look = 5;
    y = run (flat ({ { 0.3, -60 }, { 0.3, 0 } }), s);
    double over = -1000;
    for (double v : y[0]) over = std::max (over, db (v));
    check ("lookahead catches the front of a jump, dB over", over + 18, 1.5);

    // Channels

    s = plain (-20, 4);
    s.link = 0;
    auto x = flat ({ { 0.5, -6 } }, 48000, 1000);
    for (auto& v : x[1]) v *= 0.05;
    y = run (x, s);
    check ("unlinked, the quiet side is untouched, dB", std::abs (db (tone (y[1], 14400, 9600, 1000, 48000) / tone (x[1], 14400, 9600, 1000, 48000))), 0.001);
    s.link = 1;
    y = run (x, s);
    check ("linked, both sides turn down alike, dB", std::abs (db (tone (y[1], 14400, 9600, 1000, 48000) / tone (x[1], 14400, 9600, 1000, 48000)) - db (tone (y[0], 14400, 9600, 1000, 48000) / tone (x[0], 14400, 9600, 1000, 48000))), 0.001);
    s.target = Target::mid;
    y = run (x, s);
    worst = 0;
    for (size_t i = 0; i < x[0].size(); ++i) worst = std::max (worst, std::abs ((y[0][i] - y[1][i]) - (x[0][i] - x[1][i])));
    check ("mid only leaves the sides alone", worst, 1e-12);
    s.makeup = 6;
    y = run (x, s);
    worst = 0;
    for (size_t i = 0; i < x[0].size(); ++i) worst = std::max (worst, std::abs ((y[0][i] - y[1][i]) - (x[0][i] - x[1][i])));
    check ("mid only: makeup leaves the sides alone too", worst, 1e-12);
    s.makeup = 0;
    auto wide = flat ({ { 0.5, -6 } }, 48000, 1000);
    for (auto& v : wide[1]) v = -v;
    run (wide, s);
    check ("mid only: loud sides do not trigger it, dB", *std::max_element (down.begin(), down.end()), 1e-9);
    s.target = Target::side;
    run (wide, s);
    check ("side only: loud sides do, dB from 10.5", std::abs (down.back() - 10.5), 0.1);

    // Sidechain

    const auto gainOf = [&] (const Sound& from, const Sound& to, bool side)
    {
        std::vector<double> p, q;
        for (size_t i = 0; i < from[0].size(); ++i) { p.push_back (from[0][i] + (side ? -1 : 1) * from[1][i]); q.push_back (to[0][i] + (side ? -1 : 1) * to[1][i]); }
        return db (tone (q, 14400, 9600, 1000, 48000) / tone (p, 14400, 9600, 1000, 48000));
    };
    auto both = flat ({ { 0.5, -6 } }, 48000, 1000);
    for (size_t i = 0; i < both[0].size(); ++i) { const double m = both[0][i], d = 0.1 * m; both[0][i] = m + d; both[1][i] = m - d; }
    s = plain (-20, 4);
    s.target = Target::midToSide;
    y = run (both, s);
    check ("mid turns down sides: mid untouched, dB", std::abs (gainOf (both, y, false)), 1e-9);
    check ("mid turns down sides: sides down by the mid's 10.5 dB", std::abs (gainOf (both, y, true) + 10.5), 0.15);
    s.target = Target::sideToMid;
    y = run (both, s);
    check ("quiet sides leave the mid alone, dB", std::abs (gainOf (both, y, false)), 1e-9);
    s.threshold = -40;
    y = run (both, s);
    check ("sides turn down mid: by the sides' 10.5 dB", std::abs (gainOf (both, y, false) + 10.5), 0.15);
    check ("sides turn down mid: sides untouched, dB", std::abs (gainOf (both, y, true)), 1e-9);
    s = plain (0, 4);
    s.target = Target::apart;
    s.widthThreshold = -32;
    for (double loudness : { 1.0, 0.1 })
    {
        auto z = both;
        for (auto& c : z) for (auto& v : c) v *= loudness;
        y = run (z, s);
        check ("apart: width 12 dB over its threshold takes 9 dB, at any level", std::abs (gainOf (z, y, true) + 9), 0.1);
        check ("apart: mid under its own threshold is untouched, dB", std::abs (gainOf (z, y, false)), 1e-9);
    }
    auto opposite = flat ({ { 0.5, -6 } }, 48000, 1000);
    for (auto& v : opposite[1]) v = -v;
    s = plain (-20, 4);
    s.difference = 0;
    run (opposite, s);
    check ("difference at zero ignores opposite sides, dB", *std::max_element (down.begin(), down.end()), 1e-9);
    s.difference = 1;
    run (opposite, s);
    check ("difference in full hears them, dB from 10.5", std::abs (down.back() - 10.5), 0.1);
    for (double hz : { 60.0, 4000.0 })
    {
        auto one = flat ({ { 0.5, -6 } }, 48000, hz);
        for (auto& v : one[1]) v *= 0.01;
        s = plain (-20, 4);
        s.link = 0;
        s.linkBelow = 500;
        for (int steps : { 0, 2 })
        {
            s.oversample = steps;
            y = run (one, s);
            const double g = db (tone (y[1], 14400, 9600, hz, 48000) / tone (one[1], 14400, 9600, hz, 48000));
            const double loudSide = db (tone (y[0], 14400, 9600, hz, 48000) / tone (one[0], 14400, 9600, hz, 48000));
            if (hz < 100) check ("link below: bass in one side turns both down alike, dB apart", g > -9 ? 99 : std::abs (g - loudSide), 0.1);
            else check ("link below: treble in one side leaves the other, dB", std::abs (g), 0.001);
        }
    }
    worst = 0;
    for (auto [shape, order, hz, amount] : { std::tuple { openwork::eq::Shape::lowCut, 0.5, 4000.0, 0.0 }, { openwork::eq::Shape::lowCut, 4.0, 2000.0, 0.0 }, { openwork::eq::Shape::bell, 2.0, 1000.0, 12.0 }, { openwork::eq::Shape::highShelf, 2.0, 500.0, -9.0 } })
    {
        s = plain (-50, 100);
        auto& b = s.bands[2];
        b.on = true;
        b.shape = shape;
        b.order = order;
        b.frequency = hz;
        b.gain = amount;
        const double expected = 10 * std::log10 (openwork::eq::digitalPower (openwork::eq::design (shape, order, hz, amount, b.q, 48000), 2 * std::numbers::pi * 1000 / 48000));
        run (flat ({ { 0.5, -20 } }, 48000, 1000), s);
        worst = std::max (worst, std::abs (down.back() / 0.99 - (30 + expected)));
    }
    check ("sidechain bands change what is heard by their own curve, dB", worst, 0.1);
    s = plain (-20, 4);
    s.bands[0].on = true;
    s.bands[0].shape = openwork::eq::Shape::highShelf;
    s.bands[0].frequency = 100;
    s.bands[0].gain = -30;
    s.bands[0].place = openwork::eq::Place::side;
    run (opposite, s);
    check ("a band on the sides only changes the sides, dB", down.back(), 0.01);
    run (flat ({ { 0.5, -6 } }, 48000, 1000), s);
    check ("and leaves the middle, dB from 10.5", std::abs (down.back() - 10.5), 0.1);

    // Level following

    std::mt19937 random (7);
    std::normal_distribution<double> noise (0, 0.1);
    Sound pop;
    for (int i = 0; i < 48000 * 5; ++i) { const double v = noise (random) * (0.3 + std::exp (-(i % 24000) / 4000.0)); pop[0].push_back (v); pop[1].push_back (v); }
    const auto mean = [&] (double scale) { auto z = pop; for (auto& c : z) for (auto& v : c) v *= scale; run (z, s); double t = 0; for (size_t i = 96000; i < down.size(); ++i) t += down[i]; return t / (double) (down.size() - 96000); };
    s = plain (-24, 4);
    s.follow = true;
    const double loud = mean (1), soft = mean (0.05);
    std::printf ("     following threshold: %.2f dB down at normal level, %.2f dB when 26 dB quieter\n", loud, soft);
    check ("a following threshold ignores the level, dB", std::abs (loud - soft), 0.05);

    // Mixing

    s = plain (-20, 4);
    s.mix = 0;
    y = run (pop, s);
    worst = 0;
    for (size_t i = 0; i < y[0].size(); ++i) worst = std::max (worst, std::abs (y[0][i] - pop[0][i]));
    check ("mix at zero is the input", worst, 1e-12);
    s.mix = 1;
    y = run (pop, s);
    s.removed = true;
    const auto z = run (pop, s);
    worst = 0;
    for (size_t i = 0; i < y[0].size(); ++i) worst = std::max (worst, std::abs (y[0][i] + z[0][i] - pop[0][i]));
    check ("output plus removed is the input", worst, 1e-12);

    // Every style

    for (const auto& n : styles)
    {
        s = plain (-24, 4);
        s.style = n.style;
        s.attack = 10;
        y = run (pop, s);
        double top = 0, energy = 0;
        bool sound = true;
        for (double v : y[0]) { sound = sound && std::isfinite (v); top = std::max (top, std::abs (v)); energy += v * v; }
        double low = 1e9, high = -1e9;
        for (double d : down) { low = std::min (low, d); high = std::max (high, d); }
        std::printf ("     %-8s from %6.1f to %5.1f dB down, output peak %.2f\n", n.name, low, high, top);
        check (n.name, sound && energy > 0 ? 0 : 1, 0);
    }

    // Colour

    for (int kind : { 1, 2, 3 })
        for (double hz : { 100.0, 1000.0, 5000.0 })
        {
            s = plain (0, 1);
            s.colour = kind;
            s.oversample = 2;
            y = run (flat ({ { 0.6, -10 } }, 48000, hz), s);
            const double f = tone (y[0], 9600, 19200, hz, 48000);
            std::printf ("     %-6s %5.0f Hz  level %6.2f  2nd %6.1f  3rd %6.1f\n", openwork::Tone::names[(size_t) kind], hz, db (f) + 10, db (tone (y[0], 9600, 19200, 2 * hz, 48000) / f), db (tone (y[0], 9600, 19200, 3 * hz, 48000) / f));
            check ("colour keeps the level, dB", std::abs (db (f) + 10), 1);
        }
    for (int steps : { 0, 2 })
    {
        s = plain (-24, 4);
        s.attack = 0.1;
        s.release = 10;
        s.oversample = steps;
        y = run (flat ({ { 0.6, -6 } }, 48000, 5000), s);
        const double f = tone (y[0], 9600, 19200, 5000, 48000);
        double folded = 0;
        for (double q : { 2000.0, 8000.0, 13000.0, 18000.0, 23000.0 }) folded = std::max (folded, tone (y[0], 9600, 19200, q, 48000) / f);
        std::printf ("     fast settings on 5 kHz, %dx: folded %.1f dB\n", 1 << steps, db (folded));
        if (steps > 0) check ("oversampling keeps folded distortion down, dB", db (folded), -60);
    }

    // Speed

    for (int steps : { 0, 2 })
    {
        s = plain (-24, 4);
        s.oversample = steps;
        s.style = styles[4].style;
        const auto began = std::chrono::steady_clock::now();
        run (pop, s);
        const double load = std::chrono::duration<double> (std::chrono::steady_clock::now() - began).count() / 5 * 100;
        std::printf ("     %dx uses %.2f %% of one core\n", 1 << steps, load);
        check ("runs fast enough, percent", load, steps == 0 ? 3 : 12);
    }
    return good ? 0 : 1;
}
