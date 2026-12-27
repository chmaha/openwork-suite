#include "Advice.h"
#include "Stereo.h"
#include <chrono>
#include <cstdio>
#include <functional>
#include <random>

using namespace openwork;
using namespace openwork::stereo;

static int failures = 0;
static void check (bool ok, const char* what, double got = 0) { std::printf ("%s %s (%g)\n", ok ? "ok  " : "FAIL", what, got); failures += ! ok; }

struct Sound { std::vector<double> l, r; };

static Sound noise (int n, double shared, double apart, unsigned seed = 1)
{
    std::mt19937 dice (seed);
    std::normal_distribution<double> d (0, 0.1);
    Sound s { std::vector<double> ((size_t) n), std::vector<double> ((size_t) n) };
    for (size_t i = 0; i < s.l.size(); ++i) { const double m = shared * d (dice); s.l[i] = m + apart * d (dice); s.r[i] = m + apart * d (dice); }
    return s;
}

static Sound tone (int n, double hz, double rate, double l, double r)
{
    Sound s { std::vector<double> ((size_t) n), std::vector<double> ((size_t) n) };
    for (int i = 0; i < n; ++i) { const double v = std::sin (2 * std::numbers::pi * hz * i / rate); s.l[(size_t) i] = l * v; s.r[(size_t) i] = r * v; }
    return s;
}

static Sound run (const Sound& in, const Settings& s, const Curve& c = {}, double rate = 48000, int block = 256)
{
    Stereo e;
    e.want (s);
    e.prepare (rate);
    e.take (shaped (c, rate), true);
    Sound out = in;
    for (int at = 0; at < (int) in.l.size(); at += block) e.process (out.l.data() + at, out.r.data() + at, std::min (block, (int) in.l.size() - at));
    return out;
}

static double power (const std::vector<double>& x, size_t from) { double p = 0; for (size_t i = from; i < x.size(); ++i) p += x[i] * x[i]; return p / (double) (x.size() - from); }
static double db (double a, double b) { return 10 * std::log10 ((a + 1e-30) / (b + 1e-30)); }
static double apart (const std::vector<double>& a, const std::vector<double>& b, size_t late = 0, size_t from = 0) { double m = 0; for (size_t i = from + late; i < a.size(); ++i) m = std::max (m, std::abs (a[i] - b[i - late])); return m; }
static std::vector<double> mix (const Sound& s, double sign) { auto v = s.l; for (size_t i = 0; i < v.size(); ++i) v[i] = 0.5 * (v[i] + sign * s.r[i]); return v; }

int main()
{
    const auto song = noise (96000, 1, 0.5);
    Settings s;
    auto y = run (song, s);
    check (apart (y.l, song.l) < 1e-12 && apart (y.r, song.r) < 1e-12, "default leaves the sound as it is", std::max (apart (y.l, song.l), apart (y.r, song.r)));

    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        Curve c { { { 180, 0.9 }, { 1200, 1 }, { 7000, 1.45 } }, 90 };
        double worst = 0, middle = 0;
        for (double hz : { 60.0, 90.0, 180.0, 500.0, 1200.0, 3000.0, 7000.0, 15000.0 })
        {
            const auto in = tone ((int) rate, hz, rate, 0.3, 0.1);
            const auto o = run (in, s, c, rate);
            const auto from = (size_t) (rate / 2);
            worst = std::max (worst, std::abs (db (power (mix (o, -1), from), power (mix (in, -1), from)) - 20 * std::log10 (c.at (hz))));
            middle = std::max (middle, apart (mix (o, 1), mix (in, 1)));
        }
        check (worst < 0.1, "sides follow the curve, worst dB", worst);
        check (middle < 1e-12, "the middle is untouched", middle);
    }

    s = {}; s.width = 0;
    y = run (song, s);
    check (apart (y.l, y.r) < 1e-12, "width 0 is mono", apart (y.l, y.r));

    s = {}; s.turn = 0.5;
    y = run (song, s);
    check (std::abs (db (power (y.l, 0) + power (y.r, 0), power (song.l, 0) + power (song.r, 0))) < 1e-6, "turning keeps the level", db (power (y.l, 0) + power (y.r, 0), power (song.l, 0) + power (song.r, 0)));

    s = {}; s.convert = Convert::toMiddle;
    y = run (song, s);
    s.convert = Convert::fromMiddle;
    y = run (y, s);
    check (apart (y.l, song.l) < 1e-12, "to M/S and back", apart (y.l, song.l));

    s = {}; s.swap = true;
    y = run (song, s);
    check (apart (y.l, song.r) < 1e-12, "swap", apart (y.l, song.r));

    for (double rate : { 48000.0, 96000.0 })
    {
        const auto in = noise ((int) rate * 3, 1, 0);
        Settings q;
        q.spread = 1;
        const auto o = run (in, q, {}, rate);
        double cross = 0;
        for (size_t i = 0; i < o.l.size(); ++i) cross += o.l[i] * o.r[i];
        const double together = cross / (double) o.l.size() / std::sqrt (power (o.l, 0) * power (o.r, 0));
        check (apart (mix (o, 1), in.l) < 1e-12, "spread keeps the mono version", apart (mix (o, 1), in.l));
        check (std::abs (together) < 0.15, "spread at 100 % takes left and right apart, correlation", together);
        check (std::abs (db (power (o.l, 0), power (o.r, 0))) < 0.7, "spread keeps the balance, dB", db (power (o.l, 0), power (o.r, 0)));
        const auto bass = tone ((int) rate, 40, rate, 0.5, 0.5);
        const auto low = run (bass, q, { {}, 120 }, rate);
        check (db (power (mix (low, -1), (size_t) rate / 2), power (bass.l, 0)) < -30, "spread leaves the bass alone with Mono below, dB", db (power (mix (low, -1), (size_t) rate / 2), power (bass.l, 0)));
    }

    double level = 0, phase = 0, tiny = 0;
    for (double late : { 0.3, 1.5, 3.7, 14.88, 480.25 })
        for (double hz : { 100.0, 1000.0, 8000.0 })
        {
            s = {}; s.delay = late / 48;
            const auto in = tone (48000, hz, 48000, 0.5, 0.5);
            const auto o = run (in, s);
            Complex sum;
            for (int i = 24000; i < 48000; ++i) sum += o.r[(size_t) i] * std::polar (1.0, -2 * std::numbers::pi * hz * i / 48000) / 12000.0;
            const double angle = std::remainder (std::arg (sum) + std::numbers::pi / 2 + 2 * std::numbers::pi * hz * late / 48000, 2 * std::numbers::pi);
            level = std::max (level, std::abs (20 * std::log10 (std::abs (sum) / 0.5)));
            auto& worst = late < 1 ? tiny : phase;
            worst = std::max (worst, std::abs (angle) / (2 * std::numbers::pi * hz) * 48000);
        }
    check (level < 0.001, "delay keeps the treble, worst dB", level);
    check (phase < 0.03, "delay from 1.5 samples, up to 8 kHz, worst error in samples", phase);
    check (tiny < 0.15, "delay of 0.3 samples, up to 8 kHz, worst error in samples", tiny);

    s = {}; s.shares = true;
    y = run (song, s);
    check (apart (y.l, song.l, 4096, 4096) < 1e-9, "centre and surroundings at 0 dB only delay", apart (y.l, song.l, 4096, 4096));
    s.centre = -12;
    const auto same = noise (96000, 1, 0), rest = noise (96000, 0, 1);
    const double c1 = db (power (run (same, s).l, 24000), power (same.l, 24000)), c2 = db (power (run (rest, s).l, 24000), power (rest.l, 24000));
    check (std::abs (c1 + 12) < 0.1, "centre -12: what both share, dB", c1);
    check (c2 > -2, "centre -12: what differs, dB", c2);

    const auto low = tone (96000, 200, 48000, 0.5, -0.5);
    const auto steep = [] (const Sound& o, size_t from) { double m = 0; for (size_t i = from; i < o.l.size(); ++i) m = std::max ({ m, std::abs (o.l[i] - 2 * o.l[i - 1] + o.l[i - 2]), std::abs (o.r[i] - 2 * o.r[i - 1] + o.r[i - 2]) }); return m; };
    const auto moved = [&] (std::function<void (Stereo&)> change)
    {
        Stereo e; e.prepare (48000);
        Sound o = low;
        for (int at = 0; at < 96000; at += 256) { if (at == 48128) change (e); e.process (o.l.data() + at, o.r.data() + at, std::min (256, 96000 - at)); }
        return steep (o, 1000) / steep (low, 1000);
    };
    const double a = moved ([] (Stereo& e) { e.take (shaped ({ { { 200, 1.8 } }, 0 }, 48000)); });
    const double b = moved ([] (Stereo& e) { Settings q; q.delay = 3.3; e.want (q); });
    check (a < 3, "new curve without a click", a);
    check (b < 3, "new delay without a click", b);

    for (double rate : { 48000.0, 192000.0 })
    {
        s = {}; s.shares = true; s.centre = 3; s.delay = 0.31; s.spread = 0.5;
        const auto in = noise ((int) rate * 4, 1, 0.5);
        double best = 1e9;
        for (int k = 0; k < 3; ++k)
        {
            const auto t = std::chrono::steady_clock::now();
            run (in, s, { { { 500, 1.2 } }, 90 }, rate);
            best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count());
        }
        check (best / 4 * 100 < (rate > 1e5 ? 30 : 8), "everything on, percent of one core", best / 4 * 100);
    }
    const auto wide = [] (const Sound& o)
    {
        Listen e;
        e.begin (48000);
        std::vector<float> m, d;
        for (size_t i = 0; i < o.l.size(); ++i) { m.push_back ((float) (0.5 * (o.l[i] + o.r[i]))); d.push_back ((float) (0.5 * (o.l[i] - o.r[i]))); }
        e.add (m.data(), d.data(), (int) m.size());
        return e.width();
    };
    const auto base = noise (480000, 1, 0.5);
    const Curve aim { { { 150, 0.6 }, { 1000, 1 }, { 6000, 1.6 } }, 0 };
    const auto wanted = wide (run (base, {}, aim));
    const auto drawn = toward ({}, wide (base), wanted);
    double off = 0;
    for (double hz : { 150.0, 400.0, 1000.0, 2500.0, 6000.0, 10000.0 }) off = std::max (off, std::abs (20 * std::log10 (drawn.drawn (hz) / aim.drawn (hz))));
    check (off < 1 && drawn.points.size() <= 8, "match finds the width of a recording, worst dB", off);
    const auto far = toward ({}, wide (base), wide (run (base, {}, { { { 1000, 8 } }, 0 })));
    double top = 0;
    for (const auto& p : far.points) top = std::max (top, p.width);
    check (std::abs (top - 2) < 0.01, "match stops at 6 dB", top);

    const Curve much { { { 2000, 1 }, { 6000, 4 }, { 12000, 1 } }, 0 };
    const auto loud = wide (run (base, {}, much));
    const auto loss = losses (loud);
    check (loss.any() && loss.from > 2500 && loss.to < 11000, "mono check finds the range that gets lost, dB", loss.most);
    const auto better = gentler (much, loud);
    const auto left = losses (wide (run (base, {}, better)), 0.01);
    check (left.most < 2.6, "the gentler curve loses less, dB", left.most);
    check (! losses (wide (base)).any(), "ordinary stereo raises no alarm");

    double wrong = 0;
    bool sure = true, turned = true;
    for (double rate : { 48000.0, 96000.0 })
        for (double late : { 0.0, 7.25, -14.5, 300.0 })
            for (double sign : { 1.0, -1.0 })
            {
                Settings q;
                q.delay = late / rate * 1000;
                auto o = run (noise ((int) rate * 6, 1, 0.5, 5), q, {}, rate);
                Timing t;
                t.begin (rate);
                std::vector<float> m, d;
                for (size_t i = 0; i < o.l.size(); ++i) { o.r[i] *= sign; m.push_back ((float) (0.5 * (o.l[i] + o.r[i]))); d.push_back ((float) (0.5 * (o.l[i] - o.r[i]))); }
                t.add (m.data(), d.data(), (int) m.size());
                const auto r = t.result();
                sure = sure && r.sure;
                turned = turned && r.reversed == (sign < 0);
                wrong = std::max (wrong, std::abs (r.samples - late));
            }
    check (sure && turned, "line up knows a reversed side");
    check (wrong < 0.13, "line up finds the time, worst error in samples", wrong);
    {
        Timing t;
        t.begin (48000);
        const auto o = noise (480000, 0, 1);
        std::vector<float> m, d;
        for (size_t i = 0; i < o.l.size(); ++i) { m.push_back ((float) (0.5 * (o.l[i] + o.r[i]))); d.push_back ((float) (0.5 * (o.l[i] - o.r[i]))); }
        t.add (m.data(), d.data(), (int) m.size());
        check (! t.result().sure, "line up is not sure when nothing is shared");
    }
    const auto t = std::chrono::steady_clock::now();
    shaped ({ { { 500, 1.2 } }, 90 }, 48000);
    std::printf ("     a new curve takes %.1f ms\n", std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t).count());
    std::puts (failures ? "FAILURES" : "all fine");
    return failures;
}
