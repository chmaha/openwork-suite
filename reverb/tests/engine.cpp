#include "Pace.h"
#include "Advise.h"
#include "Calm.h"
#include "Match.h"
#include "Readings.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <future>
#include <memory>
#include <numbers>

using namespace openwork;
using namespace openwork::reverb;
using Sound = std::array<std::vector<double>, 2>;

static double db (double x) { return 20 * std::log10 (std::abs (x) + 1e-15); }

static Settings wet (Style style = Style::clean) { Settings s; s.style = style; s.mix = 1; s.movement = 0; return s; }

static Sound run (Settings s, Sound x, double rate = 48000, int block = 480, const std::function<void (Settings&, size_t)>& change = {})
{
    const Calm calm;
    const auto made = std::make_unique<Reverb>();
    auto& r = *made;
    r.set (s);
    r.prepare (rate);
    for (size_t at = 0; at < x[0].size(); at += (size_t) block)
    {
        if (change) { change (s, at); r.set (s); }
        r.process (&x[0][at], &x[1][at], (int) std::min ((size_t) block, x[0].size() - at));
    }
    return x;
}

static Sound click (double seconds, double rate = 48000) { Sound s; for (auto& c : s) { c.assign ((size_t) (seconds * rate), 0); c[0] = 1; } return s; }

static Sound noise (double seconds, double level, double rate = 48000)
{
    Random g { 7 };
    Sound s;
    for (auto& c : s) for (int i = 0; i < (int) (seconds * rate); ++i) c.push_back (level * (2 * g.uniform() - 1));
    return s;
}

static std::vector<double> octave (std::vector<double> x, double hz)
{
    const double g = std::tan (std::numbers::pi * hz / 48000);
    std::array<SvfState, 3> s;
    for (auto& v : x) for (auto& q : s) v = q.tick (v, { g, 1, 0, 1, 0 });
    return x;
}

static double decayAt (const Sound& x, double hz, double rate)
{
    std::vector<double> power (x[0].size());
    for (const auto& c : x)
    {
        const double g = std::tan (std::numbers::pi * hz / rate);
        std::array<SvfState, 4> s;
        for (size_t i = 0; i < c.size(); ++i)
        {
            double v = c[i];
            for (auto& q : s) v = q.tick (v, { g, 0.5, 0, 0.5, 0 });
            power[i] += v * v;
        }
    }
    for (size_t i = power.size() - 1; i-- > 0;) power[i] += power[i + 1];
    const double top = power[0];
    double sx = 0, sy = 0, sxx = 0, sxy = 0, n = 0;
    for (size_t i = 0; i < power.size(); i += 16)
    {
        const double level = 10 * std::log10 (power[i] / top + 1e-30), t = (double) i / rate;
        if (level > -5) continue;
        if (level < -40) break;
        sx += t; sy += level; sxx += t * t; sxy += t * level; ++n;
    }
    return -60 * (n * sxx - sx * sx) / (n * sxy - sx * sy);
}

static double size (const std::vector<double>& x, size_t from, size_t to) { double t = 0; for (size_t i = from; i < to; ++i) t += x[i] * x[i]; return std::sqrt (t / (double) (to - from)); }

int main()
{
    bool good = true;
    const auto check = [&] (const char* name, double value, double limit) { const bool ok = value <= limit; good = good && ok; std::printf ("%-4s %-66s %.4g (limit %.4g)\n", ok ? "ok" : "FAIL", name, value, limit); };

    // Decay follows the curve

    std::vector<std::future<double>> waiting;
    std::vector<double> rates { 44100, 48000, 96000, 192000 };
    for (double rate : rates)
        for (int kind = 0; kind < 9; ++kind)
            waiting.push_back (std::async (std::launch::async, [rate, kind]
            {
                auto s = wet (kind > 5 ? Style::plate : kind > 3 ? Style::vintage : Style::clean);
                s.decay = kind == 3 || kind == 8 ? 0.8 : 2;
                if (kind == 1 || kind == 5 || kind == 7) s.times[0] = { .on = true, .shape = eq::Shape::bell, .frequency = 1000, .gain = -9, .q = 0.6 };
                if (kind == 2) { s.times[0] = { .on = true, .shape = eq::Shape::lowShelf, .frequency = 250, .gain = 5, .q = 0.7 }; s.times[1] = { .on = true, .shape = eq::Shape::highShelf, .frequency = 3000, .gain = -8, .q = 0.7 }; }
                Shape shape;
                shape.set (s, rate);
                const auto x = run (s, click (rate > 100000 ? 3 : 4.5, rate), rate);
                double worst = 0;
                for (double hz : { 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0 })
                {
                    const double e = std::abs (decayAt (x, hz, rate) / shape.seconds (hz) - 1);
                    if (e > 0.1) std::printf ("     %.0f Hz sampling, curve %d, %.0f Hz: %.2f s instead of %.2f\n", rate, kind, hz, decayAt (x, hz, rate), shape.seconds (hz));
                    worst = std::max (worst, e);
                }
                return worst * 100;
            }));
    double worst = 0;
    for (auto& w : waiting) worst = std::max (worst, w.get());
    check ("decay follows the curve at every sampling rate, % off", worst, 15);

    // Exactness

    auto s = wet();
    for (auto style : { Style::clean, Style::vintage, Style::plate })
    {
    s = wet (style);
    s.movement = 0.4;
    const auto a = run (s, noise (1, 0.1)), b = run (s, noise (1, 0.1), 48000, 37);
    double off = 0;
    for (size_t i = 0; i < a[0].size(); ++i) off = std::max (off, std::abs (a[0][i] - b[0][i]));
    check ("the block size changes nothing, dB", db (off), -100);
    auto loud = noise (1, 0.1);
    for (auto& c : loud) for (auto& v : c) v *= 4;
    loud = run (s, loud);
    off = 0;
    for (size_t i = 0; i < a[0].size(); ++i) off = std::max (off, std::abs (loud[0][i] / 4 - a[0][i]));
    check ("with body at zero it is linear, dB", db (off), -110);
    }
    s.mix = 0;
    const auto in = noise (0.3, 0.3), same = run (s, in);
    double off = 0;
    for (size_t i = 0; i < in[0].size(); ++i) off = std::max (off, std::abs (same[0][i] - in[0][i]));
    check ("mix at zero passes the input unchanged", off, 0);
    s = wet();
    s.predelay = 100;
    const auto late = run (s, click (0.5));
    check ("nothing before the predelay", db (size (late[0], 0, 4799)), -290);

    // Feeding it and its bass

    s = wet();
    const auto plain = run (s, noise (2, 0.1));
    s.feed = 6;
    const auto hotter = run (s, noise (2, 0.1));
    check ("the input level feeds the reverb, dB off", std::abs (db (size (hotter[0], 48000, 96000) / size (plain[0], 48000, 96000)) - 6), 0.01);
    s.feed = 0;
    s.lean = 1;
    auto leftOnly = noise (1, 0.1);
    for (auto& v : leftOnly[1]) v = 0;
    check ("balance to the right shuts the left side out, dB", db (size (run (s, leftOnly)[0], 0, 48000)), -200);
    s.mix = 0.5;
    const auto half = run (s, leftOnly);
    off = 0;
    for (size_t i = 0; i < leftOnly[0].size(); ++i) off = std::max (off, std::abs (half[0][i] - std::sqrt (0.5) * leftOnly[0][i]));
    check ("and the original sound stays as it was", off, 1e-9);
    s = wet();
    s.centre = 200;
    const auto firm = run (s, noise (4, 0.1));
    const auto apart = [&] (const Sound& x, double hz)
    {
        const double g = std::tan (std::numbers::pi * hz / 48000);
        std::array<SvfState, 4> f, h;
        double side = 0, mid = 0;
        for (size_t i = 0; i < x[0].size(); ++i)
        {
            double d = x[0][i] - x[1][i], m = x[0][i] + x[1][i];
            for (auto& q : f) d = q.tick (d, { g, 0.5, 0, 0.5, 0 });
            for (auto& q : h) m = q.tick (m, { g, 0.5, 0, 0.5, 0 });
            side += d * d;
            mid += m * m;
        }
        return 10 * std::log10 (side / mid);
    };
    check ("below its limit the bass is the same on both sides, dB", apart (firm, 60), -30);
    check ("and above it nothing changes, dB off", std::abs (apart (firm, 2000) - apart (plain, 2000)), 0.5);

    // Freeze

    for (auto style : { Style::clean, Style::vintage, Style::plate })
    {
        s = wet (style);
        s.decay = 1;
        s.movement = 0.5;
        const auto ice = run (s, noise (12, 0.1), 48000, 480, [] (Settings& q, size_t at) { q.freeze = at > 48000 && at < 480000; });
        check ("freeze holds the level for eight seconds, dB off", std::abs (db (size (ice[0], 432000, 475000) / size (ice[0], 72000, 115000))), 0.5);
        check ("freeze is as loud as the sound before it, dB off", std::abs (db (size (ice[0], 72000, 115000) / size (ice[0], 24000, 48000))), 2);
    }

    // Moving controls

    s = wet();
    s.decay = 6;
    auto tone = click (6);
    for (auto& c : tone) for (size_t i = 0; i < c.size(); ++i) c[i] = i < 96000 ? 0.2 * std::sin (2 * std::numbers::pi * 220 * (double) i / 48000) * std::min (1.0, (double) std::min (i, 96000 - i) / 4800) : 0;
    const auto high = [] (const std::vector<double>& x, size_t from, size_t to)
    {
        std::array<SvfState, 4> f;
        const double g = std::tan (std::numbers::pi * 6000 / 48000);
        double top = 0;
        for (size_t i = from; i < to; ++i)
        {
            double v = x[i];
            for (auto& q : f) v = q.tick (v, { g, 1.2, 1, -1.2, -1 });
            if (i > from + 2000) top = std::max (top, std::abs (v));
        }
        return top;
    };
    for (auto style : { Style::clean, Style::vintage, Style::plate })
    {
        s.style = style;
        const auto still = run (s, tone);
        const auto swept = run (s, tone, 48000, 480, [] (Settings& q, size_t at)
        {
            if (at < 120000) return;
            const double t = (double) (at - 120000) / 48000;
            q.times[0] = { .on = true, .shape = eq::Shape::bell, .frequency = 200 * std::pow (20, 0.5 + 0.5 * std::sin (5 * t)), .gain = 6 * std::sin (9 * t), .q = 0.6 };
            q.decay = 6 + 3 * std::sin (3 * t);
        });
        check ("dragging the decay curve makes no clicks, dB against the tail", db (high (swept[0], 110000, 280000) / size (swept[0], 100000, 118000)), -50);
        check ("the tail rings on while the curve moves, dB lost against the tail left alone", db (size (still[0], 122000, 140000) / size (swept[0], 122000, 140000)), 1.5);
    }
    auto steady = tone;
    for (auto& c : steady) for (size_t i = 0; i < c.size(); ++i) c[i] = 0.2 * std::sin (2 * std::numbers::pi * 220 * (double) i / 48000) * std::min (1.0, (double) i / 4800);
    s.decay = 1;
    const auto turned = run (s, steady, 48000, 480, [] (Settings& q, size_t at) { q.style = (Style) (at / 48000 % 3); });
    check ("changing the style makes no clicks, dB against the sound", db (high (turned[0], 40000, 280000) / size (turned[0], 100000, 280000)), -45);
    double quiet = 1e9;
    for (size_t i = 48000; i + 2400 < 288000; i += 2400) quiet = std::min (quiet, size (turned[0], i, i + 2400));
    check ("and leaves no hole, dB lost at most", db (size (turned[0], 48000, 288000) / quiet), 14);

    const auto wild = run (wet(), noise (20, 0.5), 48000, 480, [g = Random { 5 }] (Settings& q, size_t) mutable
    {
        if (g.uniform() > 0.2) return;
        const auto pick = [&] (double low, double high) { return low + (high - low) * g.uniform(); };
        if (g.uniform() > 0.8) q.style = (Style) std::min (2, (int) (3 * g.uniform()));
        q.decay = 0.2 * std::pow (100, g.uniform());
        q.distance = g.uniform(); q.build = pick (-1, 1); q.brightness = pick (-1, 1); q.body = pick (-1, 1); q.movement = g.uniform(); q.width = pick (0, 1.2); q.centre = g.uniform() > 0.5 ? pick (30, 500) : 0; q.lean = pick (-1, 1);
        q.predelay = pick (0, 500); q.ducking = pick (0, 48); q.gate = g.uniform() > 0.5; q.freeze = g.uniform() > 0.8;
        for (auto& p : q.times) p = { .on = g.uniform() > 0.4, .shape = g.uniform() > 0.5 ? eq::Shape::bell : eq::Shape::highShelf, .frequency = 30 * std::pow (500, g.uniform()), .gain = pick (-18, 6), .q = pick (0.1, 1.5) };
    });
    double top = 0;
    for (const auto& c : wild) for (double v : c) top = std::max (top, std::isfinite (v) ? std::abs (v) : 1e9);
    check ("random changes never blow up, highest peak dB", db (top), 12);

    // Build-up

    for (auto style : { Style::clean, Style::vintage, Style::plate })
    {
        const auto bloom = [&] (double build)
        {
            auto q = wet (style);
            q.build = build;
            const auto x = run (q, click (4));
            double all = 0, sum = 0;
            for (double v : x[0]) all += v * v;
            size_t i = 0;
            while (sum < 0.25 * all) { sum += x[0][i] * x[0][i]; ++i; }
            return std::array<double, 3> { (double) i / 48, decayAt (x, 1000, 48000), size (x[0], 48000, 96000) };
        };
        const auto soon = bloom (-1), usual = bloom (0), slow = bloom (1);
        check ("build-up moves a quarter of the sound later, ms from right to left", soon[0] - slow[0], -40);
        check ("and both halves of the knob count, ms", std::max (soon[0] - usual[0], usual[0] - slow[0]), -3);
        check ("and leaves the length alone, % off", 100 * std::max (std::abs (soon[1] / usual[1] - 1), std::abs (slow[1] / usual[1] - 1)), 3);
        s = wet (style);
        s.decay = 2;
        const auto swung = run (s, steady, 48000, 480, [] (Settings& q, size_t at) { q.build = std::sin (6.0 * (double) at / 48000); });
        check ("turning it makes no clicks, dB against the sound", db (high (swung[0], 40000, 280000) / size (swung[0], 100000, 280000)), -50);
    }

    // Notch, narrow points, decay rate, movement while frozen, ducking by frequency

    {
        const auto sharp = [&] (Settings q, double hz)
        {
            const auto x = run (q, click (4));
            std::vector<double> power (x[0].size());
            for (const auto& c : x)
            {
                const double g = std::tan (std::numbers::pi * hz / 48000);
                std::array<SvfState, 3> f;
                for (size_t i = 0; i < c.size(); ++i)
                {
                    double v = c[i];
                    for (auto& state : f) v = state.tick (v, { g, 0.1, 0, 0.1, 0 });
                    power[i] += v * v;
                }
            }
            double a = 0, b = 0;
            for (size_t i = power.size() - 1; i-- > 0;) power[i] += power[i + 1];
            for (size_t i = 0; i < power.size(); ++i)
            {
                const double level = 10 * std::log10 (power[i] / power[0] + 1e-30);
                if (level > -5) a = (double) i;
                if (level > -30) b = (double) i;
            }
            return 60 * (b - a) / 25 / 48000;
        };
        for (auto style : { Style::clean, Style::vintage, Style::plate })
        {
            auto q = wet (style);
            q.decay = 2.5;
            Shape plain;
            plain.set (q, 48000);
            q.times[0] = { .on = true, .shape = eq::Shape::notch, .frequency = 1300, .q = 1 };
            Shape shape;
            shape.set (q, 48000);
            check ("the notch goes down to a fifth, % off", 100 * std::abs (shape.seconds (1300) / plain.seconds (1300) / 0.2 - 1), 0.5);
            check ("and is heard that way between two fixed poles, % off", 100 * std::abs (sharp (q, 1300) / shape.seconds (1300) - 1), style == Style::plate ? 30 : 20);
            check ("while 5 kHz stays, % off", 100 * std::abs (sharp (q, 5000) / shape.seconds (5000) - 1), 15);

            q = wet (style);
            q.pace = 2;
            const auto x = run (q, click (8));
            q.pace = 1;
            const auto y = run (q, click (8));
            Shape twice;
            q.pace = 2;
            twice.set (q, 48000);
            check ("Decay rate is followed, % off", 100 * std::abs (decayAt (x, 1000, 48000) / twice.seconds (1000) - 1), 10);
            check ("and leaves the start alone, dB", std::abs (db (size (x[0], 0, 3840) / size (y[0], 0, 3840))), 1.6);

            q = wet (style);
            q.movement = 1;
            auto played = noise (22, 0.1);
            for (auto& c : played) std::fill (c.begin() + 96000, c.end(), 0.0);
            const auto ice = run (q, played, 48000, 480, [] (Settings& t, size_t at) { t.freeze = at >= 72000; });
            check ("movement goes on while frozen and loses nothing in 18 s, dB", std::abs (db (size (ice[0], 960000, 1050000) / size (ice[0], 100000, 190000))), 0.5);
            const auto closed = run ([&] { auto t = q; t.times[0] = { .on = true, .shape = eq::Shape::bell, .frequency = 900, .gain = 6, .q = 6 }; return t; }(), steady, 48000, 480, [] (Settings& t, size_t at) { t.times[0].frequency = 900 + 600 * std::sin ((double) at / 9000); });
            check ("dragging a narrow point makes no clicks, dB against the sound", db (high (closed[0], 40000, 280000) / size (closed[0], 100000, 280000)), -50);
        }
        Sound low;
        for (auto& c : low) for (int i = 0; i < 144000; ++i) c.push_back (0.25 * std::sin (2 * std::numbers::pi * 200 * i / 48000));
        auto q = wet();
        q.decay = 6;
        const auto both = [&] (double focus, double deep)
        {
            auto t = q;
            t.ducking = deep;
            t.focus = focus;
            auto x = low;
            Random g { 5 };
            for (auto& c : x) for (int i = 0; i < 48000; ++i) c[(size_t) i] += 0.2 * (2 * g.uniform() - 1);
            const auto y = run (t, x);
            const auto part = [&] (double hz)
            {
                std::array<SvfState, 3> f;
                const double w = std::tan (std::numbers::pi * hz / 48000);
                double sum = 0;
                for (size_t i = 0; i < y[0].size(); ++i)
                {
                    double v = y[0][i];
                    for (auto& state : f) v = state.tick (v, { w, 0.4, 0, 0.4, 0 });
                    if (i > 80000) sum += v * v;
                }
                return 10 * std::log10 (sum);
            };
            return std::array<double, 2> { part (200), part (4000) };
        };
        const auto open = both (1, 0), only = both (1, 24), all = both (0, 24);
        check ("focused ducking clears the frequencies of the sound, dB", only[0] - open[0], -12);
        check ("and leaves the rest alone, dB lost", open[1] - only[1], 1);
        check ("which plain ducking does not, dB", all[1] - open[1], -12);
    }

    // Settings from an impulse response

    {
        auto q = wet (Style::plate);
        q.decay = 1.4;
        q.distance = 0.75;
        q.times[0] = { .on = true, .shape = eq::Shape::highShelf, .frequency = 4000, .gain = -6, .q = 0.7 };
        const auto x = run (q, click (2.5));
        const auto m = match (x[0], x[1], 48000, wet());
        check ("a known reverb is found again, dB apart", m.error, 0.7);
        check ("with its style and distance", std::abs (m.settings.distance - 0.75) + (m.settings.style == Style::plate ? 0 : 1), 0.13);
        Shape one, two;
        one.set (q, 48000);
        two.set (m.settings, 48000);
        check ("and its decay, % off", 100 * std::max (std::abs (two.seconds (500) / one.seconds (500) - 1), std::abs (two.seconds (6000) / one.seconds (6000) - 1)), 8);
        const auto n = noise (2, 0.1);
        check ("noise is refused", match (n[0], n[1], 48000, wet()).verdict == Matched::Verdict::unusable ? 0 : 1, 0);
    }

    // Reactions

    s = wet();
    s.ducking = 24;
    s.decay = 1;
    const auto duck = run (s, noise (2, 0.5)), free = run ([&] { auto q = s; q.ducking = 0; return q; }(), noise (2, 0.5));
    check ("ducking turns down by its rule, dB off", std::abs (db (size (duck[0], 48000, 96000) / size (free[0], 48000, 96000)) + 24 * (35 - 7.8) / 36.7), 0.6);
    s = wet();
    s.gate = true;
    s.hold = 200;
    auto burst = noise (2, 0.3);
    for (auto& c : burst) std::fill (c.begin() + 24000, c.end(), 0.0);
    const auto gated = run (s, burst);
    check ("the gate stays open for its time, dB off", std::abs (db (size (gated[0], 28800, 33000) / size (run (wet(), burst)[0], 28800, 33000))), 0.01);
    check ("and is shut soon after", db (size (gated[0], 41000, 96000)), -290);

    // Tail quality

    const auto tail = run (wet(), click (2.5));
    double fourth = 0, second = 0;
    for (size_t i = 24000; i < 72000; ++i) { const double v = tail[0][i] * std::pow (10, 3 * (double) i / 48000 / 2.5); second += v * v / 48000; fourth += v * v * v * v / 48000; }
    check ("the tail is as smooth as white noise, kurtosis away from 3", std::abs (fourth / second / second - 3), 0.25);
    double cross = 0;
    for (size_t i = 0; i < tail[0].size(); ++i) cross += tail[0][i] * tail[1][i];
    check ("both sides are unrelated, correlation", std::abs (cross / 120000 / size (tail[0], 0, 120000) / size (tail[1], 0, 120000)), 0.1);

    const auto coarse = run (wet (Style::vintage), click (2.5));
    const auto density = [] (const std::vector<double>& x) { const double e = size (x, 2400, 3360); int over = 0; for (size_t i = 2400; i < 3360; ++i) over += std::abs (x[i]) > e; return over / 960.0 / 0.3173; };
    check ("Vintage starts coarser than Clean, echo density against it", density (coarse[0]) / density (tail[0]), 0.75);
    const auto strength = [] (Style style, double decay) { auto q = wet (style); q.decay = decay; const auto x = run (q, noise (3, 0.1)); return size (x[0], 72000, 144000); };
    for (auto style : { Style::vintage, Style::plate })
        for (double t : { 0.5, 2.5, 8.0 }) check ("the styles are about equally loud, dB apart", std::abs (db (strength (style, t) / strength (Style::clean, t))), 2.5);
    const auto metal = run (wet (Style::plate), click (0.5));
    const auto arrival = [&] (double hz)
    {
        const double g = std::tan (std::numbers::pi * hz / 48000);
        std::array<SvfState, 2> f;
        std::vector<double> sum;
        for (size_t i = 0; i < 3840; ++i)
        {
            double v = metal[0][i];
            for (auto& q : f) v = q.tick (v, { g, 0.5, 0, 0.5, 0 });
            sum.push_back (v * v + (sum.empty() ? 0 : sum.back()));
        }
        return (double) std::distance (sum.begin(), std::lower_bound (sum.begin(), sum.end(), 0.1 * sum.back())) / 48;
    };
    check ("Plate lets high notes arrive first, 8 kHz less 500 Hz in ms", arrival (8000) - arrival (500), -4);
    check ("Plate is dense at once, echo density short of white noise", 1 - density (metal[0]), 0.2);

    // Suggestion

    {
        const std::atomic<int> turn { 0 };
        const auto heard = [&] (double pace, double decay, double rate)
        {
            Random g { 5 };
            Sound x;
            for (auto& c : x) c.assign ((size_t) (16 * rate), 0);
            double fade = 0, phase = 0, hz = 220;
            for (size_t i = 0; i < x[0].size(); ++i)
            {
                if (i % (size_t) (rate / pace) == 0) { fade = 0.2; hz = 110 * std::exp2 (std::floor (24 * g.uniform()) / 12); }
                fade *= std::exp (-6.9 / (0.12 * rate));
                phase += hz / rate;
                for (int k = 1; k < 24; ++k) x[0][i] += fade * std::sin (2 * std::numbers::pi * k * phase) / k;
                x[1][i] = x[0][i];
            }
            if (decay > 0) { auto w = wet(); w.decay = decay; w.mix = 0.5; x = run (w, x, rate); }
            std::vector<float> flat;
            for (size_t i = 0; i < x[0].size(); ++i) { flat.push_back ((float) x[0][i]); flat.push_back ((float) x[1][i]); }
            return advise (flat, rate, turn, 0);
        };
        const std::vector<std::array<double, 3>> cases { { 1, 0, 48000 }, { 3, 0, 48000 }, { 6, 0, 48000 }, { 2, 0, 96000 }, { 1, 0.5, 48000 }, { 1, 1, 48000 }, { 1.5, 1, 96000 } };
        std::vector<std::future<Advice>> found;
        for (const auto& c : cases) found.push_back (std::async (std::launch::async, [&heard, c] { return heard (c[0], c[1], c[2]); }));
        double pace = 0, dry = 0, rings = 0;
        for (size_t i = 0; i < cases.size(); ++i)
        {
            const auto a = found[i].get();
            std::printf ("     %.1f notes a second, reverb %.1f s: heard %.1f and %.2f s\n", cases[i][0], cases[i][1], a.pace, a.rings);
            if (cases[i][1] > 0) rings = std::max (rings, std::abs (a.rings / cases[i][1] - 1));
            else dry = std::max (dry, a.rings);
            pace = std::max (pace, std::abs (a.pace / cases[i][0] - 1));
        }
        check ("suggestion: notes are counted, share off", pace, 0.1);
        check ("  a dry sound is dry, seconds", dry, 0.2);
        check ("  reverb that is already there is heard, share off", rings, 0.3);
        Advice slow, busy, wetter;
        slow.pace = 1;
        busy.pace = wetter.pace = 8;
        slow.crest = busy.crest = wetter.crest = 16;
        wetter.rings = 1;
        check ("  dense music gets a shorter reverb, share of slow", busy.decay (0.5) / slow.decay (0.5), 0.6);
        check ("  a recording with reverb gets less, share of dry", wetter.mix (0.5) / busy.mix (0.5), 0.7);

        struct Case { const Music* music; double way, pace; };
        std::vector<Case> all;
        for (const auto& m : musics) if (m.decay.known()) for (double way : { 0.0, 1.0 }) all.push_back ({ &m, way, way > 0.5 ? 1.0 : 8.0 });
        const auto outside = [] (double v, Span span) { return ! span.known() ? 0 : std::max ({ 0.0, span.low - v, v - span.high }); };
        std::vector<std::future<std::array<double, 4>>> off;
        for (const auto& c : all) off.push_back (std::async (std::launch::async, [&, c]
        {
            Advice a;
            a.pace = c.pace;
            a.bright = c.way > 0.5 ? -30 : 0;
            a.crest = 16;
            const auto made = a.settings (wet(), c.way, true, *c.music);
            const auto r = read (made, turn, 0);
            return std::array { outside (r.decay, c.music->decay) / r.decay, outside (r.echo (made), c.music->first), outside (r.bass, c.music->bass), outside (r.treble, c.music->treble) };
        }));
        std::array<double, 4> worst {};
        for (auto& f : off) { const auto v = f.get(); for (size_t i = 0; i < 4; ++i) worst[i] = std::max (worst[i], v[i]); }
        check ("suggestion for a kind of music: decay outside the usual, share", worst[0], 0.01);
        check ("  first echo outside, ms", worst[1], 0.5);
        check ("  bass outside", worst[2], 0.02);
        check ("  treble outside", worst[3], 0.02);
    }

    {
        const std::atomic<int> turn { 0 };
        double far = 0, late = 0, blend = 0;
        for (double decay : { 0.6, 2.0, 6.0, 30.0 })
        {
            auto w = wet();
            w.decay = decay;
            w.movement = 0;
            const auto r = read (w, turn, 0);
            Shape shape;
            shape.set (w, 48000);
            far = std::max (far, std::abs (r.decay / ((shape.seconds (500) + shape.seconds (1000)) / 2) - 1));
            auto later = w;
            later.predelay = 30;
            late = std::max (late, std::abs (read (later, turn, 0).echo (later) - r.echo (w) - 30));
        }
        auto w = wet();
        w.decay = 1.5;
        w.movement = 0;
        w.predelay = 25;
        w.mix = 0.4;
        w.wet = 3;
        const auto y = run (w, click (2)), alone = click (2);
        const auto r = read (w, turn, 0);
        double before = 0, after = 0;
        for (double hz : { 500.0, 1000.0 })
        {
            double early = 0, rest = 0, whole = 0;
            for (size_t c = 0; c < 2; ++c)
            {
                const auto got = octave (y[c], hz), one = octave (alone[c], hz);
                for (size_t i = 0; i < got.size(); ++i) (i < 3840 ? early : rest) += got[i] * got[i];
                for (double v : one) whole += v * v;
            }
            before += early / whole;
            after += rest / whole;
        }
        blend = std::abs (r.mixed (w) - 10 * std::log10 (before / after));
        std::printf ("     clarity %.1f dB alone, %.1f dB mixed, %.1f dB in a real run\n", r.clarity(), r.mixed (w), 10 * std::log10 (before / after));
        check ("room readings: decay against the curve, share off", far, 0.05);
        check ("  predelay moves the first echo, ms off", late, 0.1);
        check ("  clarity with the mix against a real run, dB", blend, 1);
        const std::atomic<int> gone { 1 };
        check ("  stops when asked", read (w, gone, 0).ready ? 1 : 0, 0.5);
    }

    for (auto style : { Style::clean, Style::vintage, Style::plate })
    {
        s = Settings();
        s.style = style;
        const auto speed = noise (4, 0.1);
        const auto began = std::chrono::steady_clock::now();
        run (s, speed);
        check ("share of one core at 48 kHz, %", std::chrono::duration<double> (std::chrono::steady_clock::now() - began).count() / 4 * 100, 14 * patience());
    }
    return good ? 0 : 1;
}
