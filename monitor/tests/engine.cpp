#include "Pace.h"
#include "Monitor.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <random>

using namespace openwork::monitor;

static int failures = 0;
static void check (bool ok, const char* what, double got = 0) { std::printf ("%s %s (%g)\n", ok ? "ok  " : "FAIL", what, got); failures += ! ok; }

struct Sound { std::vector<double> l, r; };

static Sound noise (int n, double rate, double level = 0.1, unsigned seed = 1)
{
    std::mt19937 dice (seed);
    std::normal_distribution<double> d (0, level);
    Sound s { std::vector<double> ((size_t) n), std::vector<double> ((size_t) n) };
    double z[3] {};
    const double keep = std::exp (-2 * 3.14159265 * 700 / rate);
    for (size_t i = 0; i < s.l.size(); ++i)
    {
        for (auto& v : z) v = keep * v + (1 - keep) * 4 * d (dice);
        s.l[i] = z[0] + 0.5 * z[1];
        s.r[i] = z[0] + 0.5 * z[2];
    }
    return s;
}

static Sound run (Monitor& m, const Sound& in, const Settings& s, int block = 256)
{
    Sound out = in;
    std::vector<double> dl (in.l.size()), dr (in.r.size());
    for (int at = 0; at < (int) in.l.size(); at += block)
    {
        m.want (s);
        const int n = std::min (block, (int) in.l.size() - at), late = m.latency();
        for (int i = at; i < at + n; ++i) { dl[(size_t) i] = i >= late ? in.l[(size_t) (i - late)] : 0; dr[(size_t) i] = i >= late ? in.r[(size_t) (i - late)] : 0; }
        m.process (out.l.data() + at, out.r.data() + at, dl.data() + at, dr.data() + at, n);
    }
    return out;
}

static double weighed (const Sound& s, double rate, size_t from)
{
    std::array<Section, 2> f;
    f[0].set ({ Shape::highShelf, 1682, 4, 0.7071 }, rate);
    f[1].set ({ Shape::lowCut, 38.1, 0, 0.5 }, rate);
    double sum = 0;
    for (size_t i = 0; i < s.l.size(); ++i)
    {
        const double a = f[1].next (f[0].next (s.l[i], 0), 0), b = f[1].next (f[0].next (s.r[i], 1), 1);
        if (i >= from) sum += a * a + b * b;
    }
    return 10 * std::log10 (sum / (double) (s.l.size() - from) + 1e-30);
}

static double highest (const std::vector<double>& x) { double m = 0; for (double v : x) m = std::max (m, std::abs (v)); return m; }

int main()
{
    std::ifstream file (ROOMS, std::ios::binary);
    const std::vector<char> rooms ((std::istreambuf_iterator<char> (file)), {});
    const auto made = [&] (double rate) { auto m = std::make_unique<Monitor>(); m->prepare (rate, rooms.data(), rooms.size()); return m; };

    {
        const auto t = std::chrono::steady_clock::now();
        auto m = made (48000);
        std::printf ("     first start %.0f ms\n", std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t).count());
        const auto t2 = std::chrono::steady_clock::now();
        auto again = made (48000);
        const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t2).count();
        check (ms < 400, "a second window starts quickly, ms", ms);
        check (m->measured().find (lab, 0) != nullptr && m->measured().find (hall, 1) != nullptr, "the rooms are there");
        check (Rooms::at (48000, rooms.data(), rooms.size())->places (hall) == 2, "two seats in the hall");
    }
    {
        const auto in = noise (48000, 48000);
        auto m = made (48000);
        Settings s;
        const auto out = run (*m, in, s);
        double worst = 0;
        for (size_t i = 0; i < in.l.size(); ++i) worst = std::max (worst, std::abs (out.l[i] - in.l[i]));
        check (worst < 1e-12, "nothing switched on changes nothing", worst);
        for (int k : { 3, 7, 11 })
        {
            auto e = made (48000);
            s.system = hall;
            s.codec = Monitor::codecs()[(size_t) k];
            s.passes = s.instant = true;
            const auto y = run (*e, in, s);
            const int late = e->latency();
            bool same = late > 0;
            for (size_t i = (size_t) late; i < in.l.size(); ++i) same = same && y.l[i] == in.l[i - (size_t) late] && y.r[i] == in.r[i - (size_t) late];
            check (same, "an export gets the untouched sound, later by samples", late);
        }
    }
    {
        double most = 0, off = 0;
        std::printf ("     change by itself, dB:");
        for (int k = 0; k < systems; ++k)
        {
            const auto in = noise (12 * 48000, 48000);
            Settings s;
            s.system = k;
            s.even = false;
            auto a = made (48000);
            const double plain = weighed (run (*a, in, s), 48000, 48000) - weighed (in, 48000, 48000);
            std::printf (" %.1f", plain);
            if (! Monitor::evens (k)) continue;
            s.even = true;
            auto b = made (48000);
            const auto y = run (*b, in, s);
            const Sound late { std::vector<double> (y.l.begin() + 8 * 48000, y.l.end()), std::vector<double> (y.r.begin() + 8 * 48000, y.r.end()) }, from { std::vector<double> (in.l.begin() + 8 * 48000, in.l.end()), std::vector<double> (in.r.begin() + 8 * 48000, in.r.end()) };
            most = std::max (most, std::abs (weighed (late, 48000, 4800) - weighed (from, 48000, 4800)));
            const Sound early { std::vector<double> (y.l.begin(), y.l.begin() + 48000), std::vector<double> (y.r.begin(), y.r.begin() + 48000) }, begin { std::vector<double> (in.l.begin(), in.l.begin() + 48000), std::vector<double> (in.r.begin(), in.r.begin() + 48000) };
            off = std::max (off, std::abs (weighed (early, 48000, 9600) - weighed (begin, 48000, 9600)));
        }
        std::printf ("\n");
        check (most < 0.4, "same loudness holds, dB", most);
        check (off < 1.5, "same loudness is close from the start, dB", off);
    }
    {
        auto m = made (48000);
        const auto in = noise (48000, 48000, 0.05, 4);
        Settings s;
        double jump = 0;
        Sound past;
        const auto normal = [] (const std::vector<double>& x) { double most = 0; for (size_t i = 2; i < x.size(); ++i) most = std::max (most, std::abs (x[i] - 2 * x[i - 1] + x[i - 2])); return most; };
        const double usual = normal (in.l);
        for (int k = 0; k < systems; ++k) { s.system = k; jump = std::max (jump, normal (run (*m, in, s).l)); }
        check (jump < 6 * usual, "changing the system makes no click, times normal", jump / usual);
    }
    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        auto m = made (rate);
        const auto in = noise ((int) rate, rate);
        Settings s;
        s.system = hall;
        s.codec = { Kind::opus, 160 };
        const auto t = std::chrono::steady_clock::now();
        const auto y = run (*m, in, s);
        const double use = 100 * std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count();
        bool sound = highest (y.l) > 0.01;
        for (double v : y.l) sound = sound && std::isfinite (v);
        check (sound && use < 40 * patience(), "hall and codec run at this rate, % of a core", use);
        check (m->latency() <= Monitor::longest (rate), "the delay fits", m->latency());
    }
    {
        double apart = 0;
        const auto base = Rooms::at (48000, rooms.data(), rooms.size());
        for (double rate : { 44100.0, 96000.0, 192000.0 })
        {
            const auto t = std::chrono::steady_clock::now();
            const auto other = Rooms::at (rate, rooms.data(), rooms.size());
            const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t).count();
            check (ms < 2000 * patience(), "the rooms are ready at this rate, ms", ms);
            for (int k = 0; k < systems; ++k)
            {
                Voice a, b;
                a.prepare (48000, base);
                b.prepare (rate, other);
                a.start ({ k, 0, true });
                b.start ({ k, 0, true });
                for (double hz : { 60.0, 250.0, 1000.0, 4000.0 }) if (a.decibels (hz) > -40) apart = std::max (apart, std::abs (a.decibels (hz) - b.decibels (hz)));
            }
        }
        check (apart < 1.2, "every rate gives the same curve, dB", apart);
    }
    {
        auto m = made (48000);
        const auto in = noise (96000, 48000);
        Settings s;
        s.codec = { Kind::opus, 48 };
        run (*m, in, s);
        s.lost = true;
        const auto y = run (*m, in, s);
        const double lost = weighed (y, 48000, 9600) - weighed (in, 48000, 9600);
        check (lost < -2 && lost > -40, "what gets lost is quieter than the music, dB", lost);
        s.lost = false;
        s.codec = { Kind::mp3, 320 };
        const auto z = run (*m, noise (96000, 48000, 0.1, 9), s);
        check (highest ({ z.l.begin(), z.l.begin() + 2000 }) < 1 && highest ({ z.l.end() - 20000, z.l.end() }) > 0.01, "a new codec comes in after a short silence", m->latency());
    }
    {
        auto m = made (48000);
        Sound in = noise (96000, 48000, 0.6);
        for (auto* c : { &in.l, &in.r }) for (double& v : *c) v = std::clamp (v, -0.99, 0.99);
        Settings s;
        s.system = phone;
        s.dials.loud = 100;
        s.dials.faults = 1;
        const auto y = run (*m, in, s);
        check (highest (y.l) <= 1.0000001 && highest (y.r) <= 1.0000001, "never above full scale", highest (y.l));
        check (y.l[50000] == y.r[50000], "the phone is mono");
    }
    {
        const auto p = Profile::read ("Preamp: -6.4 dB\r\nFilter 1: ON LSC Fc 105 Hz Gain 5.5 dB Q 0.70\r\nFilter 2: ON PK Fc 3200 Hz Gain -4.1 dB Q 2.10\r\nFilter 3: OFF PK Fc 100 Hz Gain 9 dB Q 1\r\nnonsense\r\n");
        check (p.spots.size() == 2 && std::abs (p.before + 6.4) < 1e-9 && p.spots[1].gain == -4.1 && p.spots[0].shape == Shape::lowShelf, "a headphone file is read", (double) p.spots.size());
        check (! Profile::read ("Filter 1: ON PK Fc nan Hz Gain inf dB Q 0\n\xff\x01").any(), "a broken file is refused");
        auto m = made (48000);
        m->correct (p);
        Settings s;
        s.corrects = true;
        const auto in = noise (96000, 48000);
        const double d = weighed (run (*m, in, s), 48000, 9600) - weighed (in, 48000, 9600);
        check (std::abs (d) < 1.5, "the headphone correction keeps the loudness, dB", d);
    }
    {
        Voice v;
        v.prepare (48000, Rooms::at (48000, rooms.data(), rooms.size()));
        v.start ({ quiet, 0, true });
        static constexpr double hz[] { 50, 100, 200, 400, 1000, 2000, 4000, 8000 }, at80[] { 105.1, 95.0, 87.6, 82.4, 80, 79.2, 76.6, 90.4 }, at50[] { 85.9, 72.3, 61.6, 54.0, 50, 48.7, 46.4, 61.8 };
        double worst = 0;
        std::printf ("     quiet curve:");
        for (int i = 0; i < 8; ++i) { const double want = -((at50[i] - 50) - (at80[i] - 80)); std::printf (" %g:%.1f/%.1f", hz[i], v.decibels (hz[i]), want); worst = std::max (worst, std::abs (v.decibels (hz[i]) - v.decibels (1000) - want)); }
        std::printf ("\n");
        check (worst < 1.5, "the quiet check follows the published hearing curves, dB", worst);
    }
    {
        auto m = std::make_unique<Monitor>();
        m->prepare (48000, rooms.data(), rooms.size());
        Settings w;
        std::array<double, 256> l, r, dl, dr;
        long long clock = 0;
        const auto feed = [&] (int blocks)
        {
            for (int k = 0; k < blocks; ++k)
            {
                m->want (w);
                for (size_t i = 0; i < l.size(); ++i) l[i] = r[i] = dl[i] = dr[i] = 0.1 * std::sin (2 * 3.14159265358979 * 997 * (double) (clock++ % 48000) / 48000);
                m->process (l.data(), r.data(), dl.data(), dr.data(), (int) l.size());
            }
        };
        feed (100);
        float top = -200;
        for (int k = 0; k < 24; ++k)
        {
            w.codec = k % 2 ? Choice { Kind::opus, 160 } : Choice { Kind::mp3, 320 };
            feed (97);
            top = std::max (top, m->topBefore());
        }
        const double level = 20 * std::log10 (std::max (1e-9f, top));
        check (std::abs (level + 20) < 0.02, "a new codec in the middle of a tone makes no false true peak, dB", level);
    }
    std::printf (failures == 0 ? "all fine\n" : "%d failed\n", failures);
    return failures != 0;
}
