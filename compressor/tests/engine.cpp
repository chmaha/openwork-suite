#include "Compressor.h"
#include "Suggest.h"
#include <chrono>
#include <complex>
#include <cstdio>
#include <functional>
#include <numbers>
#include <random>
#include <string_view>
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
            worst = std::max (worst, std::abs (db (y[0].back()) - (l - std::max (0.0, l + 30) * (ratio >= 100 ? 1 : 1 - 1 / ratio))));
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
            for (Law law : { Law::plain, Law::punch })
            {
                s = plain (-20, 2);
                s.attack = ms;
                s.style.law = law;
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
        for (int steps : { 0, 1, 2, 3, 4, 5 })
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

    Sound pop0;
    {
        std::mt19937 chance (3);
        std::normal_distribution<double> hiss (0, 0.1);
        for (int i = 0; i < 48000; ++i) { const double v = hiss (chance); pop0[0].push_back (v); pop0[1].push_back (v); }
    }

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
    for (auto way : { Target::mid, Target::side, Target::midToSide, Target::sideToMid })
    {
        s = plain (-40, 4);
        s.target = way;
        double off = 0;
        for (double u : { 0.0, 0.25, 0.5, 0.75, 1.0 })
        {
            s.only = u;
            const double middle = std::abs (tone (both[0], 14400, 9600, 1000, 48000) + tone (both[1], 14400, 9600, 1000, 48000)) / 2, sides = middle / 10;
            const double loud = hearsMid (way) ? middle + (1 - u) * sides : sides + (1 - u) * middle, taken = 0.75 * (db (loud) + 40), rest = db (std::pow (10, -taken / 20) * (1 - u) + u);
            y = run (both, s);
            off = std::max ({ off, std::abs (gainOf (both, y, movesSide (way)) + taken), std::abs (gainOf (both, y, ! movesSide (way)) - rest) });
        }
        check ("only that part: both gains follow the measured law, dB", off, 0.15);
    }
    {
        const auto left = [&] (double length, bool lingers, double after, double build = 200)
        {
            auto z = flat ({ { length, -6 }, { 1.5, -60 } }, 48000, 1000);
            auto q = plain (-26, 4);
            q.release = 50;
            q.linger = lingers;
            q.build = build;
            q.letGo = 1000;
            run (z, q);
            return down[(size_t) ((length + after) * 48000)];
        };
        const double full = left (2, true, -0.01);
        check ("lingering: after a long part, a tenth is left at the set time, dB", std::abs (left (2, true, 1) - full / 10), 0.1);
        check ("  half way it is a third, dB", std::abs (left (2, true, 0.5) - full / std::sqrt (10)), 0.3);
        check ("  a short hit still lets go quickly, dB", left (0.01, true, 0.15, 500), 0.05 * full);
        check ("  without it, everything lets go quickly, dB", left (2, false, 0.15), 0.02 * full);
    }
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
        worst = std::max (worst, std::abs (down.back() - (30 + expected)));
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

    // Styles that listen to their own output, two speeds, three parts

    const auto named = [] (const char* name) { for (const auto& n : styles) if (std::string_view (n.name) == name) return n.style; return Style {}; };
    worst = 0;
    for (const char* name : { "Classic", "Valve" })
        for (double ratio : { 2.0, 4.0, 20.0 })
            for (double l : { -40.0, -20.0, -10.0, 0.0 })
            {
                s = plain (-30, ratio);
                s.style = named (name);
                run (flat ({ { name[0] == 'C' ? 12.0 : 1.2, l } }), s);
                worst = std::max (worst, std::abs (down.back() - target (s, l, -30)));
            }
    check ("feedback styles settle on their curve, dB", worst, 0.05);
    s = plain (-30, 4);
    s.style = named ("Two-speed");
    s.release = 50;
    s.steady = 1000;
    const auto left = [&] (double seconds)
    {
        run (flat ({ { 0.5, -60 }, { seconds, -6 }, { 1, -60 } }, 48000, 1000), s);
        const size_t end = (size_t) (48000 * (0.5 + seconds));
        return std::pair { down[end - 1], down[end + 9600] };
    };
    const auto [hit, afterHit] = left (0.004);
    const auto [stay, afterStay] = left (1.5);
    std::printf ("     two-speed: %.1f dB on a 4 ms hit, %.1f left after 200 ms. %.1f dB on a long tone, %.1f left\n", hit, afterHit, stay, afterStay);
    check ("two-speed: a short hit is mostly forgotten after 200 ms, part left", afterHit / hit, 0.25);
    check ("two-speed: a long tone is not, part gone", 1 - afterStay / stay, 0.5);
    s = plain (0, 1);
    s.style = named ("Three-band");
    worst = 0;
    for (double hz : { 40.0, 150.0, 600.0, 2500.0, 12000.0 })
    {
        const auto z = flat ({ { 0.5, -10 } }, 48000, hz);
        y = run (z, s);
        worst = std::max (worst, std::abs (db (tone (y[0], 14400, 9600, hz, 48000) / tone (z[0], 14400, 9600, hz, 48000))));
    }
    check ("three-band: at rest the parts add up flat, dB", worst, 0.05);
    s = plain (-30, 4);
    s.style = named ("Three-band");
    auto low = flat ({ { 1, -6 } }, 48000, 60), treble = flat ({ { 1, -30 } }, 48000, 12000);
    for (size_t i = 0; i < low[0].size(); ++i) for (size_t c = 0; c < 2; ++c) low[c][i] += treble[c][i];
    const auto alone = run (treble, s);
    y = run (low, s);
    const double bassDown = db (tone (y[0], 24000, 19200, 60, 48000) / tone (low[0], 24000, 19200, 60, 48000)), topDown = db (tone (y[0], 24000, 19200, 12000, 48000) / tone (low[0], 24000, 19200, 12000, 48000));
    const double topAlone = db (tone (alone[0], 24000, 19200, 12000, 48000) / tone (treble[0], 24000, 19200, 12000, 48000));
    std::printf ("     three-band: loud bass %.1f dB, treble %.2f dB, without the bass %.2f dB\n", bassDown, topDown, topAlone);
    check ("three-band: loud bass goes down", bassDown, -11);
    check ("three-band: loud bass leaves the treble alone, dB", std::abs (topDown - topAlone), 0.1);

    // Styles with a law of their own

    worst = 0;
    for (const char* name : { "Clean", "Punch", "Glue", "Opto", "Master", "Pump" })
        for (double l : { -40.0, -20.0, -10.0, 0.0 })
        {
            s = plain (-30, 4);
            s.style = named (name);
            run (flat ({ { 2, l } }), s);
            worst = std::max (worst, std::abs (down.back() - target (s, l, -30)));
        }
    check ("each settles on the curve, dB", worst, 0.03);
    const auto after = [&] (const char* name, double seconds, double wait, double release = 100)
    {
        s = plain (-24, 4);
        s.attack = 10;
        s.release = release;
        s.style = named (name);
        run (flat ({ { 0.1, -40 }, { seconds, -8 }, { 2, -40 } }), s);
        const size_t end = (size_t) std::lround (48000 * (0.1 + seconds));
        return std::pair { down[end - 1], down[end + (size_t) (48 * wait)] };
    };
    const auto part = [&] (const char* name, double seconds, double wait) { const auto [a, b] = after (name, seconds, wait); return b / a; };
    check ("Clean lets go later after a long part than after a hit", part ("Clean", 1, 100) > part ("Clean", 0.02, 100) * 1.5 ? 0 : 1, 0);
    check ("Punch does not care how long the part was", std::abs (part ("Punch", 1, 100) - part ("Punch", 0.05, 100)), 0.002);
    check ("Glue keeps gripping after a 5 ms hit has ended", part ("Glue", 0.005, 2) > 1.05 ? 0 : 1, 0);
    check ("Opto lets go slower the more it holds", part ("Opto", 1, 60) / part ("Opto", 1, 30) < part ("Opto", 1, 30) ? 0 : 1, 0);
    check ("Master stays put for 16 ms after a long part, part lost", 1 - part ("Master", 1, 6), 0.001);
    check ("and falls at once after a hit", part ("Master", 0.005, 16) < 0.9 ? 0 : 1, 0);
    check ("Pump reaches zero, dB left after 150 ms", after ("Pump", 1, 150).second, 1e-9);
    double wild = 0;
    for (int steps : { 0, 2 })
    {
        const auto beyond = [&] (const Style& style, double attack, double release, double inertia)
        {
            s = plain (-50, 100);
            s.attack = attack;
            s.release = release;
            s.inertia = inertia;
            s.oversample = steps;
            s.style = style;
            run (flat ({ { 0.1, 0 }, { 0.05, -90 }, { 0.1, -3 } }), s);
            double most = 0;
            for (double d : down) most = std::max (most, std::isfinite (d) ? std::max (-d, d - 50) : 1e9);
            return most;
        };
        const double edge = beyond ({}, 0.005, 10, 0);
        std::printf ("     a jump to full scale goes %.3f dB beyond the curve in the plain compressor at step %d\n", edge, steps);
        for (const char* name : { "Clean", "Punch", "Glue", "Opto", "Master", "Pump" })
            for (double attack : { 0.005, 250.0 })
                for (double release : { 10.0, 2500.0 })
                    for (double inertia : { -1.0, 0.0, 1.0 }) wild = std::max (wild, beyond (named (name), attack, release, inertia) - edge);
    }
    check ("no knob position takes them further, dB", wild, 0.01);

    // Stillness

    const auto rest = [&] (const char* name, double f1, double f2)
    {
        Sound z;
        for (int i = 0; i < 48000 * 3; ++i) { const double w = 2 * std::numbers::pi * i / 48000, v = 0.4 * std::sin (w * f1) + 0.1 * std::sin (w * f2); z[0].push_back (v); z[1].push_back (v); }
        s = plain (-24, 4);
        s.attack = 0.005;
        s.release = 10;
        s.style = named (name);
        y = run (z, s);
        double low2 = 1e9, high2 = -1e9;
        for (size_t i = 96000; i < down.size(); ++i) { low2 = std::min (low2, down[i]); high2 = std::max (high2, down[i]); }
        return high2 - low2;
    };
    for (const char* name : { "Clean", "Smooth", "Glue", "Valve", "Master" })
        std::printf ("     %-8s moves %.4f dB on 50 + 3000 Hz, %.4f on 37 + 3011\n", name, rest (name, 50, 3000), rest (name, 37, 3011));
    check ("Master holds still on two tones at the fastest settings, dB", std::max (rest ("Master", 50, 3000), rest ("Master", 37, 3011)), 0.1);

    // Timing helpers

    s = plain (-20, 4);
    s.pauses = true;
    run (flat ({ { 2, -6 }, { 1, -80 } }, 48000, 1000), s);
    const double kept = down.back() / down[95000];
    s.pauses = false;
    run (flat ({ { 2, -6 }, { 1, -80 } }, 48000, 1000), s);
    check ("hold in pauses keeps the reduction, part lost", 1 - kept, 0.25);
    check ("without it the reduction is gone, dB", down.back(), 0.01);
    const auto grip = [&] (bool automatic, bool spiky)
    {
        s = plain (-20, 4);
        s.attack = 30;
        s.autoAttack = automatic;
        Sound z;
        for (int i = 0; i < 96000; ++i) { const double v = spiky ? (i % 12000 < 480 ? std::sin (i * 0.4) * (i > 48000 ? 0.9 : 0.05) : 0) : std::sin (i * 0.4) * (i > 48000 ? 0.9 : 0.05); z[0].push_back (v); z[1].push_back (v); }
        run (z, s);
        return down[48000 + 470];
    };
    std::printf ("     10 ms into a hit: %.1f dB fixed, %.1f auto\n", grip (false, true), grip (true, true));
    check ("auto attack grips short hits sooner", grip (true, true) > grip (false, true) * 1.2 ? 0 : 1, 0);
    const auto recovered = [&] (double inertia, double loud) { s = plain (-30, 100); s.inertia = inertia; run (flat ({ { 0.5, loud }, { 0.5, -60 } }), s); return down[24000 + 3600] / down[23999]; };
    check ("inertia: deep reductions let go sooner, small ones later", recovered (1, -10) < recovered (0, -10) && recovered (1, -28) > recovered (0, -28) ? 0 : 1, 0);

    const auto early = [&] (int shape) { s = plain (-20, 4); s.attack = 30; s.attackShape = shape; run (flat ({ { 0.5, -60 }, { 0.5, -6 } }), s); return down[24000 + 144] / down.back(); };
    check ("rounded attack lets more of the first 3 ms through", early (2) < early (1) * 0.6 && std::abs (early (0) - early (1)) < 1e-9 ? 0 : 1, 0);

    worst = 0;
    for (const auto& n : styles)
        for (bool automatic : { false, true })
        {
            s = plain (-30, 4);
            s.style = n.style;
            s.release = 150;
            s.autoRelease = automatic;
            if (n.style.lift > 0) continue;
            Compressor one;
            one.set (s);
            one.prepare (48000);
            double foretold = 0, full = 0, took = 0;
            const auto feed = [&] (double level, int blocks, bool watch)
            {
                for (int b = 0; b < blocks; ++b)
                {
                    std::array<double, 64> l, r;
                    for (int i = 0; i < 64; ++i) l[(size_t) i] = r[(size_t) i] = level * std::sin ((b * 64 + i) * 0.1308997);
                    double* a[] { l.data(), r.data() };
                    const double* k[] { l.data(), r.data() };
                    double last = 0;
                    one.process (a, k, 2, 64, [&] (int, const Compressor::Seen& seen) { last = seen.down; });
                    if (! watch) full = last;
                    else if (last > 0.1 * full) took = (b + 1) * 64 / 48.0;
                }
            };
            feed (0.5, 750, false);
            foretold = one.recovery();
            feed (0, 6000, true);
            std::printf ("     %-10s lets go in %.0f ms, foretold %.0f\n", n.name, took, foretold);
            worst = std::max (worst, std::abs (took / foretold - 1));
        }
    check ("the shown recovery time is what happens, part off", worst, 0.1);
    s = plain (-30, 4);
    s.input = 2;
    s.output = -3;
    s.makeup = 5;
    s.mix = 0.6;
    s.dry = -10;
    const auto gentle = flat ({ { 1, -20 } }, 48000, 1000);
    y = run (gentle, s);
    check ("the shown total is what happens, dB", std::abs (db (tone (y[0], 24000, 19200, 1000, 48000) / tone (gentle[0], 24000, 19200, 1000, 48000)) - total (s, down.back())), 0.05);

    // Levels

    s = plain (0, 1);
    s.mix = 0;
    s.dry = -6;
    y = run (pop0, s);
    worst = 0;
    for (size_t i = 0; i < y[0].size(); ++i) worst = std::max (worst, std::abs (y[0][i] - pop0[0][i] * (1 + std::pow (10, -0.3))));
    check ("dry comes on top", worst, 1e-9);
    s = plain (0, 1);
    s.inputBalance = -0.5;
    s.outputBalance = 1;
    y = run (pop0, s);
    check ("balance turns the far side down only", std::max (std::abs (y[0][30000]), std::abs (y[1][30000] - 0.5 * pop0[1][30000])), 1e-9);
    s = plain (0, 1);
    s.wetBalance = -1;
    y = run (opposite, s);
    check ("compressed sound balanced to the middle drops the sides", std::abs (y[0][20000]), 1e-9);
    s = plain (-40, 100);
    s.knee = 12;
    s.range = 10;
    double bend = 0;
    for (double l = -40; l < 0; l += 0.01) bend = std::max (bend, std::abs (target (s, l + 0.02, -40) - 2 * target (s, l + 0.01, -40) + target (s, l, -40)));
    check ("range ends without a corner, and at its value", std::max (bend * 1000, std::abs (target (s, 0, -40) - 10)), 0.1);

    // Relief

    for (int kind : { 1, 2, 3 })
    {
        s = plain (-30, 100);
        s.relief = kind;
        s.reliefHz = kind == 1 ? 150 : kind == 2 ? 1000 : 2000;
        s.reliefShare = 0.5;
        s.release = 1000;
        const double inside = kind == 1 ? 20 : kind == 2 ? 1000 : 16000, outside = kind == 1 ? 6000 : 50;
        const auto change = [&] (double hz) { const auto z = flat ({ { 1, -18 } }, 48000, hz); y = run (z, s); return db (tone (y[0], 24000, 19200, hz, 48000) / tone (z[0], 24000, 19200, hz, 48000)); };
        const double in = change (inside), whole = down.back(), out = change (outside);
        std::printf ("     relief %d: %.2f dB inside, %.2f outside\n", kind, in, out);
        check ("relief halves the reduction there and nowhere else", std::max (std::abs (in + whole / 2), std::abs (out + 12)), 0.35);
    }

    // By frequency

    {
        Sound two;
        for (int i = 0; i < 96000; ++i)
            for (auto& c : two) c.push_back (0.5 * std::sin (2 * std::numbers::pi * 100 * i / 48000.0) + 0.003 * std::sin (2 * std::numbers::pi * 6000 * i / 48000.0));
        const auto change = [&] (const Settings& how, double hz, size_t side = 0) { const auto z = run (two, how); return db (tone (z[side], 60000, 24000, hz, 48000) / tone (two[side], 60000, 24000, hz, 48000)); };
        s = plain (-26, 4);
        s.release = 300;
        const double low = change (s, 100), high = change (s, 6000);
        s.places = 1;
        const double lowNow = change (s, 100), highNow = change (s, 6000);
        s.places = 0.5;
        const double halfway = change (s, 6000);
        std::printf ("     a loud 100 Hz and a quiet 6 kHz tone: %.1f and %.1f dB as before, %.1f and %.1f by frequency\n", low, high, lowNow, highNow);
        check ("the loud tone is still turned down as much, dB", std::abs (lowNow - low), 0.5);
        check ("the quiet one far away is left nearly alone, dB", highNow > high ? -highNow / -high : 1, 0.35);
        check ("half way lies in between", halfway > high && halfway < highNow ? 0 : 1, 0);
        s.places = 1;
        s.relief = 1;
        s.reliefHz = 400;
        s.reliefShare = 0.5;
        check ("sparing the lows halves it there, dB", std::abs (change (s, 100) - lowNow / 2), 0.6);
        s.relief = 0;

        std::normal_distribution<double> hiss (0, 0.1);
        std::mt19937 dice (3);
        Sound wild;
        for (int i = 0; i < 24000; ++i) { const double v = hiss (dice) * (i / 3000 % 2 ? 1.5 : 0.2); wild[0].push_back (v); wild[1].push_back (0.7 * v + 0.05 * hiss (dice)); }
        double most = 0;
        for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
            for (auto t : { Target::stereo, Target::mid, Target::apart })
                for (int channels : { 1, 2 })
                {
                    auto same = plain (-24, 4);
                    same.places = 1e-12;
                    same.target = t;
                    same.oversample = rate < 50000 ? 2 : 0;
                    Compressor c;
                    c.set (same);
                    c.prepare (rate);
                    const auto wait = (size_t) (c.latency() - c.latency (same.oversample) + c.places()->latency());
                    auto late = wild;
                    for (auto& v : late) { v.insert (v.begin(), wait, 0.0); v.resize (wild[0].size()); }
                    const auto a = run (wild, same, rate, channels, 173);
                    same.places = 0;
                    const auto b = run (late, same, rate, channels, 173);
                    for (size_t k = 0; k < (size_t) channels; ++k)
                        for (size_t i = 0; i < a[k].size(); ++i) most = std::max (most, std::abs (a[k][i] - b[k][i]));
                }
        check ("the parts add up to the sound, only later", most, 1e-9);
        for (auto t : { Target::stereo, Target::apart })
        {
            s.target = t;
            s.threshold = 0;
            s.widthThreshold = 100;
            const auto quiet = run (wild, s);
            double off = 0;
            for (size_t i = 2048; i < quiet[0].size(); ++i) off = std::max (off, std::abs (quiet[0][i] - wild[0][i - 2048]));
            check ("nothing over the threshold, nothing changed", off, 1e-9);
        }
        s = plain (-24, 4);
        s.places = 1;
        s.style = styles[4].style;
        s.oversample = 0;
        const auto began = std::chrono::steady_clock::now();
        run (two, s);
        const double load = std::chrono::duration<double> (std::chrono::steady_clock::now() - began).count() / 2 * 100;
        std::printf ("     by frequency uses %.1f %% of one core\n", load);
        check ("by frequency runs fast enough, percent", load, 12);
    }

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

    // Riding the level and suggesting settings

    {
        const int part = 48000 * 6;
        Sound steps;
        for (auto& c : steps)
            for (int k = 0; k < 6; ++k)
                for (int i = 0; i < part; ++i) c.push_back (std::pow (10, (k % 2 ? -30.0 : -24.0) / 20) * std::sin (2 * std::numbers::pi * 440 * i / 48000));
        s = plain (0, 1);
        s.ride = true;
        s.rideMost = 6;
        const auto level = [&] (const Sound& y, int k) { return db (tone (y[0], (size_t) (part * (k + 1) - 9600), 9600, 440, 48000)); };
        auto y = run (steps, s);
        const double apart = level (y, 4) - level (y, 5);
        std::printf ("     6 dB apart before riding, %.2f dB after\n", apart);
        check ("riding evens out the level", apart, 3);
        check ("but keeps the order", -apart, 0);
        s.rideMost = 1;
        y = run (steps, s);
        check ("riding stays within its limit, dB", std::max (std::abs (level (y, 4) + 24), std::abs (level (y, 5) + 30)), 1.001);
        s.ride = false;
        y = run (steps, s);
        double off = 0;
        for (size_t i = 0; i < y[0].size(); ++i) off = std::max (off, std::abs (y[0][i] - steps[0][i]));
        check ("riding switched off changes nothing", off, 1e-12);

        std::mt19937 dice (4);
        std::normal_distribution<double> bell (0, 1);
        std::vector<float> song;
        for (int i = 0; i < 48000 * 20; ++i)
        {
            const double beat = std::exp (-(double) (i % 24000) / 5000), v = 0.05 * bell (dice) + 0.5 * beat * std::sin (i * 0.01);
            for (int c = 0; c < 2; ++c) song.push_back ((float) v);
        }
        const std::atomic<int> turn { 1 };
        const double spiky = crest (song, 48000);
        Proposal earlier;
        double worst = 0, order = 0;
        for (double way : { 0.0, 0.5, 1.0 })
            for (double amount : { 2.0, 6.0 })
            {
                Wish w;
                w.way = way;
                w.amount = amount;
                s = plain (0, 1);
                const auto began = std::chrono::steady_clock::now();
                const auto p = suggest (song, 48000, s, w, spiky, true, turn, 1);
                std::printf ("     %.0f dB, way %.1f: threshold %.1f, %.1f:1, attack %.1f, release %.0f, takes off %.2f dB, busy %.0f %%, %.2f s\n", amount, way, p.threshold, p.ratio, p.attack, p.release, p.reached, p.busy * 100, std::chrono::duration<double> (std::chrono::steady_clock::now() - began).count());
                worst = std::max (worst, std::abs (p.reached - amount));
                if (amount == 6) order = std::max (order, p.threshold - earlier.threshold);
                float sum = 0;
                for (float v : p.before) sum += v;
                worst = std::max (worst, std::abs (sum - 1.0) * 10);
                earlier = p;
            }
        check ("the proposal takes off what was asked for, dB", worst, 0.15);
        check ("asking for more lowers the threshold", order, 0);
        const auto p = suggest (song, 48000, s, {}, spiky, true, turn, 2);
        check ("a newer wish stops the older one", p.ready ? 1 : 0, 0);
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
