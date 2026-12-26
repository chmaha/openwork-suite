#include "Gate.h"
#include "Pick.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <numbers>
#include <random>
#include <tuple>

using namespace openwork::gate;
using Sound = std::array<std::vector<double>, 2>;

static double db (double x) { return 20 * std::log10 (std::abs (x) + 1e-15); }

int main()
{
    bool good = true;
    const auto check = [&] (const char* name, double value, double limit) { const bool ok = value <= limit; good = good && ok; std::printf ("%-4s %-62s %.4g (limit %.4g)\n", ok ? "ok" : "FAIL", name, value, limit); };
    std::vector<double> down;
    int late = 0;
    const auto run = [&] (Sound x, const Settings& s, double rate = 48000, const Sound* side = nullptr)
    {
        Gate g;
        g.set (s);
        g.prepare (rate);
        late = g.latency();
        down.clear();
        for (size_t i = 0; i < x[0].size(); ++i)
        {
            double io[2] { x[0][i], x[1][i] };
            const double key[2] { side ? (*side)[0][i] : io[0], side ? (*side)[1][i] : io[1] };
            down.push_back (g.next (io, key, 2).down);
            x[0][i] = io[0];
            x[1][i] = io[1];
        }
        return x;
    };
    const auto tone = [] (std::vector<std::tuple<double, double, double>> parts, double rate = 48000)
    {
        Sound s;
        for (auto [seconds, hz, level] : parts)
            for (int i = 0, n = (int) (seconds * rate); i < n; ++i)
            {
                const double v = std::pow (10, level / 20) * std::sin (2 * std::numbers::pi * hz * i / rate);
                s[0].push_back (v);
                s[1].push_back (v);
            }
        return s;
    };
    const auto size = [] (const std::vector<double>& x, size_t from, size_t to) { double t = 0; for (size_t i = from; i < to; ++i) t += x[i] * x[i]; return std::sqrt (t / (double) (to - from)); };
    const auto at = [&] (double ms, double rate = 48000) { return down[(size_t) (ms * rate / 1000)]; };

    // Levels

    Settings s;
    s.ratio = 2.75;
    s.hold = 0;
    s.release = 10;
    double worst = 0;
    for (int style = 0; style < 4; ++style)
        for (double level : { -60.0, -50.0, -40.0 })
        {
            s.style = style;
            run (tone ({ { 1.0, 1000, level } }), s);
            worst = std::max (worst, std::abs (down.back() + curve (s, level, false)));
        }
    check ("closed styles settle on their curve, dB off", worst, 0.8);
    s.style = 0;
    s.range = 12;
    run (tone ({ { 1.0, 1000, -70 } }), s);
    check ("range limits the change", std::abs (down.back() - 12), 0.01);
    s.range = 100;
    s.ratio = 100;
    s.release = 60;
    run (tone ({ { 0.3, 1000, -10 }, { 0.4, 1000, -35 }, { 0.6, 1000, -40 } }), s);
    check ("between the two levels an open gate stays open", std::abs (at (690)), 1e-9);
    check ("below both it closes fully", std::abs (down.back() - 100), 0.5);
    run (tone ({ { 0.5, 1000, -35 } }), s);
    check ("between the two levels a closed gate stays closed", -down.back(), -50);

    // Time

    Sound x;
    s = {};
    s.ratio = 2.75;
    s.attack = 100;
    run (tone ({ { 0.3, 1000, -60 }, { 0.6, 1000, -10 } }), s);
    const double from = at (299), lead = 7.9, wanted = lead - (lead + from) * std::exp (-50 / 43.43);
    check ("attack follows the published one-pole curve, dB off", std::abs (-at (350) - wanted), 0.6);
    s = {};
    s.hold = 0;
    run (tone ({ { 0.3, 4000, -10 }, { 0.7, 4000, -60 } }), s);
    const auto closing = [&] { int i = 300 * 48; while (i < (int) down.size() && down[(size_t) i] < 3) ++i; return i / 48.0 - 300; };
    const double plain = closing();
    s.hold = 100;
    run (tone ({ { 0.3, 4000, -10 }, { 0.7, 4000, -60 } }), s);
    check ("a hold of 100 ms closes 50 ms later in Classic", std::abs (closing() - plain - 50), 1);
    s = {};
    s.style = 1;
    s.hold = 0;
    run (tone ({ { 0.3, 1000, -60 }, { 0.01, 1000, -10 }, { 0.5, 1000, -60 } }), s);
    const double brief = at (510);
    run (tone ({ { 0.3, 1000, -60 }, { 0.8, 1000, -10 }, { 0.5, 1000, -60 } }), s);
    check ("Clean fades out slower after long sounds", at (1300) - brief, -5);

    s = {};
    s.style = 3;
    s.hold = 0;
    s.ratio = 2.75;
    s.range = 16;
    s.release = 100;
    x = tone ({ { 1.0, 1000, -4 } });
    for (size_t i = 0; i < x[0].size(); ++i) for (auto& v : x) v[i] *= std::exp (-(double) i / 48 / 80);
    run (x, s);
    int shut = 48;
    while (shut < (int) down.size() && down[(size_t) shut] < 3) ++shut;
    check ("Guitar lets a fading note ring for about 460 ms, ms off", std::abs (shut / 48.0 - 460), 40);

    // Lookahead, stereo, sidechain

    s = {};
    s.ahead = true;
    s.look = 5;
    x = tone ({ { 0.3, 1000, -80 }, { 0.3, 1000, -10 } });
    auto y = run (x, s);
    check ("the delay is 10 ms", std::abs (late - 480), 0);
    double off = 0;
    for (int i = 300 * 48; i < 400 * 48; ++i) off = std::max (off, std::abs (y[0][(size_t) (i + late)] - x[0][(size_t) i]));
    check ("with lookahead the first sample passes untouched", off, 1e-9);
    s = {};
    x = tone ({ { 0.5, 1000, -10 } });
    for (auto& v : x[1]) v *= 0.001;
    y = run (x, s);
    check ("linked: the quiet side opens too", std::abs (db (size (y[1], 12000, 24000) / size (x[1], 12000, 24000))), 0.01);
    s.firstHears = -1;
    s.secondHears = 1;
    y = run (x, s);
    check ("not linked: it stays closed", db (size (y[1], 12000, 24000) / size (x[1], 12000, 24000)), -80);
    s = {};
    const auto silent = tone ({ { 0.5, 1000, -300 } });
    x = tone ({ { 0.5, 1000, -10 } });
    y = run (x, s, 48000, &silent);
    check ("a silent sidechain keeps it closed", db (size (y[0], 0, 24000)), -90);
    s.target = Target::side;
    y = run (x, s);
    off = 0;
    for (size_t i = 0; i < x[0].size(); ++i) off = std::max (off, std::abs (y[0][i] - x[0][i]));
    check ("side only leaves a mono sound alone", off, 1e-12);
    s = {};
    s.target = Target::apart;
    s.firstHears = -1;
    s.secondHears = 1;
    auto broad = tone ({ { 0.5, 1000, -10 } });
    for (size_t i = 0; i < broad[0].size(); ++i) { const double w = 0.001 * std::sin (2 * std::numbers::pi * 3000 * (double) i / 48000); broad[0][i] += w; broad[1][i] -= w; }
    y = run (broad, s);
    const auto sides = [&] (const Sound& v) { std::vector<double> d; for (size_t i = 0; i < v[0].size(); ++i) d.push_back ((v[0][i] - v[1][i]) / 2); return size (d, 12000, 24000); };
    const auto middle = [&] (const Sound& v) { std::vector<double> d; for (size_t i = 0; i < v[0].size(); ++i) d.push_back ((v[0][i] + v[1][i]) / 2); return size (d, 12000, 24000); };
    check ("apart: quiet sides close", db (sides (y) / sides (broad)), -60);
    check ("apart: while the loud middle stays open, dB off", std::abs (db (middle (y) / middle (broad))), 0.01);
    s.secondHears = -1;
    y = run (broad, s);
    check ("apart: sides that hear the middle open with it, dB off", std::abs (db (sides (y) / sides (broad))), 0.01);
    s.secondHears = 1;
    s.second = 50;
    y = run (broad, s);
    check ("a level of its own opens the second part, dB off", std::abs (db (sides (y) / sides (broad))), 0.01);
    s = {};
    s.firstHears = 1;
    s.secondHears = -1;
    x = tone ({ { 0.5, 1000, -10 } });
    for (auto& v : x[1]) v *= 0.001;
    y = run (x, s);
    check ("crossed over, each side follows the other", std::max (db (size (y[0], 12000, 24000)) + 90, std::abs (db (size (y[1], 12000, 24000) / size (x[1], 12000, 24000)))), 0.1);
    s = {};
    s.wet = -60;
    s.dry = 6;
    s.dryBalance = 1;
    x = tone ({ { 0.5, 1000, -10 } });
    y = run (x, s);
    check ("gated sound off, dry 6 dB up and to the right", std::max (db (size (y[0], 12000, 24000)) + 200, std::abs (db (size (y[1], 12000, 24000) / size (x[1], 12000, 24000)) - 6)), 0.001);
    s = {};
    s.lowCut = 1000;
    run (tone ({ { 0.5, 200, -6 } }), s);
    check ("the low cut hides a bass note from the gate", -down.back(), -50);
    s = {};
    x = tone ({ { 0.3, 700, -20 }, { 0.3, 700, -50 } });
    y = run (x, s);
    s.removed = true;
    const auto rest = run (x, s);
    off = 0;
    for (size_t i = 0; i < x[0].size(); ++i) off = std::max (off, std::abs (x[0][i] - y[0][i] - rest[0][i]));
    check ("output plus removed is the input", off, 1e-12);

    for (double lean : { -0.75, -0.5, 0.25, 0.5 })
    {
        s = { .ratio = 2.75, .hold = 0, .release = 10, .firstHears = lean };
        x = tone ({ { 0.8, 1000, -36 } });
        for (auto& v : x[lean < 0 ? 0 : 1]) v *= 0.002;
        y = run (x, s);
        const double wantedDown = lean == -0.75 || lean == 0.75 ? -23.8 : lean == 0.25 ? -7.1 : -13.2;
        const size_t near = 0;
        check ("a partly turned trigger closes as far as the reference, dB off", std::abs (db (size (y[near], 28800, 38400) / size (x[near], 28800, 38400)) - wantedDown), 0.4);
    }

    // Lows and highs, oversampling

    s = {};
    s.lowShare = 0;
    s.highShare = 0.25;
    s.range = 40;
    y = run (tone ({ { 0.6, 30, -40 } }), s);
    check ("lows can stay while the rest is closed, dB off", std::abs (db (size (y[0], 14400, 28800)) + 43), 0.4);
    y = run (tone ({ { 0.6, 900, -40 } }), s);
    check ("the middle still closes", db (size (y[0], 14400, 28800)) + 43, -25);
    x = tone ({ { 0.6, 18000, -40 } });
    y = run (x, s);
    check ("the highs close a quarter of the way, dB off", std::abs (db (size (y[0], 14400, 28800)) + 53), 0.5);
    x = tone ({ { 0.5, 180, -10 } });
    y = run (x, s);
    off = 0;
    for (size_t i = 4800; i < x[0].size(); ++i) off = std::max (off, std::abs (y[0][i] - x[0][i]));
    check ("open, the split changes nothing", off, 1e-12);
    s = { .style = 5 };
    s.threshold = -20;
    s.ratio = 3;
    s.attack = 5;
    x = tone ({ { 0.3, 700, -40 }, { 0.4, 700, -10 } });
    run (x, s);
    const auto usual = down;
    for (int over : { 1, 2 })
    {
        s.oversample = over;
        y = run (x, s);
        worst = 0;
        for (double ms : { 200.0, 310.0, 350.0, 690.0 }) worst = std::max (worst, std::abs (at (ms) - usual[(size_t) (ms * 48)]));
        check ("oversampling keeps the same gain, dB off", worst, 0.3);
        auto quiet = tone ({ { 0.3, 700, -40 } });
        const auto z = run (quiet, s);
        off = 0;
        for (size_t i = 9600; i < 14000; ++i) off = std::max (off, std::abs (z[0][i + (size_t) late] - quiet[0][i]));
        check ("and the reported delay is right", off / 0.01, 0.05);
    }

    // Other styles

    s = {};
    s.style = 5;
    s.ratio = 2;
    run (tone ({ { 0.5, 1000, -10 } }), s);
    check ("Ducking turns down what is above, dB off", std::abs (down.back() - 20), 0.2);
    s.style = 4;
    run (tone ({ { 0.5, 1000, -20 } }), s);
    check ("Upward turns up what is above, dB off", std::abs (down.back() + 10), 0.3);
    worst = 0;
    for (double rate : { 44100.0, 96000.0, 192000.0 })
        for (int style = 0; style < 6; ++style)
        {
            s = {};
            s.style = style;
            s.ratio = 2;
            const std::vector<std::tuple<double, double, double>> parts { { 0.2, 1000, -60 }, { 0.2, 1000, -10 }, { 0.3, 1000, -60 } };
            run (tone (parts), s);
            const auto first = down;
            run (tone (parts, rate), s, rate);
            for (double ms : { 210.0, 300.0, 390.0, 480.0, 600.0 }) worst = std::max (worst, std::abs (at (ms, rate) - first[(size_t) (ms * 48)]));
        }
    check ("the same at every sample rate, dB off", worst, 1);

    // Safety and speed

    std::mt19937 dice (3);
    std::uniform_real_distribution<double> any (0, 1);
    Gate g;
    g.prepare (48000);
    double top = 0;
    for (int i = 0; i < 480000; ++i)
    {
        if (i % 700 == 0)
        {
            s = { .oversample = s.oversample };
            s.style = (int) (any (dice) * 6);
            s.threshold = -60 * any (dice);
            s.ratio = s.style == 4 ? 1 + 2 * any (dice) : 1 + 99 * any (dice);
            s.range = s.style == 4 ? 24 * any (dice) : 100 * any (dice);
            s.knee = 30 * any (dice);
            s.attack = 100 * any (dice);
            s.hold = 500 * any (dice);
            s.release = 1000 * any (dice);
            s.ahead = any (dice) < 0.5;
            s.look = 10 * any (dice);
            s.oversample = i % 7000 == 0 ? (int) (any (dice) * 3) : s.oversample;
            s.lowShare = any (dice);
            s.highShare = any (dice);
            s.lowEdge = 20 + 900 * any (dice);
            s.highEdge = 1000 + 9000 * any (dice);
            s.lowCut = 10 + 5000 * any (dice);
            s.highCut = 200 + 21000 * any (dice);
            s.firstHears = 2 * any (dice) - 1;
            s.secondHears = 2 * any (dice) - 1;
            s.target = (Target) (int) (any (dice) * 4);
            g.set (s);
        }
        double io[2] { any (dice) - 0.5, any (dice) - 0.5 };
        const double key[2] { io[0], io[1] };
        g.next (io, key, 2);
        top = std::max ({ top, std::isfinite (io[0]) ? std::abs (io[0]) : 1e9, std::isfinite (io[1]) ? std::abs (io[1]) : 1e9 });
    }
    check ("random changes never blow up, loudest sample", top, 40);
    worst = 0;
    for (int style = 0; style < 6; ++style)
    {
        s = {};
        s.style = style;
        s.lowCut = 100;
        s.highCut = 5000;
        s.ratio = 2;
        x = tone ({ { 4.0, 1000, -20 } });
        const auto began = std::chrono::steady_clock::now();
        run (x, s);
        worst = std::max (worst, 100 * std::chrono::duration<double> (std::chrono::steady_clock::now() - began).count() / 4);
    }
    check ("part of one core used in real time, percent", worst, 3);
// Opens for chosen hits

    {
        const auto drums = [] (double rate, unsigned seed, bool both)
        {
            std::mt19937 random (seed);
            std::uniform_real_distribution<double> noise (-1, 1), even (0, 1);
            std::vector<double> x ((size_t) (8 * rate));
            std::vector<std::pair<size_t, bool>> hits;
            for (auto& v : x) v = 0.0003 * noise (random);
            for (int n = 0; n < 30; ++n)
            {
                const bool low = n % 2 == 0;
                const auto start = (size_t) ((0.2 + 0.25 * n + 0.01 * even (random)) * rate);
                const double loud = 0.25 + 0.2 * even (random);
                hits.push_back ({ start, low });
                double turn = 0, last = 0;
                for (size_t i = 0; i < (size_t) (0.2 * rate); ++i)
                {
                    const double t = (double) i / rate, v = noise (random);
                    turn += 2 * std::numbers::pi * (55 + 90 * std::exp (-t / 0.02)) / rate;
                    if (low || both) x[start + i] += loud * (low ? std::sin (turn) * std::exp (-t / 0.05) : 0.6 * (v - last) * std::exp (-t / 0.03));
                    last = v;
                }
            }
            return std::pair { x, hits };
        };
        Settings t;
        t.threshold = -30;
        t.range = 80;
        t.hold = 20;
        t.release = 60;
        t.picks = true;
        for (const double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
            for (const int over : { 0, 2 })
            {
                t.oversample = over;
                const auto [x, hits] = drums (rate, 5, true);
                Pick pick;
                pick.prepare (rate);
                Examples wanted;
                int found = 0;
                for (size_t i = 0; i < x.size(); ++i)
                    if (pick.next (x[i]))
                    {
                        ++found;
                        if (wanted.count < 3 && found % 2 == 1) wanted.print[(size_t) wanted.count++] = pick.last().print;
                    }
                check ("every hit is found once, hits off", std::abs (found - 30), 0);
                pick.reset();
                pick.set (wanted, 3);
                Gate g;
                g.set (t);
                g.prepare (rate);
                const auto back = (size_t) g.latency();
                check ("waiting for the hit is reported as delay, samples off", std::abs (g.latency() - g.latency (over)) + std::abs ((double) back - (over == 0 ? std::round (0.012 * rate) : (double) back)), 0);
                const auto alone = drums (rate, 5, false).first;
                Gate ideal;
                ideal.set (t);
                ideal.prepare (rate);
                std::vector<double> y (x.size()), z (x.size());
                for (size_t i = 0; i < x.size(); ++i)
                {
                    if (pick.next (x[i])) g.judge (pick.last().passed);
                    double io[2] { x[i], x[i] }, same[2] { x[i], x[i] };
                    const double key[2] { x[i], x[i] }, chosen[2] { alone[i], alone[i] };
                    g.next (io, key, 2);
                    ideal.next (same, chosen, 2);
                    y[i] = io[0];
                    z[i] = same[0];
                }
                double kept = 0, left = -200, more = 0;
                const auto length = (size_t) (0.05 * rate);
                for (const auto& [at, low] : hits)
                {
                    const double change = db (size (y, at + back, at + back + length) / size (x, at, at + length));
                    if (low) kept = std::max (kept, std::abs (change));
                    else { left = std::max (left, change); more = std::max (more, change - db (size (z, at + back, at + back + length) / size (x, at, at + length))); }
                }
                check ("chosen hits pass whole, dB lost", kept, 0.3);
                check ("other hits just as loud stay out, dB left", left, -25);
                check ("no louder than if the gate never heard them, dB more", more, 1);
            }
        t.oversample = 0;
        const auto quiet = [&] (const Examples& wanted, bool forced)
        {
            const auto [x, hits] = drums (48000, 5, true);
            Pick pick;
            pick.prepare (48000);
            pick.set (wanted, 3);
            Gate g;
            g.set (t);
            g.prepare (48000);
            double most = 0;
            std::vector<double> y (x.size());
            for (size_t i = 0; i < x.size(); ++i)
            {
                if (pick.next (x[i])) g.judge (pick.last().passed);
                double io[2] { x[i], x[i] };
                const double key[2] { x[i], x[i] };
                g.next (io, key, 2, forced);
                y[i] = io[0];
            }
            for (const auto& [at, low] : hits) most = std::max (most, std::abs (db (size (y, at + 576, at + 2976) / size (x, at, at + 2400))));
            return most;
        };
        Examples none, other;
        other.count = 1;
        other.print[0].db.fill (0);
        check ("without examples every hit passes, dB lost", quiet (none, false), 0.3);
        check ("a held note opens it for every hit, dB lost", quiet (other, true), 0.3);
        check ("with an example like none of them all stay out, dB left", -quiet (other, false), -40);
    }

    return good ? 0 : 1;
}
