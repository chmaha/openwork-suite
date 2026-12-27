#include "Finder.h"
#include "Shift.h"
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <random>
#include <string>
#include <vector>

using namespace openwork::align;

static int failures = 0;
static void check (bool ok, const std::string& what, double got = 0) { std::printf ("%s %s (%.4g)\n", ok ? "ok  " : "FAIL", what.c_str(), got); failures += ! ok; }

struct Player
{
    std::minstd_rand dice;
    double rate = 48000, low = 220, left = 0, phase = 0, hz = 0, age = 0, length = 0, level = 0;
    std::uniform_real_distribution<double> hiss { -1.7, 1.7 };
    float next()
    {
        if (left <= 0)
        {
            const double lengths[] { 0.2, 0.3, 0.5, 0.9 };
            length = left = lengths[dice() % 4];
            level = dice() % 4 == 0 ? 0 : std::pow (10, -(double) (dice() % 100) / 200);
            hz = low * std::pow (2, (double) (dice() % 20) / 12);
            age = 0;
        }
        const double t = age, shape = std::min (1.0, t / 0.01) * std::min (1.0, left / 0.03);
        static const auto wave = []
        {
            std::array<double, 4096> w {};
            for (size_t i = 0; i < w.size(); ++i)
                for (int h = 1; h <= 12; ++h) w[i] += std::sin (2 * std::numbers::pi * h * (double) i / (double) w.size() + h * h) / std::pow (h, 1.2);
            return w;
        }();
        const double x = wave[(size_t) (phase * 4096) & 4095];
        phase += hz * (1 + 0.004 * std::sin (34 * t)) / rate;
        phase -= std::floor (phase);
        age += 1 / rate;
        left -= 1 / rate;
        return (float) (0.05 * level * (shape * x + hiss (dice) * (0.03 + (t < 0.1 ? 0.5 * std::exp (-t / 0.012) : 0))));
    }
};

struct Room
{
    std::vector<float> spot, main;
    Room (double rate, double seconds, double own, double other, double leak, unsigned seed, bool reversed = false)
    {
        const auto n = (size_t) (rate * seconds);
        spot.assign (n, 0);
        main = spot;
        for (int k = 0; k < 5; ++k)
        {
            Player p;
            p.dice.seed (seed + (unsigned) k);
            p.rate = rate;
            p.low = k == 0 ? 220.0 : 110.0 * (k + 1);
            const double toMain = k == 0 ? own : other + 3 * k, toSpot = k == 0 ? 0 : 6 + 4 * k, near = k == 0 ? 1 : leak;
            const auto a = (size_t) std::lround ((40 + toMain) / 1000 * rate), b = (size_t) std::lround ((40 + toSpot) / 1000 * rate);
            for (size_t i = 0; i < n; ++i)
            {
                const float x = p.next();
                if (i + a < n) main[i + a] += (reversed ? -1.0f : 1.0f) * x;
                if (i + b < n) spot[i + b] += (float) near * x;
            }
        }
    }
};

static std::vector<Curve> hear (const Room& r, double rate, int block = 512)
{
    Finder f;
    f.prepare (rate);
    std::vector<Curve> all;
    for (size_t i = 0; i + (size_t) block <= r.spot.size(); i += (size_t) block)
    {
        for (int at = 0; at < block;)
        {
            at += f.add (&r.spot[i + (size_t) at], &r.main[i + (size_t) at], block - at);
            if (f.ready()) all.push_back (f.finish());
        }
    }
    if (f.useful()) all.push_back (f.finish());
    return all;
}

int main()
{
    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        Shift s;
        s.prepare (rate);
        s.want (0, 1);
        std::mt19937 dice (3);
        std::uniform_real_distribution<double> any (-0.5, 0.5);
        std::vector<double> l (30000), r (30000), a, b;
        for (size_t i = 0; i < l.size(); ++i) { l[i] = any (dice); r[i] = any (dice); }
        const auto run = [&] { a = l; b = r; double* p[] { a.data(), b.data() }; for (int at = 0; at < (int) a.size(); at += 300) { double* q[] { p[0] + at, p[1] + at }; s.process (q, 2, 300); } };
        run();
        check (a == l && b == r, "without a delay nothing changes at " + std::to_string ((int) rate));
        s.want (12.3, 1);
        run();
        run();
        const auto late = (size_t) std::lround (0.0123 * rate);
        bool same = (size_t) s.samples() == late;
        for (size_t i = late; i < a.size(); ++i) same = same && a[i] == l[i - late] && b[i] == r[i - late];
        check (same, "12.3 ms late, every sample untouched, at " + std::to_string ((int) rate), (double) late);
        s.want (mostDelay + mostLater, -0.5);
        run();
        run();
        const auto far = (size_t) std::lround (0.12 * rate);
        same = true;
        for (size_t i = far; i < a.size(); ++i) same = same && a[i] == -0.5 * l[i - far];
        check (same, "the longest delay, reversed and 6 dB down, at " + std::to_string ((int) rate), (double) far);
    }
    {
        Shift s;
        s.prepare (48000);
        s.want (0, 1);
        double last = 0, step = 0;
        for (int i = 0; i < 96000; ++i)
        {
            if (i % 480 == 0 && i > 9600) s.want ((i / 480 % 50) * 0.4, i > 48000 ? -1 : 1);
            double x = 0.5 * std::sin (2 * std::numbers::pi * 100 * i / 48000.0);
            double* p[] { &x };
            s.process (p, 1, 1);
            step = std::max (step, std::abs (x - last));
            last = x;
        }
        check (step < 0.02, "moving the delay does not click", step);
    }

    struct Case { double rate, own, other, leak; };
    int k = 0;
    for (const auto& c : { Case { 44100, 9.7, 14, 0.25 }, Case { 48000, 0, 5, 0.25 }, Case { 48000, 24, 20, 0.35 }, Case { 48000, 88, 60, 0.25 }, Case { 96000, 9.7, 14, 0.25 }, Case { 192000, 9.7, 14, 0.25 } })
    {
        const auto all = hear (Room (c.rate, 92, c.own, c.other, c.leak, (unsigned) (40 * ++k)), c.rate);
        const auto a = answer (all, 0);
        check (std::abs (a.ms - c.own) < 0.35 && judge (a, a.ms) == Verdict::clear, "finds " + std::to_string (c.own).substr (0, 4) + " ms among four other players at " + std::to_string ((int) c.rate), a.ms);
    }
    {
        const auto a = answer (hear (Room (48000, 62, 15, 20, 0.3, 77, true), 48000), 0);
        check (std::abs (a.ms - 15) < 0.35, "a reversed microphone gives the same delay", a.ms);
        int rooms = 0;
        for (unsigned seed : { 99u, 199u, 299u, 399u, 499u })
        {
            const auto room = answer (hear (Room (48000, 107, -16, -24, 1, seed), 48000), 0);
            rooms += room.ms < -10 && judge (room, room.ms) == Verdict::room;
        }
        check (rooms >= 4, "a microphone behind the main pair is a room microphone, in at least four of five", rooms);
    }
    {
        const auto all = hear (Room (48000, 62, 24, 20, 0.3, 5), 48000);
        const auto a = answer (all, 5);
        bool inside = a.ms >= 0 && a.ms <= 5 / metre + 1.5;
        for (double p : a.passages) inside = inside && p >= 0 && p <= 5 / metre + 1.5;
        check (inside, "with a tape distance it looks no further", a.ms);
        check (std::abs (answer (all, 8.4).ms - 24) < 0.35, "and still finds it when the distance is right", answer (all, 8.4).ms);
    }
    {
        Room one (48000, 182, 10, 14, 0.3, 200), two (48000, 182, 10, 14, 0.3, 900);
        one.main = two.main;
        const auto a = answer (hear (one, 48000), 0);
        check (judge (a, a.ms) == Verdict::unclear, "two different pieces are not clear", agreeing (a, a.ms));
        auto brief = a;
        brief.passages.assign (5, a.ms);
        const bool early = judge (brief, a.ms) == Verdict::likely;
        brief.passages.push_back (a.ms);
        check (early && judge (brief, a.ms) == Verdict::clear, "nothing is called clear before six passages");
        Room still (48000, 20, 10, 14, 0.3, 200);
        std::fill (still.main.begin(), still.main.end(), 0.0f);
        check (hear (still, 48000).empty(), "silence is left out");
        check (judge (answer ({}, 0), 0) == Verdict::nothing, "nothing heard, nothing said");
    }
    {
        const Room r (48000, 32, 10, 14, 0.3, 11);
        const auto t = std::chrono::steady_clock::now();
        const auto n = hear (r, 48000).size();
        const double took = std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count();
        check (hear (r, 48000, 64) == hear (r, 48000, 4096), "the block size makes no difference");
        check (took < 3 && n == 2, "it hears much faster than playback, times", 32 / took);
    }
    std::printf ("%d failures\n", failures);
    return failures > 0;
}
