#include "DeEsser.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <numbers>
#include <random>
#include <tuple>

using namespace openwork::deesser;
using Sound = std::array<std::vector<double>, 2>;

static double db (double x) { return 20 * std::log10 (std::abs (x) + 1e-15); }

int main()
{
    bool good = true;
    const auto check = [&] (const char* name, double value, double limit) { const bool ok = value <= limit; good = good && ok; std::printf ("%-4s %-62s %.4g (limit %.4g)\n", ok ? "ok" : "FAIL", name, value, limit); };
    std::vector<double> down;
    int late = 0;
    const auto run = [&] (Sound x, const Settings& s, double rate = 48000, int channels = 2)
    {
        DeEsser d;
        d.set (s);
        d.prepare (rate);
        late = d.latency();
        down.clear();
        for (size_t i = 0; i < x[0].size(); ++i)
        {
            double io[2] { x[0][i], x[1][i] };
            const double key[2] { io[0], io[1] };
            down.push_back (d.next (io, key, channels).down);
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
    const auto mix = [] (Sound a, const Sound& b) { for (size_t c = 0; c < 2; ++c) for (size_t i = 0; i < a[c].size(); ++i) a[c][i] += b[c][i]; return a; };
    const auto size = [] (const std::vector<double>& x, size_t from, size_t to) { double t = 0; for (size_t i = from; i < to; ++i) t += x[i] * x[i]; return std::sqrt (t / (double) (to - from)); };

    // Colour of the S

    {
        Settings c;
        c.voice = false;
        c.low = 4000;
        c.high = 18000;
        c.threshold = -30;
        c.range = 18;
        std::mt19937 dice (5);
        std::normal_distribution<double> hiss (0, 0.012);
        Sound ess;
        for (int i = 0; i < 48000; ++i) { const double v = hiss (dice) + 0.15 * std::sin (2 * std::numbers::pi * 7937 * i / 48000.0) + 0.01 * std::sin (2 * std::numbers::pi * 4500 * i / 48000.0); ess[0].push_back (v); ess[1].push_back (v); }
        const auto at = [] (const std::vector<double>& x, double hz) { double a = 0, b = 0; for (size_t i = 24000; i < 43200; ++i) { a += x[i] * std::cos (2 * std::numbers::pi * hz * (double) i / 48000); b += x[i] * std::sin (2 * std::numbers::pi * hz * (double) i / 48000); } return 20 * std::log10 (std::hypot (a, b) / 9600); };
        const auto rest = [&at] (const std::vector<double>& x) { return at (x, 4500); };
        const auto plain = run (ess, c);
        c.shaping = 1;
        const auto shaped = run (ess, c);
        const double peak = at (shaped[0], 7937) - at (ess[0], 7937), others = rest (shaped[0]) - rest (ess[0]), before = rest (plain[0]) - rest (ess[0]);
        std::printf ("     a whistle in an S: %.1f dB, the rest %.1f, without shaping %.1f\n", peak, others, before);
        check ("shaping turns the whistle down, dB", peak, -9);
        check ("and leaves the rest nearly alone, dB", -others, 1.2);
        c.colour = Colour::soft;
        const double soft = at (run (ess, c)[0], 7937);
        c.colour = Colour::sharp;
        check ("soft takes more from the highs than sharp", soft - at (run (ess, c)[0], 7937), -1);
        c.colour = Colour::balanced;
        c.threshold = 0;
        c.ahead = false;
        const auto quiet = run (ess, c);
        double off = 0;
        for (size_t i = 0; i < ess[0].size(); ++i) off = std::max (off, std::abs (quiet[0][i] - ess[0][i]));
        check ("nothing over the threshold, nothing changed", off, 0);
        c.threshold = -30;
        for (double rate : { 44100.0, 96000.0, 192000.0 })
        {
            const auto y = run (ess, c, rate);
            double top = 0;
            for (double v : y[0]) top = std::isfinite (v) ? std::max (top, std::abs (v)) : 1e9;
            check ("stays bounded at other rates", top, 0.35);
        }
        std::vector<DeEsser> pairs (2);
        for (auto& p : pairs) { p.set (c); p.prepare (48000); }
        std::array<double, 4> power {};
        for (int i = 0; i < 48000; ++i)
        {
            const double loud = 0.3 * std::sin (2 * std::numbers::pi * 6300 * i / 48000.0);
            double first[2] { loud, loud * 0.01 }, second[2] { loud * 0.01, loud * 0.01 };
            const double key1[2] { first[0], first[1] }, key2[2] { second[0], second[1] };
            double* io[2] { first, second };
            const double* keys[2] { key1, key2 };
            const int widths[2] { 2, 2 };
            DeEsser::next (pairs, io, keys, widths, openwork::Bond { 1 });
            if (i >= 24000) for (size_t k = 0; k < 4; ++k) { const double v = k < 2 ? first[k] : second[k - 2]; power[k] += v * v; }
        }
        const auto lost = [&power] (size_t k) { return 10 * std::log10 (power[k] / 24000) - 10 * std::log10 (0.045) + (k == 0 ? 0 : 40); };
        double apart = 0;
        for (size_t k = 1; k < 4; ++k) apart = std::max (apart, std::abs (lost (k) - lost (0)));
        std::printf ("     four speakers, all together: %.2f %.2f %.2f %.2f dB\n", lost (0), lost (1), lost (2), lost (3));
        check ("all speakers together lose the same in every band, dB", apart, 0.05);
        check ("and lose something, dB", lost (3), -6);
        const auto began = std::chrono::steady_clock::now();
        c.ahead = true;
        run (ess, c);
        check ("shaping without pause, percent of one core", std::chrono::duration<double> (std::chrono::steady_clock::now() - began).count() * 100, 6);
    }

    // Amount

    Settings s;
    s.low = 4000;
    s.high = 20000;
    s.range = 24;
    double worst = 0;
    for (double level : { -50.0, -36.0, -24.0, -12.0, 0.0 })
    {
        const auto x = tone ({ { 0.4, 9000, level } }), y = run (x, s);
        worst = std::max (worst, std::abs (db (size (y[0], 12000, 19000) / size (x[0], 12000, 19000)) + depth (level, -36, 24)));
    }
    check ("the cut grows evenly from the threshold to full scale, dB", worst, 0.35);
    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        const auto x = tone ({ { 0.4, 9000, -12 } }, rate), y = run (x, s, rate);
        const auto a = (size_t) (0.25 * rate), b = (size_t) (0.39 * rate);
        check ("the same at every sample rate, dB", std::abs (db (size (y[0], a, b) / size (x[0], a, b)) + 16), 0.35);
    }

    // What counts as an S

    const auto ess = tone ({ { 0.4, 8000, -20 } });
    s.high = 14000;
    run (ess, s);
    const double alone = down.back();
    run (mix (ess, tone ({ { 0.4, 300, -5 } })), s);
    check ("voice mode ignores highs below a loud vowel, dB", down.back(), 0.01);
    run (mix (ess, tone ({ { 0.4, 300, -35 } })), s);
    check ("voice mode catches highs above a quiet vowel, dB off", std::abs (down.back() - alone), 0.2);
    s.voice = false;
    run (mix (ess, tone ({ { 0.4, 300, -5 } })), s);
    check ("everything mode does not care, dB off", std::abs (down.back() - alone), 0.2);
    run (tone ({ { 0.4, 1000, 0 } }), s);
    check ("lows never trigger it, dB", down.back(), 0.001);

    s = {};
    s.high = 14000;
    s.relative = true;
    s.voice = false;
    const auto voiced = [&] (double level, double ahead) { run (mix (tone ({ { 0.4, 8000, level } }), tone ({ { 0.4, 600, level - ahead } })), s); return down.back(); };
    const double shouted = voiced (-6, 12), whispered = voiced (-46, 12);
    std::printf ("     at any level: %.2f dB on a loud S, %.2f on one 40 dB quieter\n", shouted, whispered);
    check ("at any level: a whispered S is turned down like a shouted one, dB apart", shouted > 2 ? std::abs (shouted - whispered) : 99, 0.1);
    check ("at any level: the more it stands out, the more", voiced (-20, 6) < shouted - 1 && voiced (-20, 18) > shouted + 1 ? 0 : 1, 0);
    check ("at any level: vowels are left alone, dB", voiced (-30, -10), 0.01);
    run (tone ({ { 0.4, 8000, -80 } }), s);
    check ("at any level: faint hiss is left alone, dB", down.back(), 1e-9);
    s = {};
    s.high = 14000;
    s.contrast = 12;
    run (mix (ess, tone ({ { 0.4, 600, -26 } })), s);
    check ("stands out turned up: highs 6 dB above the vowel no longer count, dB", down.back(), 0.01);
    s.contrast = 0;
    run (mix (ess, tone ({ { 0.4, 600, -26 } })), s);
    check ("at zero they do", down.back() > 2 ? 0 : 1, 0);
    s.threshold = -1000;
    double least = 99, highest = 0;
    for (double level : { -60.0, -30.0, 0.0 }) { run (tone ({ { 0.4, 8000, level } }), s); least = std::min (least, down.back()); highest = std::max (highest, down.back()); }
    check ("threshold off: every S gets the full range, dB off", std::max (8 - least, highest - 8), 0.01);
    s = {};
    s.voice = false;
    s.low = 4000;
    s.range = 24;

    // Timing

    s.voice = true;
    s.look = 15;
    const auto hit = tone ({ { 0.3, 9000, -80 }, { 0.2, 9000, -10 }, { 0.4, 9000, -80 } });
    run (hit, s);
    const double full = down[14400 + 5000];
    size_t half = 14400;
    while (down[half] < full / 2) ++half;
    check ("half the cut is there before the S, ms after its start", ((double) half - 14400 - late) / 48, 0);
    size_t gone = 24000;
    while (down[gone] > full / 2) ++gone;
    std::printf ("     half gone %.1f ms after the S\n", ((double) gone - 24000 - late) / 48);
    check ("and it lets go soon after, ms", ((double) gone - 24000 - late) / 48, 16);
    check ("silence between is untouched, dB", down.back(), 1e-9);
    check ("the delay with lookahead is 15 ms, samples off", std::abs (late - 720), 0);

    // Transparency

    std::mt19937 random (3);
    std::normal_distribution<double> noise (0, 0.001);
    Sound quiet;
    for (int i = 0; i < 24000; ++i) for (auto& c : quiet) c.push_back (noise (random));
    for (Cut cut : { Cut::whole, Cut::highs, Cut::highsNow })
    {
        s.cut = cut;
        const auto y = run (quiet, s);
        worst = 0;
        for (size_t i = (size_t) late; i < y[0].size(); ++i) worst = std::max (worst, std::abs (y[0][i] - quiet[0][i - (size_t) late]));
        check (cut != Cut::whole ? "highs only: quiet sound is only delayed" : "whole sound: quiet sound is only delayed", worst, 1e-12);
    }

    // Highs only

    s.cut = Cut::highs;
    s.low = 7000;
    const auto both = run (mix (tone ({ { 0.4, 8000, -10 } }), tone ({ { 0.4, 500, -30 } })), s);
    const auto at = [&] (const std::vector<double>& x, double hz) { double a = 0, b = 0; for (size_t i = 9600; i < 19200; ++i) { a += x[i] * std::cos (2 * std::numbers::pi * hz * (double) i / 48000); b += x[i] * std::sin (2 * std::numbers::pi * hz * (double) i / 48000); } return db (std::hypot (a, b) / 4800); };
    std::printf ("     cut wanted %.1f dB, at 8 kHz %.1f dB, at 500 Hz %.2f dB\n", down.back(), -10 - at (both[0], 8000), -30 - at (both[0], 500));
    check ("highs only: most of the cut arrives in the band, missing dB", down.back() - (-10 - at (both[0], 8000)), 4);
    check ("highs only: a voice's body is nearly left alone, dB", std::abs (at (both[0], 500) + 30), 1.3);

    {
        s = {};
        s.voice = false;
        s.cut = Cut::highs;
        s.low = 7000;
        s.high = 14000;
        s.range = 24;
        const std::array<std::pair<double, double>, 8> measured { { { 120, 0.0047 }, { 500, 0.0755 }, { 900, 0.209 }, { 1300, 0.355 }, { 2500, 0.670 }, { 3500, 0.800 }, { 5000, 0.8907 }, { 11000, 0.975 } } };
        double off = 0, turned = 0;
        for (auto [hz, share] : measured)
        {
            const auto in = mix (tone ({ { 0.5, 8000, -6 } }), tone ({ { 0.5, hz, -60 } })), y = run (in, s);
            const double gain = std::pow (10, -down.back() / 20);
            double re = 0, im = 0;
            for (size_t i = 14400; i < 24000; ++i)
            {
                const double angle = 2 * std::numbers::pi * hz * ((double) i - late) / 48000;
                re += y[0][i] * std::sin (angle) / 4800;
                im += y[0][i] * std::cos (angle) / 4800;
            }
            off = std::max (off, std::abs (std::hypot (re, im) * 1000 - (1 - (1 - gain) * share)));
            turned = std::max (turned, std::abs (std::atan2 (im, re)) * 180 / std::numbers::pi);
        }
        check ("highs only: the same slope as measured in the reference", off, 0.01);
        check ("highs only: the phase stays, degrees", turned, 0.1);
    }

    // Stereo and extras

    {
        s = {};
        s.voice = false;
        s.low = 7000;
        s.high = 14000;
        s.range = 24;
        const auto loudSide = [&] (int kind)
        {
            auto in = tone ({ { 0.4, 8000, -20 } });
            if (kind == 1) for (auto& v : in[1]) v = -v;
            const auto y = run (in, s);
            return -db (size (y[0], 14400, 19000) / size (in[0], 14400, 19000));
        };
        const double alone = loudSide (0);
        double off = 0;
        for (auto [link, share] : { std::pair { 0.0, 1.0 }, { 0.25, 0.75 }, { 0.5, 0.5 } }) { s.link = link; off = std::max (off, std::abs (loudSide (1) - (alone + 16 * std::log10 (share) * 20 / 24))); }
        check ("link: what is only in the sides counts less, as measured, dB off", off, 0.4);
        s.link = 1;
        check ("full link: what is only in the sides counts for nothing", loudSide (1), 1e-9);
        off = 0;
        for (auto [only, middle, sides] : { std::tuple { 0.5, 13.4, 0.0 }, { -0.25, 7.0, 5.3 }, { -0.5, 3.5, 9.3 }, { -1.0, 0.0, 13.4 } })
        {
            s.only = only;
            off = std::max ({ off, std::abs (loudSide (0) - middle), std::abs (loudSide (1) - sides) });
        }
        check ("sides or middle: as measured in the reference, dB off", off, 0.5);
        s = {};
        s.voice = false;
    }

    s.cut = Cut::whole;
    s.link = 0;
    auto x = tone ({ { 0.4, 9000, -10 } });
    for (auto& v : x[1]) v *= 0.001;
    auto y = run (x, s);
    check ("unlinked, the quiet side is untouched, dB", std::abs (db (size (y[1], 9600, 19000) / size (x[1], 9600, 19000))), 0.001);
    s.only = -1;
    y = run (tone ({ { 0.4, 9000, -10 } }), s);
    check ("side only leaves the middle alone, dB", std::abs (db (size (y[0], 9600, 19000)) + 13.01), 0.01);
    check ("side only: a loud middle does not trigger it, dB", down.back(), 1e-9);
    auto wide = tone ({ { 0.4, 9000, -10 } });
    for (auto& v : wide[1]) v = -v;
    run (wide, s);
    const double sides = down.back();
    s.only = 0;
    s.link = 0;
    run (wide, s);
    check ("side only: loud sides do, as much as in stereo, dB apart", sides > 1 ? std::abs (down.back() - sides) : 99, 1e-9);
    s = {};
    s.voice = false;
    for (auto& v : quiet) for (auto& q : v) q *= 200;
    y = run (quiet, s);
    s.removed = true;
    const auto z = run (quiet, s);
    worst = 0;
    for (size_t i = (size_t) late; i < y[0].size(); ++i) worst = std::max (worst, std::abs (y[0][i] + z[0][i] - quiet[0][i - (size_t) late]));
    check ("output plus removed is the input", worst, 1e-12);
    // Thumps

    {
        s = {};
        s.thumps = 18;
        const auto vowel = [&] (double hz) { std::vector<double> shares { 0.05, 0.08, 0.06, 0.05, 0.04, 0.03 }; auto v = tone ({ { 1.0, hz, 20 * std::log10 (shares[0]) } }); for (size_t k = 1; k < shares.size(); ++k) v = mix (v, tone ({ { 1.0, hz * (double) (k + 1), 20 * std::log10 (shares[k]) } })); return v; };
        const auto sung = vowel (110);
        auto y = run (sung, s);
        double off = 0;
        for (size_t i = (size_t) late + 4800; i < 48000; ++i) off = std::max (off, std::abs (y[0][i] - sung[0][i - (size_t) late]));
        check ("thumps: a deep vowel is left as it is", off, 1e-9);
        auto pop = tone ({ { 1.0, 40, -8 } });
        for (auto& c : pop) for (size_t i = 0; i < c.size(); ++i) { const double t = (double) i / 48000 - 0.4; c[i] *= t < 0 ? 0 : std::min (1.0, t / 0.004) * std::exp (-t / 0.04); }
        y = run (pop, s);
        check ("thumps: a burst of lows is turned down, dB", db (size (y[0], 19200, 28800) / size (pop[0], 19200, 28800)), -12);
        s.thumps = 0;
        y = run (pop, s);
        off = 0;
        for (size_t i = (size_t) late; i < 48000; ++i) off = std::max (off, std::abs (y[0][i] - pop[0][i - (size_t) late]));
        check ("thumps at zero: nothing changes", off, 1e-12);
    }
    Sound loud;
    for (int i = 0; i < 48000 * 5; ++i) for (auto& c : loud) c.push_back (noise (random) * 100);
    s = {};
    s.range = 3;
    s.caught = true;
    const auto speech = tone ({ { 0.4, 300, -10 }, { 0.3, 9000, -10 }, { 0.4, 300, -10 } });
    y = run (speech, s);
    check ("hear caught: an S plays at full level, dB off", std::abs (db (size (y[0], 24000, 32000) / size (speech[0], 24000, 32000))), 0.01);
    check ("hear caught: vowels are silent", std::max (size (y[0], 4000, 18000), size (y[0], 44000, 52000)), 1e-9);
    s = {};
    s.voice = false;
    s.removed = false;
    s.cut = Cut::highs;
    s.thumps = 12;
    const auto began = std::chrono::steady_clock::now();
    run (loud, s);
    check ("runs fast enough, percent of a core", std::chrono::duration<double> (std::chrono::steady_clock::now() - began).count() / 5 * 100, 3);
    return good ? 0 : 1;
}
