#include "Stages.h"
#include "Damage.h"
#include "Dither.h"
#include "Dynamics.h"
#include "Limiter.h"
#include "Loudness.h"
#include <chrono>
#include <complex>
#include <cstdio>
#include <functional>
#include <memory>
#include <random>

using namespace openwork::limiter;
using Sound = std::array<std::vector<double>, 2>;

double db (double x) { return 20 * std::log10 (std::abs (x) + 1e-15); }

double standardPeak (const std::vector<double>& x, size_t from)
{
    constexpr double f[2][12] { { .001708984375, .010986328125, -.0196533203125, .033203125, -.0594482421875, .1373291015625, .97216796875, -.102294921875, .047607421875, -.026611328125, .014892578125, -.00830078125 },
                                { -.0291748046875, .029296875, -.0517578125, .089111328125, -.16650390625, .465087890625, .77978515625, -.2003173828125, .1015625, -.0582275390625, .0330810546875, -.0189208984375 } };
    double most = 0;
    for (size_t n = std::max<size_t> (from, 12); n < x.size(); ++n)
        for (const auto& h : f)
        {
            double a = 0, b = 0;
            for (size_t i = 0; i < 12; ++i) { a += h[i] * x[n - i]; b += h[11 - i] * x[n - i]; }
            most = std::max ({ most, std::abs (a), std::abs (b) });
        }
    return most;
}

int main()
{
    bool good = true;
    const auto check = [&] (const char* name, double value, double limit) { const bool ok = value <= limit; good = good && ok; std::printf ("%-4s %-58s %.4g (limit %.4g)\n", ok ? "ok" : "FAIL", name, value, limit); };
    const auto run = [] (Sound x, const Settings& s, double rate, int block = 256, int channels = 2)
    {
        Limiter l;
        l.prepare (rate);
        l.set (s);
        l.reset();
        for (size_t i = 0; i < x[0].size(); i += (size_t) block)
        {
            double* p[] { x[0].data() + i, x[1].data() + i };
            l.process (p, channels, (int) std::min ((size_t) block, x[0].size() - i));
        }
        return x;
    };
    const auto noise = [] (int n, double size, unsigned seed)
    {
        std::mt19937 r (seed);
        std::normal_distribution<double> d (0, size);
        Sound x { std::vector<double> ((size_t) n), std::vector<double> ((size_t) n) };
        for (int i = 0; i < n; ++i)
            for (auto& c : x) c[(size_t) i] = d (r) * (i / 4000 % 3 == 0 ? 2 : 0.4);
        return x;
    };

    // Ceiling

    double sample = 0, between = -99;
    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (const auto& style : styles)
            for (double look : { 0.0, 0.2, 1.7, 5.0 })
                for (bool tp : { false, true })
                {
                    Settings s;
                    s.gain = 9;
                    s.ceiling = -1;
                    s.look = look;
                    s.truePeak = tp;
                    s.style = style.style;
                    const auto y = run (noise (30000, 0.3, 4), s, rate);
                    for (const auto& c : y)
                    {
                        for (double v : c) sample = std::max (sample, std::abs (v));
                        }
                    if (tp)
                    {
                        auto x = noise (30000, 0.3, 4);
                        Chain c;
                        c.prepare (rate);
                        c.set (s, 0);
                        c.reset();
                        double* p[] { x[0].data(), x[1].data() };
                        c.process (p, nullptr, 2, 30000, [] (int, double) {});
                        for (const auto& v : x) between = std::max (between, db (standardPeak (v, 0)));
                    }
                }
    check ("samples over the ceiling, dB", db (sample) + 1, 1e-9);
    check ("standard true peak over the ceiling, dB", between + 1, 0.05);

    // Clean when idle

    Limiter probe;
    probe.prepare (48000);
    const auto quiet = noise (20000, 0.02, 6);
    Settings plain;
    const auto same = run (quiet, plain, 48000);
    double off = 0;
    for (size_t i = (size_t) probe.latency(); i < quiet[0].size(); ++i) off = std::max (off, std::abs (same[0][i] - quiet[0][i - (size_t) probe.latency()]));
    check ("change to a signal below the ceiling", off, 0);
    check ("latency at 48 kHz, ms", probe.latency() / 48.0, 6.01);
    const auto a = run (noise (20000, 0.3, 8), plain, 48000, 1), b = run (noise (20000, 0.3, 8), plain, 48000, 777);
    double split = 0;
    for (size_t i = 0; i < a[0].size(); ++i) split = std::max (split, std::abs (a[0][i] - b[0][i]));
    check ("change with block size", split, 1e-12);

    // Timing

    const auto tone = [] (int n, std::function<double (int)> size) { Sound x { std::vector<double> ((size_t) n), std::vector<double> ((size_t) n) }; for (int i = 0; i < n; ++i) x[0][(size_t) i] = x[1][(size_t) i] = size (i) * std::sin (2 * std::numbers::pi * 1000 * i / 48000); return x; };
    Settings slow;
    slow.truePeak = false;
    slow.attack = 50;
    slow.release = 400;
    const auto flat = [] (int n, std::function<double (int)> size) { Sound x { std::vector<double> ((size_t) n), std::vector<double> ((size_t) n) }; for (int i = 0; i < n; ++i) x[0][(size_t) i] = x[1][(size_t) i] = size (i); return x; };
    const auto jump = flat (120000, [] (int i) { return i < 48000 ? 4.0 : 0.01; });
    const double third = 20 * std::log10 (1 - 0.75 / std::numbers::e);
    const auto back = run (jump, slow, 48000);
    const auto gainAt = [&] (const Sound& y, const Sound& x, int at, size_t c) { double p = 0, q = 0; for (int i = at; i < at + 480; ++i) { p += std::pow (y[c][(size_t) (i + probe.latency())], 2); q += std::pow (x[c][(size_t) i], 2); } return 10 * std::log10 (p / q); };
    check ("recovery after one release time, dB from 1/e", std::abs (gainAt (back, jump, 48000 + 19200 - 240, 0) - third), 0.15);
    Settings alone = slow;
    alone.automatic = true;
    alone.release = 200;
    const auto calm3 = run (jump, alone, 48000);
    check ("auto release: a steady tone recovers in three times the set time, dB from 1/e", std::abs (gainAt (calm3, jump, 48000 + 28800 - 240, 0) - third), 0.2);
    auto softer = jump;
    for (auto& v : softer) for (auto& u : v) u /= 8;
    auto lower = alone;
    lower.gain = 20 * std::log10 (8.0);
    const auto calm4 = run (softer, lower, 48000);
    double level4 = 0;
    for (size_t i = 0; i < calm3[0].size(); ++i) level4 = std::max (level4, std::abs (calm3[0][i] - calm4[0][i]));
    check ("  and the level going in makes no difference", level4, 1e-9);
    const auto spikes = flat (120000, [] (int i) { return i < 48000 ? (i % 12000 < 96 ? 4.0 : 0.01) : 0.01; });
    auto stay = alone;
    stay.attack = 0;
    auto plainly = stay;
    plainly.automatic = false;
    check ("  spiky sound recovers sooner than the set time, gain ratio", gainAt (run (spikes, stay, 48000), spikes, 40000, 0) / gainAt (run (spikes, plainly, 48000), spikes, 40000, 0), 0.7);
    Sound uneven = tone (96000, [] (int) { return 2.0; });
    for (auto& v : uneven[1]) v *= 0.05;
    Settings apart = slow;
    apart.linkFast = apart.linkSlow = 0;
    check ("unlinked quiet channel moves by, dB", std::abs (gainAt (run (uneven, apart, 48000), uneven, 60000, 1)), 1e-6);
    apart.linkFast = apart.linkSlow = 1;
    const auto together = run (uneven, apart, 48000);
    check ("linked channels differ by, dB", std::abs (gainAt (together, uneven, 60000, 1) - gainAt (together, uneven, 60000, 0)), 1e-6);

    Limiter moving;
    moving.prepare (48000);
    Settings turned = slow;
    turned.release = 5000;
    moving.set (turned);
    moving.reset();
    auto steady = tone (96000, [] (int) { return 2.0; });
    double jumpiest = 0;
    for (size_t i = 0; i < 96000; i += 256)
    {
        turned.look = i / 256 % 7;
        if (i > 48000) moving.set (turned);
        double* q[] { steady[0].data() + i, steady[1].data() + i };
        moving.process (q, 2, (int) std::min<size_t> (256, 96000 - i));
    }
    for (size_t i = 40000; i < 95000; ++i) jumpiest = std::max (jumpiest, std::abs (steady[0][i] - steady[0][i - 1]));
    check ("largest step in a 1 kHz tone while Lookahead moves", jumpiest, 0.14);

    // Extras

    Settings ear = plain;
    ear.gain = 6;
    auto loud = noise (20000, 0.3, 9);
    const auto wet = run (loud, ear, 48000);
    ear.removed = true;
    const auto rest = run (loud, ear, 48000);
    double gap = 0;
    for (size_t i = 5000; i < 20000; ++i) gap = std::max (gap, std::abs (wet[0][i] + rest[0][i] - loud[0][i - (size_t) probe.latency()] * std::pow (10, 0.3)));
    check ("kept and removed parts add up to the input", gap, 1e-9);
    const auto mono = run (loud, plain, 48000, 256, 1);
    check ("mono leaves the second channel alone", std::abs (mono[1][9000] - loud[1][9000]), 0);

    // Loudness

    double worst = 0;
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        openwork::Loudness meter;
        meter.prepare (rate);
        std::vector<double> x ((size_t) (rate * 5)), none (x.size(), 0);
        for (size_t i = 0; i < x.size(); ++i) x[i] = std::sin (2 * std::numbers::pi * 997 * (double) i / rate);
        const double* p[] { x.data(), none.data() };
        meter.process (p, 2, (int) x.size());
        for (float v : { meter.momentary.load(), meter.recent.load(), meter.whole.load() }) worst = std::max (worst, std::abs (v + 3.01));
    }
    check ("997 Hz in one channel reads -3.01 LUFS, error in LU", worst, 0.03);
    openwork::Loudness gate;
    gate.prepare (48000);
    std::vector<double> parts (48000 * 20);
    for (size_t i = 0; i < parts.size(); ++i) parts[i] = std::sin (2 * std::numbers::pi * 997 * (double) i / 48000) * (i < parts.size() / 2 ? 0.1 : 0.001);
    const double* both[] { parts.data(), parts.data() };
    gate.process (both, 2, (int) parts.size());
    check ("quiet half is gated out, error in LU", std::abs (gate.whole + 20.0), 0.12);

    // EBU Tech 3342, the first four test signals, and Tech 3341

    using Steps = std::vector<std::pair<double, double>>;
    const auto measure = [] (const Steps& parts2, openwork::Loudness& to)
    {
        to.prepare (48000);
        long long at = 0;
        for (const auto& [db, seconds] : parts2)
        {
            std::vector<double> x ((size_t) (seconds * 48000));
            for (auto& v : x) v = std::pow (10, db / 20) * std::sin (2 * std::numbers::pi * 1000 * (double) at++ / 48000);
            const double* p[] { x.data(), x.data() };
            to.process (p, 2, (int) x.size());
        }
    };
    double wide = 0;
    for (const auto& [list, lu] : std::vector<std::pair<Steps, double>> {
             { { { -20, 20 }, { -30, 20 } }, 10 }, { { { -20, 20 }, { -15, 20 } }, 5 }, { { { -40, 20 }, { -20, 20 } }, 20 }, { { { -50, 20 }, { -35, 20 }, { -20, 20 }, { -35, 20 }, { -50, 20 } }, 15 } })
    {
        openwork::Loudness meter;
        measure (list, meter);
        wide = std::max (wide, std::abs (meter.range - lu));
    }
    check ("loudness range on the EBU test signals, error in LU", wide, 1);
    double off3 = 0;
    for (const auto& list : std::vector<Steps> { { { -36, 10 }, { -23, 60 }, { -36, 10 } }, { { -72, 10 }, { -36, 10 }, { -23, 60 }, { -36, 10 }, { -72, 10 } }, { { -26, 20 }, { -20, 20.1 }, { -26, 20 } } })
    {
        openwork::Loudness meter;
        measure (list, meter);
        off3 = std::max (off3, std::abs (meter.whole + 23.0));
    }
    check ("integrated loudness on the EBU test signals, error in LU", off3, 0.1);
    openwork::Loudness held;
    measure ({ { -30, 4 }, { -20, 4 }, { -30, 6 } }, held);
    check ("highest momentary and short-term are held, error in LU", std::max (std::abs (held.topMomentary + 20.0), std::abs (held.topRecent + 20.0)), 0.1);
    const float before3 = held.whole;
    held.paused = true;
    std::vector<double> late (48000 * 5);
    for (size_t i = 0; i < late.size(); ++i) late[i] = std::sin (0.13 * (double) i);
    const double* louder[] { late.data(), late.data() };
    held.process (louder, 2, (int) late.size());
    check ("pause holds the long readings and lets the short ones move", held.whole == before3 && held.topMomentary < -19 && held.momentary > -1 ? 0 : 1, 0);
    openwork::Loudness calm;
    measure ({ { -23, 20 } }, calm);
    const bool early = calm.settled;
    measure ({ { -23, 40 } }, calm);
    const bool later = calm.settled;
    measure ({ { -30, 40 }, { -10, 8 } }, calm);
    check ("says when the reading has settled, and when not", ! early && later && ! calm.settled ? 0 : 1, 0);

    // Dither

    for (int curve = 0; curve <= openwork::Dither::curves; ++curve)
    {
        openwork::Dither d;
        double bias = 0, power = 0, grid = 0;
        const int n = 200000;
        for (int i = 0; i < n; ++i)
        {
            const double x = 0.3 / 32768, y = d.next (x, 16, curve) * 32768;
            bias += y - 0.3;
            power += (y - 0.3) * (y - 0.3);
            grid = std::max (grid, std::abs (y - std::round (y)));
        }
        check (curve > 0 ? "shaped dither: average error, 16-bit steps" : "plain dither: average error, 16-bit steps", std::abs (bias / n), 0.01);
        check ("  distance from a 16-bit value", grid, 1e-9);
        check ("  noise, 16-bit steps rms", std::sqrt (power / n), std::array { 0.51, 1.2, 2.6, 6.0 }[(size_t) curve]);
    }

    // Dynamics

    {
        openwork::Dynamics d;
        d.prepare (48000);
        std::vector<double> x (48000 * 20);
        for (size_t i = 0; i < x.size(); ++i) x[i] = 0.1 * std::sin (2 * std::numbers::pi * 997 * (double) i / 48000) + (i % 48000 == 0 ? 0.6 : 0);
        const double* p[] { x.data(), x.data() };
        for (size_t at = 0; at < x.size(); at += 1000) { const double* q[] { p[0] + at, p[1] + at }; d.process (q, 2, 1000); }
        check ("dynamics: peak against short-term loudness, error in dB", std::abs (d.middle - (db (d.top) - d.loud.recent)), 0.06);
        check ("  a click of 0.6 on a tone of -20 LUFS reads about 15.6", std::abs (d.middle - 15.6), 0.6);
    }

    // Clipper

    {
        Settings s;
        s.gain = 9;
        s.clip = true;
        s.order = { Kind::clipper, Kind::compressor, Kind::limiter, Kind::high };
        std::vector<double> x (48000 * 3), y;
        const auto run = [&] (const Settings& now, double scale, std::vector<double>& to, int over = 0)
        {
            Master m;
            m.prepare (48000);
            m.set (now, over);
            m.reset();
            to = x;
            for (auto& v : to) v *= scale;
            double* p[] { to.data() };
            m.process (p, nullptr, 1, (int) to.size(), [] (int, double) {});
            return std::pair (m.latency(), m.taken ((int) Kind::clipper));
        };
        const auto level = [&] (const std::vector<double>& v, double hz) { std::complex<double> z = 0; for (int i = 0; i < 48000; ++i) z += v[(size_t) i + 72000] * std::polar (1.0, -2 * std::numbers::pi * hz * i / 48000); return std::abs (z) / 24000; };
        const auto drum = [&] { for (size_t i = 0; i < x.size(); ++i) x[i] = 0.9 * std::sin (2 * std::numbers::pi * 60 * (double) i / 48000) + 0.03 * std::sin (2 * std::numbers::pi * 6000 * (double) i / 48000); };
        check ("clipper: hard at the level, soft below it", std::abs (Clipper::shape (-5, 2, 0) + 2) + std::max (0.0, std::abs (Clipper::shape (9, 2, 0.4)) - 2) + std::abs (Clipper::shape (1.1, 2, 0.4) - 1.1), 0);
        for (int where : { 0, 1, 2 })
        {
            s.clipWhere = where;
            s.removed = false;
            drum();
            const auto [late, cut] = run (s, 1, y);
            openwork::Peaks watch;
            double top = 0, real = 0;
            for (double v : y) { top = std::max (top, std::abs (v)); real = std::max (real, watch.next (v)); }
            check ("  clips the tops by the right amount, error in dB", std::abs (cut - (db (0.9 + (where == 0 ? 0.03 : 0)) + 6 - (where == 0 ? 0 : 1.02))), 0.35);
            check ("  samples over the ceiling, dB", db (top), 1e-9);
            check ("  true peak over the ceiling, dB", db (real), 1e-9);
            auto apart = s;
            apart.removed = true;
            std::vector<double> gone;
            run (apart, 1, gone);
            double worst = 0;
            const double lift = std::pow (10, 9 / 20.0);
            for (size_t i = (size_t) late + 4800; i < x.size(); ++i) worst = std::max (worst, std::abs (gone[i] + y[i] - lift * x[i - (size_t) late]));
            check ("  removed part and output add up", worst, 1e-9);
            run (s, 0.1, y);
            worst = 0;
            for (size_t i = (size_t) late + 4800; i < x.size(); ++i) worst = std::max (worst, std::abs (y[i] - 0.1 * lift * x[i - (size_t) late]));
            check ("  quiet sound passes unchanged, dB", db (worst + 1e-30), -200);
        }
        s.clipWhere = 0;
        s.removed = false;
        s.clipAt = 0;
        run (s, 1, y);
        const double whole = level (y, 6000);
        s.clipWhere = 1;
        run (s, 1, y);
        check ("  apart, a bass drum leaves the highs louder by 2 dB or more", 2 - db (level (y, 6000) / whole), 0);
        std::mt19937 dice (9);
        std::normal_distribution<double> d (0, 0.3);
        for (size_t i = 0; i < x.size(); ++i) x[i] = d (dice) * (i / 6000 % 2 ? 1.5 : 0.3);
        double worst = 0;
        for (int where : { 0, 1, 2 })
            for (int over : { 0, 2 })
            {
                s.clipWhere = where;
                run (s, 1, y, over);
                for (double v : y) worst = std::max (worst, std::abs (v));
            }
        check ("  no sample of white noise passes the ceiling, dB", db (worst), 1e-9);
        Master m;
        m.prepare (48000);
        s.clipWhere = 1;
        m.set (s, 0);
        m.reset();
        double jump = 0, last = 0;
        for (int i = 0; i < 96000; ++i)
        {
            if (i % 480 == 0) { s.clipEdge = 80 + (double) (i / 480 * 37 % 420); m.set (s, 0); }
            double v = 0.9 * std::sin (2 * std::numbers::pi * 60 * i / 48000.0);
            double* p[] { &v };
            m.process (p, nullptr, 1, 1, [] (int, double) {});
            if (i > 4800) jump = std::max (jump, std::abs (v - last));
            last = v;
        }
        check ("  moving the bass edge makes no click", jump, 0.03);
    }

    // Stages

    {
        const auto play = [] (Sound x, const Settings& s, int& late, std::array<double, Master::blocks>* taken = nullptr)
        {
            const auto m = std::make_unique<Master>();
            m->prepare (48000);
            m->set (s, 0);
            m->reset();
            late = m->latency();
            for (size_t i = 0; i < x[0].size(); i += 500)
            {
                double* p[] { x[0].data() + i, x[1].data() + i };
                m->process (p, nullptr, 2, (int) std::min<size_t> (500, x[0].size() - i), [] (int, double) {});
                if (taken != nullptr && i + 500 < x[0].size()) for (int b = 0; b < Master::blocks; ++b) m->taken (b);
            }
            if (taken != nullptr) for (int b = 0; b < Master::blocks; ++b) (*taken)[(size_t) b] = m->taken (b);
            return x;
        };
        const auto noise = [] (double size, int n)
        {
            Sound x;
            std::mt19937 dice (5);
            std::normal_distribution<double> d (0, size);
            for (auto& c : x) c.resize ((size_t) n);
            for (int i = 0; i < n; ++i)
            {
                const double both = d (dice);
                for (auto& c : x) c[(size_t) i] = (both + 0.5 * d (dice)) * (i / 4000 % 2 ? 1.6 : 0.4);
            }
            return x;
        };
        const auto tone = [] (double hz, double left, double right, int n) { Sound x; for (size_t c = 0; c < 2; ++c) { x[c].resize ((size_t) n); for (int i = 0; i < n; ++i) x[c][(size_t) i] = (c == 0 ? left : right) * std::sin (2 * std::numbers::pi * hz * i / 48000.0); } return x; };
        const auto size = [] (const std::vector<double>& v, double hz) { std::complex<double> z = 0; for (size_t i = v.size() - 4800; i < v.size(); ++i) z += v[i] * std::polar (1.0, -2 * std::numbers::pi * hz * (double) i / 48000); return std::abs (z) / 2400; };

        Settings all;
        all.gain = 9;
        all.ceiling = -1;
        all.clip = all.body.on = all.highs.on = true;
        all.clipAt = -1;
        const double roof = std::pow (10, -1 / 20.0), lift = std::pow (10, 9 / 20.0);
        const auto loud = noise (0.2, 12000), quiet = noise (0.0002, 12000);
        double over = -999, between = -999, sum = 0, still = 0, least = 1e9;
        int delays = 0, first = 0;
        std::array<int, 4> turn { 0, 1, 2, 3 };
        Sound usual;
        do
            for (bool limits : { true, false })
            {
                for (size_t i = 0; i < 4; ++i) all.order[i] = (Kind) turn[i];
                all.limit = limits;
                all.removed = false;
                int late = 0;
                const auto y = play (loud, all, late);
                auto gone = all;
                gone.removed = true;
                const auto away = play (loud, gone, late), same = play (quiet, all, late);
                for (size_t c = 0; c < 2; ++c)
                {
                    for (double v : y[c]) over = std::max (over, db (std::abs (v) / roof));
                    between = std::max (between, db (standardPeak (y[c], 0) / roof));
                    for (size_t i = (size_t) late + 4000; i < loud[c].size(); ++i)
                    {
                        sum = std::max (sum, std::abs (y[c][i] + away[c][i] - lift * loud[c][i - (size_t) late]));
                        still = std::max (still, std::abs (same[c][i] - lift * quiet[c][i - (size_t) late]));
                    }
                }
                if (usual[0].empty()) usual = y;
                else if (limits && turn != std::array { 0, 1, 2, 3 })
                {
                    double apart = 0;
                    for (size_t i = 6000; i < y[0].size(); ++i) apart = std::max (apart, std::abs (y[0][i] - usual[0][i]));
                    least = std::min (least, apart);
                }
                if (limits) { if (first == 0) first = late; else delays = std::max (delays, std::abs (late - first)); }
            }
        while (std::next_permutation (turn.begin(), turn.end()));
        check ("stages: 24 orders, limiter on and off: samples over the ceiling, dB", over, 1e-9);
        check ("  true peak over the ceiling, white noise, dB", between, 0.06);
        check ("  removed part and output add up", sum, 1e-9);
        check ("  quiet sound passes unchanged, dB", db (still / 0.0002 + 1e-30), -200);
        check ("  every order sounds different, least difference 0.001", 0.001 - least, 0);
        check ("  delay between orders with the limiter on, samples", delays, 97);

        {
            Settings s;
            s.gain = 6;
            Master m;
            m.prepare (48000);
            m.set (s, 0);
            m.reset();
            double jump = 0, last = 0, top = 0, end = 0;
            openwork::Peaks watch;
            for (int i = 0; i < 48000 * 6; i += 100)
            {
                const int turn = i / 24000;
                if (i % 24000 == 0)
                {
                    s.clip = turn % 2;
                    s.body.on = turn % 3 == 1;
                    s.highs.on = turn % 4 == 2;
                    s.limit = turn % 5 != 3;
                    s.truePeak = turn != 6;
                    if (turn > 5) s.order = { Kind::clipper, Kind::high, Kind::limiter, Kind::compressor };
                    s.style = styles[(size_t) (turn % 8)].style;
                }
                double v[100];
                for (int k = 0; k < 100; ++k) v[k] = 0.9 * std::sin (2 * std::numbers::pi * 100 * (i + k) / 48000.0);
                double* p[] { v };
                m.set (s, turn % 3);
                m.process (p, nullptr, 1, 100, [] (int, double) {});
                for (double x : v) { jump = std::max (jump, std::abs (x - last)); last = x; top = std::max (top, watch.next (x)); end = i > 47000 * 6 ? std::max (end, std::abs (x)) : 0; }
            }
            check ("switching stages, styles and rates while playing: largest step", jump, 0.035);
            check ("  true peak over the ceiling, dB", db (top), 0.02);
            check ("  and the sound is back afterwards", 0.3 - end, 0);
        }

        Settings one;
        one.highs.on = true;
        one.limit = false;
        int late = 0;
        const auto taken = [&] (double hz, double level) { const double a = std::pow (10, level / 20); return db (size (play (tone (hz, a, a, 24000), one, late)[0], hz) / a); };
        one.highs.hertz = 5000;
        one.highs.threshold = -30;
        check ("high limiter: 200 Hz is left alone, dB", std::abs (taken (200, -6)), 0.03);
        check ("  a loud 10 kHz tone loses about 7 dB, error", std::abs (taken (10000, -6) + 7), 0.4);
        check ("  below the threshold nothing happens, dB", std::abs (taken (10000, -36)), 1e-6);
        one.highs.relative = true;
        one.highs.range = 9;
        check ("  relative: the same at any level, difference in dB", std::abs (taken (10000, -6) - taken (10000, -40)), 0.01);
        check ("  relative: highs alone lose 4.9 dB at a range of 9 dB, error", std::abs (taken (10000, -6) + 4.9), 0.35);
        check ("  relative: bass alone loses nothing, dB", std::abs (taken (100, -6)), 0.01);

        double leak = 1e-30, moved = 99;
        for (auto k : { Kind::compressor, Kind::high, Kind::clipper })
        {
            Settings p;
            p.limit = false;
            p.body.on = k == Kind::compressor;
            p.highs.on = k == Kind::high;
            p.clip = k == Kind::clipper;
            p.body.apart = p.highs.apart = p.clipApart = true;
            p.clipAt = -12;
            p.body.threshold = p.highs.threshold = -24;
            const double hz = k == Kind::high ? 12000 : 500;
            auto x = tone (hz, 0.7, -0.7, 24000);
            const auto centre = tone (300, 0.02, 0.02, 24000);
            for (size_t c = 0; c < 2; ++c) for (size_t i = 0; i < x[c].size(); ++i) x[c][i] += centre[c][i];
            const auto y = play (x, p, late);
            std::vector<double> middle (y[0].size());
            for (size_t i = 0; i < middle.size(); ++i) middle[i] = (y[0][i] + y[1][i]) / 2;
            leak = std::max (leak, std::abs (db (size (middle, 300) / 0.02)));
            moved = std::min (moved, -db (size (y[0], hz) / 0.7));
        }
        check ("  middle and sides apart: loud sides leave the middle alone, dB", leak, 0.01);
        check ("    while the sides come down by 2 dB or more", 2 - moved, 0);

        double wrong = 0;
        for (auto k : { Kind::compressor, Kind::high, Kind::clipper })
        {
            Settings p;
            p.gain = 3;
            p.limit = false;
            p.order = { k == Kind::compressor ? k : Kind::compressor, k == Kind::compressor ? Kind::high : k == Kind::high ? k : Kind::high, Kind::clipper, Kind::limiter };
            p.body.on = k == Kind::compressor;
            p.highs.on = k == Kind::high;
            p.clip = k == Kind::clipper;
            p.clipAt = 0;
            const auto x = noise (0.08, 12000);
            const auto y = play (x, p, late);
            p.hear = (int) k;
            const auto h = play (x, p, late);
            const double raise = std::pow (10, 3 / 20.0);
            for (size_t i = (size_t) late + 4000; i < x[0].size(); ++i)
                if (std::abs (y[0][i]) < 0.7) wrong = std::max (wrong, std::abs (h[0][i] - (raise * x[0][i - (size_t) late] - y[0][i])));
        }
        check ("  hearing one stage gives what it takes away, dB", db (wrong + 1e-30), -30);

        Settings bare;
        bare.gain = 6;
        bare.limit = false;
        std::array<double, Master::blocks> deep {};
        const auto caught = play (tone (1000, 0.9, 0.9, 24000), bare, late, &deep);
        check ("limiter off: the ceiling takes what is over, error in dB", std::abs (deep[4] - (6 + db (0.9))), 0.1);
        check ("  and holds the peaks, dB over", db (standardPeak (caught[0], 0)), 0.02);
        bare.gain = 0;
        bare.body.on = true;
        bare.body.threshold = -20;
        play (tone (1000, 0.9, 0.9, 48000), bare, late, &deep);
        check ("compressor stage: 2:1 over -20 dB, error in dB", std::abs (deep[0] - (20 + db (0.9)) / 2), 0.4);
    }

    // Bands

    {
        const auto tones = [] (double bass, double highs, int n) { Sound x; for (auto& c : x) { c.resize ((size_t) n); for (int i = 0; i < n; ++i) c[(size_t) i] = bass * std::sin (2 * std::numbers::pi * 60 * i / 48000.0) + highs * std::sin (2 * std::numbers::pi * 9000 * i / 48000.0); } return x; };
        const auto play = [] (Sound x, const Settings& s, int& late, int doublings = 0)
        {
            const auto m = std::make_unique<Master>();
            m->prepare (48000);
            m->set (s, doublings);
            m->reset();
            late = m->latency();
            for (size_t i = 0; i < x[0].size(); i += 500)
            {
                double* p[] { x[0].data() + i, x[1].data() + i };
                m->process (p, nullptr, 2, (int) std::min<size_t> (500, x[0].size() - i), [] (int, double) {});
            }
            return x;
        };
        const auto size = [] (const std::vector<double>& v, double hz) { std::complex<double> z = 0; for (size_t i = v.size() - 9600; i < v.size(); ++i) z += v[i] * std::polar (1.0, -2 * std::numbers::pi * hz * (double) i / 48000); return std::abs (z) / 4800; };
        double over = -999, between = -999, sum = 0, still = 0, spare = 99;
        for (const auto& style : styles)
            for (bool real : { true, false })
            {
                Settings s;
                s.gain = 6;
                s.style = style.style;
                s.share = 1;
                s.truePeak = real;
                int late = 0;
                const auto drum = tones (0.9, 0.03, 24000), loud = noise (24000, 0.25, 7), quiet = noise (24000, 0.0002, 7);
                const auto low = play (drum, s, late);
                spare = std::min (spare, db (size (low[0], 9000) / 0.03) - db (size (low[0], 60) / 0.9));
                const auto y = play (loud, s, late), same = play (quiet, s, late);
                s.removed = true;
                const auto away = play (loud, s, late);
                const double lift = std::pow (10, 6 / 20.0);
                for (size_t i = (size_t) late + 9600; i < y[0].size(); ++i)
                {
                    over = std::max (over, db (y[0][i]));
                    sum = std::max (sum, std::abs (y[0][i] + away[0][i] - lift * loud[0][i - (size_t) late]));
                    still = std::max (still, std::abs (same[0][i] - lift * quiet[0][i - (size_t) late]));
                }
                if (real) between = std::max (between, db (standardPeak (y[0], 0)));
            }
        check ("bands, all styles: samples over the ceiling, dB", over, 1e-9);
        check ("  true peak over the ceiling, white noise, dB", between, 0.06);
        check ("  removed part and output add up", sum, 1e-9);
        check ("  quiet sound passes unchanged, dB", db (still / 0.0002 + 1e-30), -200);
        check ("  a loud bass leaves the highs alone, at least 4 dB between them", 4 - spare, 0);
        {
            Settings s;
            s.gain = 9;
            s.share = 1;
            s.steady = true;
            Chain c;
            c.prepare (48000);
            c.set (s, 0);
            c.reset();
            auto x = tones (0.9, 0.05, 48000);
            double* p[] { x[0].data(), x[1].data() };
            c.process (p, nullptr, 2, 48000, [] (int, double) {});
            double deep = 0;
            for (int k = 0; k < Settings::ranges; ++k) deep = std::max (deep, c.cutOf (k));
            s.steady = false;
            s.truePeak = false;
            double most = 0;
            for (double hz : { 5987.0, 9973.0 })
            {
                c.set (s, 0);
                c.reset();
                Sound y { std::vector<double> (96000), std::vector<double> (96000) };
                for (size_t i = 0; i < y[0].size(); ++i) y[0][i] = y[1][i] = 0.9 * std::sin (2 * std::numbers::pi * hz * (double) i / 48000);
                double* q[] { y[0].data(), y[1].data() };
                c.process (q, nullptr, 2, 96000, [] (int, double) {});
                for (auto& v : y) v.erase (v.begin(), v.begin() + 48000);
                most = std::max (most, db (standardPeak (y[0], 0)));
            }
            check ("  with True peak off, tones between the samples over the ceiling, dB", most, 0.1);
            check ("  no range falls by more than 1.25 times what the peak needs, dB", deep, 1.25 * (9 + db (0.95)) + 0.01);
        }
        Settings s;
        s.gain = 6;
        s.share = 1;
        Master m;
        m.prepare (48000);
        m.set (s, 0);
        m.reset();
        double jump = 0, last = 0;
        for (int i = 0; i < 96000; ++i)
        {
            if (i % 480 == 0) { const int k = i / 480; s.edges = { 80.0 + k * 37 % 300, 300.0 + k * 91 % 900, 1000.0 + k * 311 % 3500, 4000.0 + k * 911 % 9000 }; s.share = 0.1 + 0.01 * (k * 13 % 90); m.set (s, 0); }
            double v = 0.9 * std::sin (2 * std::numbers::pi * 60 * i / 48000.0);
            double* p[] { &v };
            m.process (p, nullptr, 1, 1, [] (int, double) {});
            if (i > 4800) jump = std::max (jump, std::abs (v - last));
            last = v;
        }
        check ("  moving the edges and the amount makes no click", jump, 0.03);
    }

    // Middle and sides, focus, high rates, distortion

    {
        const auto play = [] (Sound x, const Settings& s, int& late, int doublings = 0)
        {
            const auto m = std::make_unique<Master>();
            m->prepare (48000);
            m->set (s, doublings);
            m->reset();
            late = m->latency();
            for (size_t i = 0; i < x[0].size(); i += 500)
            {
                double* p[] { x[0].data() + i, x[1].data() + i };
                m->process (p, nullptr, 2, (int) std::min<size_t> (500, x[0].size() - i), [] (int, double) {});
            }
            return x;
        };
        const auto size = [] (const std::vector<double>& v, double hz) { std::complex<double> z = 0; for (size_t i = v.size() - 9600; i < v.size(); ++i) z += v[i] * std::polar (1.0, -2 * std::numbers::pi * hz * (double) i / 48000); return std::abs (z) / 4800; };
        const auto mix = [] (double middle, double fm, double side, double fs) { Sound x; for (size_t c = 0; c < 2; ++c) { x[c].resize (24000); for (int i = 0; i < 24000; ++i) x[c][(size_t) i] = middle * std::sin (2 * std::numbers::pi * fm * i / 48000.0) + (c == 0 ? side : -side) * std::sin (2 * std::numbers::pi * fs * i / 48000.0); } return x; };
        int late = 0;
        double over = -999, between = -999, sum = 0, still = 0;
        for (double share : { 0.0, 1.0 })
        {
            Settings s;
            s.gain = 6;
            s.apart = true;
            s.share = share;
            const auto y = play (mix (0.05, 500, 0.9, 200), s, late);
            check ("middle and sides: loud sides leave the middle alone, dB", std::abs (db ((size (y[0], 500)) / 0.05) - 6), 0.75);
            const auto loud = noise (24000, 0.25, 11), quiet = noise (24000, 0.0002, 11);
            const auto a = play (loud, s, late), b = play (quiet, s, late);
            s.removed = true;
            const auto away = play (loud, s, late);
            for (size_t c = 0; c < 2; ++c)
            {
                between = std::max (between, db (standardPeak (a[c], 0)));
                for (size_t i = (size_t) late + 9600; i < a[c].size(); ++i)
                {
                    over = std::max (over, db (a[c][i]));
                    sum = std::max (sum, std::abs (a[c][i] + away[c][i] - std::pow (10, 0.3) * loud[c][i - (size_t) late]));
                    still = std::max (still, std::abs (b[c][i] - std::pow (10, 0.3) * quiet[c][i - (size_t) late]));
                }
            }
        }
        check ("  samples over the ceiling, dB", over, 1e-9);
        check ("  true peak over the ceiling, white noise, dB", between, 0.06);
        check ("  removed part and output add up", sum, 1e-9);
        check ("  quiet sound passes unchanged, dB", db (still / 0.0002 + 1e-30), -200);

        Settings f;
        f.gain = 6;
        f.share = 1;
        std::array<double, 3> bass {}, voice {};
        for (int i = 0; i < 3; ++i)
        {
            f.focus = i - 1;
            const auto y = play (mix (0.5, 60, 0, 1), f, late);
            auto x = mix (0.5, 60, 0, 1);
            const auto v = mix (0.5, 1500, 0, 1);
            for (size_t c = 0; c < 2; ++c) for (size_t k = 0; k < x[c].size(); ++k) x[c][k] += v[c][k];
            const auto z = play (x, f, late);
            bass[(size_t) i] = db (size (z[0], 60) / 0.5);
            voice[(size_t) i] = db (size (z[0], 1500) / 0.5);
        }
        check ("focus: to the right the middle stays forward, by 1 dB or more", 1 - (voice[2] - voice[1]), 0);
        check ("  to the left the bass does", 1 - (bass[0] - bass[1]), 0);

        double wrong = 0, top = -999;
        for (size_t k = 0; k < styles.size(); ++k)
        {
            const int d = k % 2 == 0 ? 5 : 4;
            Settings s;
            s.gain = 6;
            s.style = styles[k].style;
            const auto x = noise (9000, 0.25, 3), q = noise (9000, 0.0002, 3);
            const auto y = play (x, s, late, d), z = play (q, s, late, d);
            for (size_t i = (size_t) late + 4800; i < y[0].size(); ++i) { top = std::max (top, db (y[0][i])); wrong = std::max (wrong, std::abs (z[0][i] - std::pow (10, 0.3) * q[0][i - (size_t) late])); }
        }
        check ("16x and 32x: samples over the ceiling, dB", top, 1e-9);
        check ("  quiet sound passes unchanged, dB", db (wrong / 0.0002 + 1e-30), -200);

        Damage meter;
        std::vector<float> in (Damage::length), out (Damage::length), clean (Damage::length);
        for (int i = 0; i < Damage::length; ++i)
        {
            const double x = 0.5 * std::sin (2 * std::numbers::pi * 210.9375 * i / 48000), extra = 0.5 * std::sin (2 * std::numbers::pi * 3000 * i / 48000);
            in[(size_t) i] = (float) (x + extra);
            clean[(size_t) i] = (float) (0.4 * x + 0.9 * extra);
            out[(size_t) i] = (float) (0.4 * x + 0.02 * std::sin (2 * std::numbers::pi * 421.875 * i / 48000) + 0.9 * extra);
        }
        const std::array<double, 4> edges { 120, 600, 2500, 8000 };
        const auto none = meter.read (in.data(), clean.data(), 48000, edges), some = meter.read (in.data(), out.data(), 48000, edges);
        check ("distortion: volume changes per range read as none", std::max (none[1], none[3]), 1e-3);
        check ("  a tenth of an added tone reads 10 %, error", std::abs (some[1] - 0.1), 0.003);

        for (double rate : { 96000.0, 192000.0 })
            for (int curve = 1; curve <= 3; ++curve)
            {
                openwork::Dither d;
                d.tune (rate);
                const int n = 1 << 16;
                double power = 0, heard = 0;
                std::vector<std::complex<double>> w ((size_t) n);
                for (int i = 0; i < n; ++i) { const double v = d.next (0.3 / 32768, 16, curve) * 32768 - 0.3; power += v * v; w[(size_t) i] = v; }
                openwork::Fft fft (n);
                fft.forward (w.data());
                for (int i = (int) (2000 * n / rate); i < (int) (5000 * n / rate); ++i) heard += std::norm (w[(size_t) i]);
                const double plain = 0.25 * n * (int) (3000 * n / rate);
                check ("dither at 96 and 192 kHz: noise from 2 to 5 kHz against plain, dB", 10 * std::log10 (heard / plain), std::array { 0.0, -9.0, -16.0, -21.0 }[(size_t) curve]);
                check ("  all noise together against plain, dB", 10 * std::log10 (power / n / 0.25), 8);
            }
    }

    // Steady bass and sidechain

    {
        const auto tone = [] (double hz, double size, double rate, int n) { Sound x; for (auto& c : x) { c.resize ((size_t) n); for (int i = 0; i < n; ++i) c[(size_t) i] = size * std::sin (2 * std::numbers::pi * hz * i / rate); } return x; };
        const auto harmonics = [] (const std::vector<double>& x, double hz, double rate, int from, int n)
        {
            double sum = 0, first = 0;
            for (int h = 1; h <= 10; ++h)
            {
                double a = 0, b = 0;
                for (int i = from; i < from + n; ++i) { a += x[(size_t) i] * std::cos (2 * std::numbers::pi * hz * h * i / rate); b += x[(size_t) i] * std::sin (2 * std::numbers::pi * hz * h * i / rate); }
                (h == 1 ? first : sum) += a * a + b * b;
            }
            return 10 * std::log10 (sum / first + 1e-30);
        };
        Settings firm;
        firm.gain = 6;
        firm.steady = true;
        double dirt = -999, over = 0;
        for (const auto& style : styles)
            for (double hz : { 40.0, 60.0, 100.0 })
            {
                firm.style = style.style;
                const auto y = run (tone (hz, 0.9, 48000, 144000), firm, 48000);
                dirt = std::max (dirt, harmonics (y[0], hz, 48000, 96000, 48000));
                over = std::max (over, standardPeak (y[0], 0));
            }
        check ("steady bass: harmonics of 40, 60 and 100 Hz, dB", dirt, -110);
        check ("steady bass: true peak over the ceiling, dB", db (over), 0.05);

        const auto chain = [] (Sound x, const Sound* key, const Settings& s, double rate, int doublings, int& late)
        {
            Chain c;
            c.prepare (rate);
            c.set (s, doublings);
            c.reset();
            late = c.latency();
            for (size_t i = 0; i < x[0].size(); i += 256)
            {
                double* p[] { x[0].data() + i, x[1].data() + i };
                const double* k[] { key != nullptr ? (*key)[0].data() + i : nullptr, key != nullptr ? (*key)[1].data() + i : nullptr };
                c.process (p, key != nullptr ? k : nullptr, 2, (int) std::min<size_t> (256, x[0].size() - i), [] (int, double) {});
            }
            return x;
        };
        int late = 0;
        Settings duck;
        duck.style = styles[0].style;
        duck.truePeak = false;
        for (int doublings : { 0, 2 })
        {
            const auto low = tone (1000, 0.05, 48000, 48000), key = tone (1000, 2, 48000, 48000);
            const auto y = chain (low, &key, duck, 48000, doublings, late), still = chain (low, nullptr, duck, 48000, doublings, late);
            double loud = 0, same = 0;
            for (size_t i = 24000; i < 47000; ++i) { loud = std::max (loud, std::abs (y[0][i])); same = std::max (same, std::abs (still[0][i])); }
            check ("sidechain 6 dB over turns the sound down by 6 dB, error", std::abs (db (loud / same) + 6.02), 0.1);
        }

        // Oversampling

        for (double rate : { 44100.0, 48000.0, 96000.0 })
            for (int doublings : { 1, 2, 3 })
            {
                Settings s;
                const auto x = tone (997, 0.5, rate, 30000);
                const auto y = chain (x, nullptr, s, rate, doublings, late);
                double gap = 0;
                for (size_t i = 8000; i < 29000; ++i) gap = std::max (gap, std::abs (y[0][i] - x[0][i - (size_t) late]));
                check ("oversampling leaves quiet sound alone and reports its delay", gap, 1e-5);
            }
        double above = 0, left = 0, samples = 0, soft = 0;
        for (const auto& style : styles)
            for (int doublings : { 1, 2, 3 })
            {
                Settings s;
                s.gain = 9;
                s.look = 0.1;
                s.style = style.style;
                const auto x = noise (24000, 0.3, 31);
                const auto y = chain (x, nullptr, s, 48000, doublings, late);
                for (const auto& c : y) above = std::max (above, standardPeak (c, 0));
                for (const auto& c : y) for (double v : c) samples = std::max (samples, std::abs (v));
                auto dark = x;
                for (auto& c : dark) for (size_t i = 1; i < c.size(); ++i) c[i] = 0.75 * c[i - 1] + 0.45 * c[i];
                for (const auto& c : chain (dark, nullptr, s, 48000, doublings, late)) soft = std::max (soft, standardPeak (c, 0));
                s.removed = true;
                const auto z = chain (x, nullptr, s, 48000, doublings, late);
                for (size_t i = 3000; i < 24000; ++i) left = std::max (left, std::abs (y[0][i] + z[0][i] - x[0][i - (size_t) late] * std::pow (10, 9.0 / 20)));
            }
        check ("oversampled samples over the ceiling, dB", db (samples), 1e-9);
        check ("oversampled true peak over the ceiling, falling spectrum, dB", db (soft), 0.02);
        check ("oversampled true peak over the ceiling, white noise 9 dB over, dB", db (above), 0.06);
        check ("oversampled removed part and output add up", left, 1e-9);
    }

    // Rest in silence changes nothing

    {
        double apart = 0, missed = 0, worked = 0;
        for (size_t style = 0; style < styles.size(); ++style)
            for (int doublings : { 0, 2 })
            {
                Settings s;
                s.gain = 9;
                s.release = 1;
                s.automatic = style % 2 == 0;
                s.style = styles[style].style;
                auto rests = std::make_unique<Master>(), wakes = std::make_unique<Master>();
                wakes->stayAwake (true);
                for (auto* m : { rests.get(), wakes.get() }) { m->prepare (48000); m->set (s, doublings); m->reset(); }
                auto x = noise (48000 * 14, 0.3, (unsigned) style + 90);
                for (auto& c : x) std::fill (c.begin() + 48000, c.begin() + 48000 * 13, 0);
                auto y = x;
                bool rested = false;
                for (size_t i = 0; i + 250 <= x[0].size(); i += 250)
                {
                    if (i == 48000 * 11) { s.gain = 4; for (auto* m : { rests.get(), wakes.get() }) m->set (s, doublings); }
                    double *a[] { x[0].data() + i, x[1].data() + i }, *b[] { y[0].data() + i, y[1].data() + i };
                    std::vector<double> down (250);
                    rests->process (a, nullptr, 2, 250, [&] (int n, double d) { down[(size_t) n] = d; });
                    wakes->process (b, nullptr, 2, 250, [&] (int n, double d) { apart = std::max (apart, std::abs (d - down[(size_t) n])); });
                    rested = rested || rests->resting();
                    if (wakes->resting()) ++worked;
                }
                if (! rested || rests->resting()) ++missed;
                for (size_t c = 0; c < 2; ++c) for (size_t i = 0; i < x[c].size(); ++i) apart = std::max (apart, std::abs (x[c][i] - y[c][i]));
            }
        check ("resting in silence, difference to one that never rests", apart, 0);
        check ("limiters that did not rest or did not wake", missed + worked, 0);
    }

    // Speed

    auto minute = noise (48000 * 20, 0.3, 11);
    Limiter fast;
    fast.prepare (48000);
    ear.removed = false;
    fast.set (ear);
    const auto start = std::chrono::steady_clock::now();
    for (size_t i = 0; i + 256 <= minute[0].size(); i += 256)
    {
        double* p[] { minute[0].data() + i, minute[1].data() + i };
        fast.process (p, 2, 256);
    }
    check ("time, percent of one core", std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count() / 20 * 100, 6);
    return good ? 0 : 1;
}
