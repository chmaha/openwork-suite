#include "Pace.h"
#include "Space.h"
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <tuple>
using namespace openwork::space;
static int failures = 0;
static void check (bool ok, const std::string& what, double got = 0) { std::printf ("%s %s (%.4g)\n", ok ? "ok  " : "FAIL", what.c_str(), got); failures += ! ok; }
static std::vector<char> data;
static double db (double p) { return 10 * std::log10 (p + 1e-30); }
using Sound = std::vector<std::vector<double>>;

static Sound run (Space& s, Sound x, int block = 256)
{
    x.resize (most, std::vector<double> (x[0].size()));
    for (size_t at = 0; at < x[0].size(); at += (size_t) block)
    {
        double* p[most];
        for (size_t c = 0; c < most; ++c) p[c] = x[c].data() + at;
        s.process (p, most, (int) std::min ((size_t) block, x[0].size() - at));
    }
    return x;
}

static double power (const std::vector<double>& x, size_t from) { double p = 0; for (size_t i = from; i < x.size(); ++i) p += x[i] * x[i]; return p / (double) (x.size() - from); }
static double alike (const std::vector<double>& a, const std::vector<double>& b, size_t from) { double x = 0, p = 0, q = 0; for (size_t i = from; i < a.size(); ++i) { x += a[i] * b[i]; p += a[i] * a[i]; q += b[i] * b[i]; } return x / std::sqrt (p * q + 1e-30); }

static void parts()
{
    double worst = 0;
    for (int k = 0; k < known; ++k)
        for (double a = -180; a <= 180; a += 5)
            for (double h : { 0.0, 20.0, 45.0, 70.0, 90.0 })
                for (double size : { 0.0, 0.3, 1.0 })
                {
                    double sum = 0;
                    for (double v : towards (layout (k), a, h, size)) sum += v * v;
                    worst = std::max (worst, std::abs (sum - 1));
                }
    check (worst < 1e-9, "every direction keeps its power in every layout", worst);
    double jump = 0;
    for (int k = 1; k < known; ++k)
        for (double h : { 0.0, 30.0, 45.0, 46.5, 60.0 })
            for (double a = -180; a < 180; a += 0.5)
            {
                const auto p = towards (layout (k), a, h), q = towards (layout (k), a + 0.5, h);
                for (size_t i = 0; i < most; ++i) jump = std::max (jump, std::abs (p[i] - q[i]));
            }
    check (jump < 0.055, "a moving sound never jumps, even between loudspeakers 15 degrees apart", jump);
    for (int k = 0; k < known; ++k)
        for (int to = 0; to < known; ++to)
            for (size_t i = 0; i < layout (k).size(); ++i)
            {
                const auto g = folded (layout (to), layout (k)[i], {});
                double sum = 0;
                for (double v : g) sum += v * v;
                const bool bass = layout (k)[i].row == lfe;
                if (k == to && std::abs (g[i] - 1) > 1e-12) check (false, std::string (name (k)) + " to itself changes channel " + std::to_string (i), g[i]);
                if (! bass && (sum < 0.06 || sum > 1.01)) check (false, std::string (name (k)) + " to " + name (to) + " channel " + std::to_string (i), sum);
            }
    const auto show = [] (int from, int to) { std::printf ("     %s to %s\n", name (from), name (to)); for (const auto& p : layout (from)) { std::printf ("       %5.0f %3.0f :", p.azimuth, p.height); const auto g = folded (layout (to), p, {}); for (size_t i = 0; i < layout (to).size(); ++i) std::printf (" %.2f", g[i]); std::puts (""); } };
    {
        double off = 0;
        for (const auto& p : layout (nineOneSix)) { const auto a = folded (layout (mono), p, {}), b = folded (layout (stereo), p, {}); off = std::max (off, std::abs (a[0] - (b[0] + b[1]) / 2)); }
        check (off < 1e-12, "mono is half the sum of stereo", off);
    }
    check (std::abs (folded (layout (mono), layout (fiveOne)[2], {})[0] - std::sqrt (0.5)) < 1e-3, "the centre goes to mono 3 dB lower, as in stereo", folded (layout (mono), layout (fiveOne)[2], {})[0]);
    show (mono, stereo); show (mono, fiveOne); show (stereo, mono); show (fiveOne, stereo); show (nineOneSix, fiveOne); show (fiveOne, mono);
    {
        std::mt19937 dice (7);
        std::normal_distribution<double> d (0, 1);
        const int length = 40000, n = 60000;
        Paths near, far;
        for (auto& p : near) { p.assign (900, 0); for (auto& v : p) v = (float) d (dice); }
        for (auto& p : far) { p.assign ((size_t) length, 0); for (size_t i = 500; i < p.size(); ++i) p[i] = (float) d (dice); }
        const Kernel k (near, far);
        Crowd c;
        c.fit (k, 3);
        c.choose ({ &k, &k });
        double worstOff = 0, size = 0;
        for (int at : { 0, 77, 9000 })
        {
            c.clear();
            for (int i = 0; i < n; ++i)
            {
                c.put (0, i == at ? 1 : 0, 0);
                c.put (1, 0, i == at + 5 ? 1 : 0);
                const auto y = c.get (0.5);
                const auto want = [&] (size_t p, int t) { return (t >= 0 && t < 900 ? near[p][(size_t) t] : 0.0f) + 0.5 * (t >= 0 && t < length ? far[p][(size_t) t] : 0.0f); };
                for (size_t e = 0; e < 2; ++e) { const double w = want (e, i - at) + want (2 + e, i - at - 5); worstOff = std::max (worstOff, std::abs (y[e] - w)); size = std::max (size, std::abs (w)); }
            }
        }
        check (worstOff < 1e-5 * size, "the fast way equals the plain sum", worstOff / size);
    }
    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        Phones p;
        const auto t0 = std::chrono::steady_clock::now();
        p.prepare (rate, data.data(), data.size());
        const double load = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
        p.want (layout (nineOneSix));
        std::mt19937 dice (1);
        std::normal_distribution<double> d (0, 0.1);
        std::array<double, most> x {};
        const int n = (int) rate * 2;
        double best = 1e9;
        std::vector<double> in ((size_t) n * most);
        for (auto& v : in) v = d (dice);
        double sum = 0;
        for (int go = 0; go < 2; ++go)
        {
            const auto t = std::chrono::steady_clock::now();
            for (int i = 0; i < n; ++i) { const auto y = p.next (in.data() + (size_t) i * most, 1, 1); sum += y[0]; }
            best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count());
        }
        check (best / 2 * 100 < rate / 48000 * 12 * patience(), "9.1.6 on headphones at " + std::to_string ((int) rate) + ", percent of a core", best / 2 * 100);
        {
            const int block = 64;
            std::vector<double> took;
            for (int i = 0; i + block <= n; i += block)
            {
                const auto t = std::chrono::steady_clock::now();
                for (int j = 0; j < block; ++j) sum += p.next (in.data() + (size_t) (i + j) * most, 1, 1)[0];
                took.push_back (std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count() * rate / block * 100);
            }
            std::sort (took.begin(), took.end());
            std::printf ("     one block of 64: middle %.0f %%, 99.9 %% of them under %.0f %% of the time there is\n", took[took.size() / 2], took[took.size() * 999 / 1000]);
        }
        std::printf ("     loads in %.0f ms %s\n", load, sum == 12345 ? "!" : "");
        for (int c : { 0, 1, 2, 4, 6, 8, 10 })
        {
            p.clear();
            double l = 0, r = 0;
            std::normal_distribution<double> e (0, 0.1);
            for (int i = 0; i < (int) rate; ++i) { x = {}; x[(size_t) c] = e (dice); const auto y = p.next (x.data(), 0, 1); l += y[0] * y[0]; r += y[1] * y[1]; }
            if (rate == 48000) std::printf ("     channel %2d: left louder by %5.1f dB, level %5.1f dB\n", c, db (l / r), db ((l + r) / rate / 0.01));
            const double a = layout (nineOneSix)[(size_t) c].azimuth;
            if (a != 0 && (l > r) != (a > 0)) check (false, "side of channel " + std::to_string (c));
        }
    }
}

int main()
{
    std::ifstream f (SPEAKERS, std::ios::binary);
    data.assign (std::istreambuf_iterator<char> (f), {});
    parts();
    const double rate = 48000;
    const size_t n = 48000 * 4, from = 48000;
    std::mt19937 dice (5);
    std::normal_distribution<double> d (0, 0.1);
    std::vector<double> a (n), b (n), c (n);
    for (size_t i = 0; i < n; ++i) { a[i] = d (dice); b[i] = d (dice); c[i] = d (dice); }
    Space s;
    s.prepare (rate, data.data(), data.size());
    const auto fresh = [&] (const Settings& q) { s.prepare (rate, data.data(), data.size()); s.set (q); };
    const auto table = [&] (const char* what, const Sound& y, int target) { std::printf ("     %-26s", what); for (size_t i = 0; i < layout (target).size(); ++i) std::printf (" %6.1f", std::max (-99.0, db (power (y[i], from) / 0.01))); std::puts (""); };

    for (int k = 0; k < known; ++k)
    {
        Settings q; q.input = q.target = k;
        fresh (q);
        Sound x (layout (k).size());
        for (size_t i = 0; i < x.size(); ++i) { x[i].resize (4000); for (auto& v : x[i]) v = d (dice); }
        const auto y = run (s, x);
        double off = 0;
        for (size_t i = 0; i < x.size(); ++i) for (size_t j = 0; j < 4000; ++j) off = std::max (off, std::abs (y[i][j] - x[i][j]));
        if (off > 1e-12 || s.latency() != 0) check (false, std::string ("nothing moved, nothing changed: ") + name (k), off);
    }
    check (true, "same layout in and out leaves every sample alone");

    {
        Settings q; q.target = five; q.around = 0; q.centre = 1;
        fresh (q);
        Sound x { n ? a : a, b };
        for (size_t i = 0; i < n; ++i) { x[0][i] = 0.7 * c[i] + 0.3 * a[i]; x[1][i] = 0.7 * c[i] + 0.3 * b[i]; }
        const auto y = run (s, x);
        double off = 0;
        const auto late = (size_t) s.latency();
        for (size_t i = from; i < n; ++i) for (size_t e = 0; e < 2; ++e) off = std::max (off, std::abs (y[e][i] + std::sqrt (0.5) * y[2][i] - x[e][i - late]));
        check (off < 1e-9, "without surround the centre folds back exactly to the original stereo", off);
    }
    std::puts ("     5.1 made from stereo:           L      R      C    LFE     Ls     Rs");
    const auto source = [&] (double left, double right) { Sound x { a, a }; for (size_t i = 0; i < n; ++i) { x[0][i] = left * a[i]; x[1][i] = right * a[i]; } return x; };
    {
        Settings q; q.target = fiveOne; q.around = 0.6;
        for (auto [l, r, what] : { std::tuple { 0.707, 0.707, "voice in the middle" }, std::tuple { 1.0, 0.0, "hard left" }, std::tuple { 0.9, 0.436, "half left" } })
        {
            fresh (q);
            const auto y = run (s, source (l, r));
            table (what, y, fiveOne);
            const double back = power (y[4], from) + power (y[5], from), all = back + power (y[0], from) + power (y[1], from) + power (y[2], from);
            check (db (back / all) < -25, std::string (what) + " stays in front, dB behind", db (back / all));
            double kept = 0;
            for (size_t i = from; i < n; ++i) for (size_t e = 0; e < 2; ++e) kept += std::pow (y[e][i] + std::sqrt (0.5) * y[2][i], 2);
            kept /= (double) (n - from);
            check (std::abs (db (kept / 0.01)) < 0.1, std::string (what) + " keeps its level in stereo", db (kept / 0.01));
        }
        fresh (q);
        const auto y = run (s, { a, b });
        table ("diffuse hall", y, fiveOne);
        double all = 0;
        for (size_t i = 0; i < 6; ++i) all += power (y[i], from);
        check (db (all / 0.02) < 3.1, "hall sound grows by at most 3 dB in all", db (all / 0.02));
        check (db ((power (y[4], from) + power (y[5], from)) / all) > -7, "hall sound reaches the sides, dB", db ((power (y[4], from) + power (y[5], from)) / all));
        Sound mix { a, a };
        for (size_t i = 0; i < n; ++i) { mix[0][i] = c[i] + 0.3 * a[i]; mix[1][i] = c[i] + 0.3 * b[i]; }
        fresh (q);
        table ("voice and hall 10 dB lower", run (s, mix), fiveOne);
        Settings w; w.target = nineOneSix;
        fresh (w);
        const auto z = run (s, { a, b });
        std::puts ("     9.1.6:                          L      R      C    LFE     Ls     Rs     Lb     Rb     Lw     Rw    Tfl    Tfr    Tsl    Tsr    Tbl    Tbr");
        table ("diffuse hall", z, nineOneSix);
        double most_ = 0;
        for (size_t i = 4; i < 16; ++i) for (size_t j = 4; j < i; ++j) most_ = std::max (most_, std::abs (alike (z[i], z[j], from)));
        check (most_ < 0.25, "the added loudspeakers differ from each other, highest likeness", most_);
        w.input = fiveOne;
        fresh (w);
        table ("9.1.6 from 5.1 hall", run (s, { a, b, c, std::vector<double> (n), b, a }), nineOneSix);
        w.input = mono;
        fresh (w);
        table ("9.1.6 from mono", run (s, { a }), nineOneSix);
        w.input = nineOneSix; w.target = nineOneSix;
        for (int h = 1; h < hears; ++h)
        {
            w.hear = h; w.even = true;
            fresh (w);
            Sound x (16);
            for (auto& v : x) { v.resize (n); for (auto& u : v) u = 0.3 * d (dice); }
            const auto r = run (s, x);
            std::printf ("     heard as %d: evened by %.1f dB\n", h, 20 * std::log10 (s.evened()));
        }
    }
    {
        Settings q; q.target = nineOneSix;
        fresh (q);
        double jump = 0, last = 0;
        int where = 0;
        Sound x (most, std::vector<double> (64));
        double phase = 0;
        for (int i = 0; i < 3000; ++i)
        {
            for (size_t j = 0; j < 64; ++j) { const double v = 0.5 * std::sin (phase); phase += 2 * std::numbers::pi * 200 / rate; x[0][j] = x[1][j] = v; for (size_t e = 2; e < most; ++e) x[e][j] = 0; }
            auto& p = q.poses[fronts];
            if (i > 400) p.turn = (i - 400) * 0.3;
            if (i == 1500) q.hear = phones;
            if (i == 1800) q.target = fiveOne;
            if (i == 2000) q.hear = asStereo;
            if (i == 2200) q.centre = 1;
            if (i == 2400) p.distance = 3;
            if (i == 2500) p.delay = 20;
            if (i == 2600) q.input = mono;
            s.set (q);
            const auto y = run (s, x, 64);
            for (size_t j = 0; j < 64; ++j) { if (i > 300 && std::abs (y[0][j] - last) > jump) { jump = std::abs (y[0][j] - last); where = i; } last = y[0][j]; }
        }
        check (jump < 0.06, "moving and switching never clicks, biggest step", jump);
        std::printf ("     biggest step in block %d\n", where);
    }
    for (double fast : { 48000.0, 192000.0 })
        for (int h : { 0, 1 })
        {
            Settings q; q.target = nineOneSix; q.hear = h; q.even = true;
            s.prepare (fast, data.data(), data.size());
            s.set (q);
            Sound x (most, std::vector<double> ((size_t) fast));
            for (size_t e = 0; e < 2; ++e) for (auto& v : x[e]) v = d (dice);
            const auto t = std::chrono::steady_clock::now();
            run (s, x);
            const double took = std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count() * 100;
            check (took < fast / 48000 * 25 * patience(), std::string ("stereo to 9.1.6") + (h ? " on headphones" : "") + " at " + std::to_string ((int) fast) + ", percent of a core", took);
        }
    std::printf ("%d failures\n", failures);
    return failures;
}
