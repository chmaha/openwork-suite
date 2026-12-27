#include "Pace.h"
#include "Dynamics.h"
#include "Ride.h"
#include <chrono>
#include <cstdio>
#include <functional>

using namespace openwork;
using namespace openwork::rider;

static bool good = true;
static void check (const char* name, bool ok) { good = good && ok; std::printf ("%-4s %s\n", ok ? "ok" : "FAIL", name); }

using Wave = std::function<double (int channel, long long at)>;

static Record hear (double rate, double seconds, const Wave& wave, long long from = 0, const std::vector<double>& weights = { 1, 1 }, int block = 480)
{
    Record r;
    auto rec = std::make_unique<Recorder>();
    rec->prepare (rate, weights);
    std::vector<std::vector<double>> part (weights.size(), std::vector<double> ((size_t) block));
    std::vector<const double*> p;
    for (auto& v : part) p.push_back (v.data());
    const auto n = (long long) (seconds * rate);
    for (long long at = 0; at < n; at += block)
    {
        const int count = (int) std::min<long long> (block, n - at);
        for (size_t c = 0; c < part.size(); ++c) for (int i = 0; i < count; ++i) part[c][(size_t) i] = wave ((int) c, at + i);
        rec->process (p.data(), (int) part.size(), count, from + at, [&] (const Level& l) { r.add (l); });
    }
    return r;
}

int main()
{
    const double pi = std::numbers::pi;
    const auto music = [pi] (double rate) -> Wave
    {
        return [=] (int c, long long i)
        {
            const double t = (double) i / rate, swell = 0.02 + 0.25 * std::pow (std::sin (t * 0.21), 4) + 0.5 * std::exp (-std::pow ((t - 31) * 2.5, 2));
            return swell * (std::sin (2 * pi * 220 * t) + 0.5 * std::sin (2 * pi * 1330 * t + c) + 0.2 * std::sin (2 * pi * 5000 * t)) * 0.6;
        };
    };
    for (double rate : { 44100.0, 48000.0, 96000.0, 11025.0 })
    {
        const auto wave = music (rate);
        const auto r = hear (rate, 45, wave);
        const auto m = measure (r);
        auto d = std::make_unique<Dynamics>();
        d->prepare (rate);
        std::vector<double> x[2];
        for (long long i = 0; i < (long long) (45 * rate); ++i) for (int c = 0; c < 2; ++c) x[c].push_back (wave (c, i));
        const double* p[] { x[0].data(), x[1].data() };
        d->process (p, 2, (int) x[0].size());
        const double want[] { d->loud.whole, d->loud.topRecent, d->loud.topMomentary, 20 * std::log10 (d->top.load()) };
        double worst = 0;
        for (size_t i = 0; i < aims; ++i) worst = std::max (worst, std::abs (m[i] - want[i]));
        std::printf ("     %.0f: %.2f %.2f %.2f %.2f, off by %.3f\n", rate, m[0], m[1], m[2], m[3], worst);
        check ("the four readings agree with the meter", worst < 0.05 && r.size() == 4500);
    }
    const double rate = 48000;
    const auto wave = music (rate);
    const auto whole = hear (rate, 45, wave, 48000 * 100);
    {
        bool exact = true, kept = true;
        for (int a = 0; a < aims; ++a)
        {
            const double now = measure (whole)[(size_t) a];
            for (double step : { -31.0, -12.0, -3.0, 0.0 })
            {
                const auto f = fit (whole, (Aim) a, now + step, 20);
                exact = exact && f.any && std::abs (f.after[(size_t) a] - now - step) < 0.01 && std::abs (f.missing()) < 1e-9;
            }
            const auto f = fit (whole, (Aim) a, now + 20, -1);
            kept = kept && std::abs (f.after[truePeak] + 1) < 1e-6 && f.missing() > 1 && ! f.above.empty();
        }
        check ("each of the four can be reached", exact);
        check ("nothing passes the ceiling, and it says what is missing", kept);
        const auto f = fit (whole, integrated, measure (whole)[integrated] + 4, measure (whole)[truePeak]);
        std::printf ("     %zu in the way, first at %.2f s, %.2f dB over\n", f.above.size(), f.above.empty() ? 0.0 : f.above[0].slot / 100.0, f.above.empty() ? 0.0 : f.above[0].over);
        check ("the one hit in the way is found at its place", f.above.size() == 1 && std::abs (f.above[0].slot / 100.0 - 131) < 0.2 && std::abs (f.above[0].over - 4) < 0.05);
        std::vector<double> x[2];
        for (long long i = 0; i < 45 * 48000; ++i) for (int c = 0; c < 2; ++c) x[c].push_back (wave (c, i) * std::pow (10, f.gain / 20));
        const double* p[] { x[0].data(), x[1].data() };
        auto d = std::make_unique<Dynamics>();
        d->prepare (rate);
        d->process (p, 2, (int) x[0].size());
        check ("the sound turned by it measures as promised", std::abs (d->loud.whole - f.after[integrated]) < 0.03 && std::abs (20 * std::log10 (d->top.load()) - f.after[truePeak]) < 0.01);
    }
    {
        const auto late = hear (rate, 20, [&] (int c, long long i) { return wave (c, i + 25 * 48000); }, 48000 * 125);
        auto both = late;
        const auto early = hear (rate, 25.5, wave, 48000 * 100);
        for (int i = 0; i < early.size(); ++i) both.add ({ early.first + i, early.power[(size_t) i], early.peak[(size_t) i] });
        double worst = 0;
        for (size_t i = 0; i < aims; ++i) worst = std::max (worst, std::abs (measure (both)[i] - measure (whole)[i]));
        std::printf ("     off by %.3f\n", worst);
        check ("parts may be heard in any order, and twice", both.first == whole.first && both.size() == whole.size() && worst < 0.03 && std::abs (both.seconds() - 45) < 0.03);
        const auto uneven = hear (rate, 45, wave, 48000 * 100, { 1, 1 }, 333);
        check ("the block size changes nothing", uneven.power == whole.power && uneven.peak == whole.peak);
        const auto odd = hear (rate, 45, [&] (int c, long long i) { return wave (c, i); }, 48000 * 100 + 77);
        check ("a start between two steps leaves that step out", odd.first == 10001 && odd.size() == 4499);
        const auto before = hear (rate, 10, wave, -48000 * 5);
        check ("a song may start before zero", before.first == -500 && before.size() == 1000);
        Record gap = early;
        gap.add ({ 20000, 0.01f, 0.1f });
        check ("a gap counts as not heard", gap.size() == 10001 && std::abs (gap.seconds() - early.seconds() - 0.01) < 1e-9 && course (gap, 1000)[600] < -199);
        gap.add ({ 2000000000, 1, 1 });
        gap.add ({ -2000000000, 1, 1 });
        check ("far away places are ignored", gap.size() == 10001);
    }
    {
        const auto packed = whole.pack();
        const auto back = Record::unpack (whole.first, packed);
        double worst = 0;
        for (size_t i = 0; i < aims; ++i) worst = std::max (worst, std::abs (measure (back)[i] - measure (whole)[i]));
        std::printf ("     %zu numbers, off by %.4f\n", packed.size(), worst);
        check ("it can be saved and opened again", back.size() == whole.size() && back.first == whole.first && back.seconds() == whole.seconds() && worst < 0.006);
        bool sizes = true;
        for (int n = 1; n < 45; ++n)
        {
            Record r;
            for (int i = 0; i < n; ++i) r.add ({ i, 0.1f, 0.5f });
            sizes = sizes && Record::unpack (0, r.pack()).size() == n;
        }
        check ("at any length", sizes && Record::unpack (0, { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 }).empty() && Record::unpack (0, {}).empty());
    }
    {
        const auto silence = hear (rate, 5, [] (int, long long) { return 0.0; });
        check ("silence changes nothing", ! fit (silence, integrated, -20, -1).any && fit (silence, truePeak, -1, -1).gain == 0 && ! fit ({}, integrated, -20, -1).any);
        const auto quiet = hear (rate, 20, [&] (int c, long long i) { return wave (c, i) * 0.003; });
        const auto f = fit (quiet, integrated, -23, -1);
        check ("very quiet music is lifted the whole way", f.any && std::abs (f.after[integrated] + 23) < 0.02);
        const auto five = hear (rate, 5, [&] (int c, long long i) { return c == 3 ? 0.9 * std::sin (2 * pi * 40 * (double) i / rate) : c == 5 ? 0.1 * std::sin (2 * pi * 1000 * (double) i / rate) : 0.0; }, 0, { 1, 1, 1, 0, 1.41, 1.41 });
        const auto m = measure (five);
        check ("the LFE counts for peaks, not for loudness", std::abs (m[truePeak] - 20 * std::log10 (0.9)) < 0.05 && std::abs (m[integrated] - (-23.01 + 1.49)) < 0.1);
    }
    {
        // Quiet, then a loud passage at 60 s, a hit at 110 s with a long tail, silence at the end
        const auto wave = [pi] (int c, long long i)
        {
            const double t = (double) i / 48000, loud = t > 60 && t < 80 ? 0.35 : 0.03, hit = t > 110 ? 0.75 * std::exp (-(t - 110) / 2.5) : 0;
            return t > 140 ? 0.0002 * std::sin (2 * pi * 300 * t) : (loud * (1 + 0.2 * std::sin (t * 1.7)) * std::sin (2 * pi * 440 * t + c) + hit * std::sin (2 * pi * 200 * t));
        };
        const auto r = hear (rate, 160, wave, 480000);
        Ride s;
        s.amount = 0.5;
        s.fall = 0.25;
        s.rise = 0.12;
        const auto p = path (r, s);
        double up = 0, down = 0, wrong = 0;
        const auto recent = [&] (int k) { double t = 0; for (int i = std::max (0, (k + 1) * 10 - 300); i < (k + 1) * 10; ++i) t += r.power[(size_t) i]; return t; };
        for (size_t k = 1; k < p.size(); ++k)
        {
            const double d = p[k] - p[k - 1];
            up = std::max (up, d * 10);
            down = std::max (down, -d * 10);
            if (k >= 32 && recent ((int) k - 1) < recent ((int) k - 2) * (1 - 1e-7)) wrong = std::max (wrong, d);
        }
        const auto [least, most] = std::minmax_element (p.begin(), p.end());
        std::printf ("     %.1f to %.1f dB, up %.3f, down %.3f dB/s, 10 s before the loud part %.1f, at it %.1f\n", *least, *most, up, down, at (p, 500), at (p, 600));
        check ("the ride keeps its limits", *most <= s.up + 1e-4 && *least >= -s.down - 1e-4 && up <= s.rise + 1e-3 && down <= s.fall + 1e-3);
        check ("it never rises while the sound falls", wrong < 1e-4);
        check ("it is down before the loud part begins", at (p, 600) < at (p, 300) - 3 && at (p, 600) < *std::min_element (p.begin() + 600, p.begin() + 800) + 0.3);
        bool reached = true;
        for (int a = 0; a < aims; ++a)
        {
            const double goal[] { -23, -17, -16, -3 };
            const auto f = ride (r, (Aim) a, goal[a], -1, s);
            reached = reached && f.any && std::abs (f.after[(size_t) a] - goal[a]) < 0.05;
        }
        check ("each of the four can be reached by riding", reached);
        {
            Dynamics d;
            d.prepare (rate);
            std::vector<double> x[2];
            for (long long i = 0; i < 160 * 48000; ++i) for (int c = 0; c < 2; ++c) x[c].push_back (wave (c, i));
            const double* q[] { x[0].data(), x[1].data() };
            for (size_t i = 0; i < x[0].size(); i += 480) { const double* w[] { q[0] + i, q[1] + i }; d.process (w, 2, 480); }
            const auto f = ride (r, integrated, -20, -1, s);
            std::printf ("     loudness range %.2f, the meter says %.2f, after the ride %.2f\n", f.rangeBefore, (double) d.loud.range, f.rangeAfter);
            check ("the loudness range agrees with the meter, and the ride makes it smaller", std::abs (f.rangeBefore - d.loud.range) < 0.15 && f.rangeAfter < f.rangeBefore - 0.5);
            check ("one volume leaves it as it is", std::abs (fit (r, integrated, -20, -1).rangeAfter - f.rangeBefore) < 1e-6);
        }
        double off = 0;
        for (double goal = -24; goal < -9; goal += 0.5) off = std::max (off, std::abs (ride (r, integrated, goal, -1, s).after[integrated] - goal));
        std::printf ("     31 targets, off by %.3f at most\n", off);
        check ("it settles on every target", off < 0.03);
        const auto f = ride (r, integrated, -11.5, -1, s);
        const bool single = f.above.size() == 1 && std::abs (f.above[0].slot - 1000 - 11000) < 60;
        std::printf ("     %zu peaks, the first %.2f dB, turned down by %.2f, true peak %.2f, loudness %.2f\n", f.above.size(), f.above.empty() ? 0 : f.above[0].over, f.above.empty() ? 0 : f.above[0].done, f.after[truePeak], f.after[integrated]);
        check ("the hit is turned down to the ceiling", single && f.above[0].done > 0.2 && f.after[truePeak] < -0.98);
        {
            const auto quiet = [&] (double t) { return at (f.curve, t * 10) - at (path (r, s), t * 10) - f.gain; };
            double rises = 0;
            for (double t = 110.6; t < 116; t += 0.1) rises = std::max (rises, quiet (t + 0.1) - quiet (t));
            check ("and stays down while its tail dies away", rises < 1e-3 && std::abs (quiet (139)) < 0.02);
        }
        auto sound = std::vector<std::vector<double>> (2);
        for (long long i = 0; i < 160 * 48000; ++i) for (int c = 0; c < 2; ++c) sound[(size_t) c].push_back (wave (c, i) * std::pow (10, (at (f.curve, (double) i / 4800) - dip (f.quick, (double) i / 480)) / 20));
        const double* q[] { sound[0].data(), sound[1].data() };
        auto d = std::make_unique<Dynamics>();
        d->prepare (rate);
        d->process (q, 2, (int) sound[0].size());
        std::printf ("     played: %.3f of %.3f LUFS, %.3f of %.3f dBTP\n", (double) d->loud.whole, f.after[integrated], 20 * std::log10 (d->top.load()), f.after[truePeak]);
        const auto exact = measure (hear (rate, 160, [&] (int c, long long i) { return sound[(size_t) c][(size_t) i]; }));
        std::printf ("     measured in the same way: %.3f\n", exact[integrated]);
        check ("the ridden sound measures as promised", std::abs (exact[integrated] - f.after[integrated]) < 0.005 && std::abs (d->loud.whole - f.after[integrated]) < 0.06 && 20 * std::log10 (d->top.load()) < f.after[truePeak] + 0.02 && 20 * std::log10 (d->top.load()) > f.after[truePeak] - 0.3);
        if (single)
        {
            Ride t = s;
            t.spared = { f.above[0].slot };
            const auto g = ride (r, integrated, -11.5, -1, t);
            check ("a peak can be left alone", g.above.size() == 1 && g.above[0].done == 0 && std::abs (g.after[truePeak] - (g.above[0].over - 1)) < 0.01);
        }
        Ride t = s;
        t.edits = { { 1000 + 3000, -3 } };
        const auto changed = path (r, t);
        check ("a change by hand stays where it was made", std::abs (at (changed, 300) - at (p, 300) + 3) < 0.01 && std::abs (at (changed, 460) - at (p, 460)) < 1e-4);
        t = s;
        t.amount = 0;
        const auto flat = ride (r, integrated, -30, 0, t);
        check ("without riding it is one volume", std::abs (*std::max_element (flat.curve.begin(), flat.curve.end()) - *std::min_element (flat.curve.begin(), flat.curve.end())) < 1e-4);
        check ("silence is not ridden", ! ride ({}, integrated, -20, -1, s).any && ! follow ({}, {}).any);
    }
    {
        // Even music with a short stroke at 30 s, a chord of 0.6 s at 60 s, and 8 s of fortissimo at 90 s
        const auto wave = [pi] (int c, long long i)
        {
            const double t = (double) i / 48000, stroke = t > 30 ? 0.62 * std::exp (-(t - 30) / 0.02) : 0, chord = t > 60 && t < 60.6 ? 0.7 : 0, full = t > 90 && t < 98 ? 0.6 : 0;
            return 0.2 * std::sin (2 * pi * 440 * t + c) + (stroke + chord + full) * std::sin (2 * pi * 90 * t);
        };
        const auto r = hear (48000, 120, wave);
        Ride s;
        s.amount = 0;
        s.peak = 6;
        const double before = measure (r)[integrated];
        const auto f = ride (r, integrated, before, -3, s);
        const auto lowered = [&] (double from, double to) { double most = 0; for (double t = from; t < to; t += 0.01) most = std::max (most, f.gain - at (f.curve, t * 10)); return most; };
        const auto quick = [&] (double from, double to) { int n = 0; for (int k = (int) (from * 100); k < (int) (to * 100) && k < (int) f.quick.size(); ++k) n += f.quick[(size_t) k] > 0.05; return n / 100.0; };
        std::printf ("     stroke: quick %.2f s, slow %.2f dB. chord: slow %.2f dB. fortissimo: %.2f s, %.2f dB\n", quick (28, 33), lowered (28, 33), lowered (57, 62), quick (93, 95), lowered (93, 95));
        check ("a stray stroke gets a dip shorter than a tenth of a second and nothing else", quick (28, 33) > 0.01 && quick (28, 33) < 0.1 && lowered (28, 33) < 0.01);
        check ("a chord that lasts is turned down slowly", lowered (57, 62) > 1);
        check ("a fortissimo is left alone", quick (93, 95) == 0 && lowered (93, 95) < 0.01 && std::any_of (f.above.begin(), f.above.end(), [] (const Peak& p) { return p.lasting(); }));
        double steep = 0, top = 0;
        auto meter = std::make_unique<std::array<Peaks, 2>>();
        for (long long i = 29 * 48000; i < 62 * 48000; ++i)
        {
            const double g = at (f.curve, (double) i / 4800) - dip (f.quick, (double) i / 480);
            steep = std::max (steep, std::abs (dip (f.quick, (double) (i + 48) / 480) - dip (f.quick, (double) i / 480)));
            for (int c = 0; c < 2; ++c) top = std::max (top, (*meter)[(size_t) c].next (wave (c, i) * std::pow (10, g / 20)));
        }
        std::printf ("     true peak %.2f dBTP, steepest %.2f dB in a millisecond\n", 20 * std::log10 (top), steep);
        check ("stroke and chord end at the ceiling, also as played", 20 * std::log10 (top) < -2.98 && 20 * std::log10 (top) > -3.3);
        check ("a dip has round edges", steep < 1.2);
        Ride t = s;
        t.spared = { 3000 };
        const auto g = ride (r, integrated, before, -3, t);
        check ("a stroke can be left alone, the chord is still turned down", ! g.above.empty() && g.above[0].done == 0 && g.after[truePeak] > -2);
    }
    {
        // Quiet, a dip at 40 to 55 s, a crescendo to 75 s, loud, quiet again
        Record r;
        const auto level = [] (double t) { return t < 40 ? -30.0 : t < 55 ? -30 - (t - 40) * 0.4 : t < 75 ? -36 + (t - 55) : t < 100 ? -14.0 : -30.0; };
        for (int i = 0; i < 16000; ++i) r.add ({ i, (float) std::pow (10, (level (i / 100.0) + 0.691) / 10), (float) std::pow (10, (level (i / 100.0) + 10) / 20) });
        Ride s;
        s.amount = 0.3;
        s.down = 4;
        const auto p = path (r, s);
        const double all = at (p, 300) - at (p, 780), dip = at (p, 385) - at (p, 550), build = at (p, 565) - at (p, 750);
        const auto f = ride (r, integrated, -23, 0, s);
        std::printf ("     %.2f dB down: %.2f in the dip, %.2f in the crescendo, marked %.0f %%\n", all, dip, build, 100 * f.building);
        check ("it goes down in the dip and leaves the crescendo alone", all > 1.5 && dip > 0.6 * all && build < 0.25 * all);
        bool right = f.against.size() == f.curve.size();
        for (size_t k = 0; k < f.against.size(); ++k) right = right && (! f.against[k] || (k > 520 && k < 790));
        check ("what is left in the crescendo is marked, and nothing else", right && f.building < 0.3);
    }
    {
        Record steps;
        const auto power = [] (double lufs) { return (float) std::pow (10, (lufs + 0.691) / 10); };
        for (int i = 0; i < 60000; ++i) steps.add ({ i, power (i < 18000 ? -30 : i < 30000 ? -16 : i < 36000 ? -70 : -24), 0.1f });
        Pace p;
        p.target = -23;
        const auto f = follow (steps, p);
        double up = 0, down = 0;
        for (size_t k = 1; k < f.curve.size(); ++k) { up = std::max (up, 10.0 * (f.curve[k] - f.curve[k - 1])); down = std::max (down, 10.0 * (f.curve[k - 1] - f.curve[k])); }
        std::printf ("     %.2f, %.2f, %.2f to %.2f, %.2f dB\n", at (f.curve, 1790), at (f.curve, 2990), at (f.curve, 3040), at (f.curve, 3590), at (f.curve, 5990));
        check ("live levelling finds the target within its limits", std::abs (at (f.curve, 1790) - 6) < 0.01 && std::abs (at (f.curve, 2990) + 7) < 0.1 && std::abs (at (f.curve, 5990) - 1) < 0.1);
        check ("at the speeds that were set", up <= p.rise + 1e-3 && down <= p.fall + 1e-3);
        check ("and stands still in a pause", std::abs (at (f.curve, 3040) - at (f.curve, 3590)) < 1e-6);
        Leveller l;
        l.reset();
        bool same = true;
        for (int k = 0; k < 6000; ++k)
        {
            double sum = 0;
            for (int i = 0; i < stride; ++i) sum += steps.power[(size_t) (k * stride + i)];
            same = same && std::abs (l.step (sum / stride, p) - f.curve[(size_t) k + 1]) < 1e-4;
        }
        check ("what is drawn is what happens", same);
        for (int k = 0; k < 200000; ++k) l.step (power (-26), p);
        check ("it is still exact after hours", std::abs (l.gain() - 3) < 1e-3);
    }
    {
        Record hour;
        for (int i = 0; i < 360000; ++i) hour.add ({ i, 0.001f * (float) (1 + i % 97), 0.1f + 0.001f * (float) (i % 701) });
        const auto start = std::chrono::steady_clock::now();
        const auto f = fit (hour, integrated, -14, -1);
        const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - start).count();
        std::printf ("     an hour takes %.1f ms\n", ms);
        check ("an hour is worked out at once", f.any && ms < 400);
        const auto again = std::chrono::steady_clock::now();
        const auto g = ride (hour, integrated, -14, -1, {});
        const double rode = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - again).count();
        std::printf ("     riding it takes %.0f ms\n", rode);
        check ("and ridden within a moment", g.any && rode < 3000);
        auto rec = std::make_unique<Recorder>();
        rec->prepare (rate, std::vector<double> (16, 1.0));
        std::vector<double> x (480, 0.1);
        const double* p[16];
        for (auto& q : p) q = x.data();
        const auto then = std::chrono::steady_clock::now();
        int taken = 0;
        for (int k = 0; k < 200; ++k) rec->process (p, 16, 480, 480LL * k, [&] (const Level&) { ++taken; });
        const double share = std::chrono::duration<double> (std::chrono::steady_clock::now() - then).count() / 2 * 100;
        std::printf ("     listening to 9.1.6 takes %.1f %% of a core\n", share);
        check ("listening is light", taken == 200 && share < 25 * patience());
    }
    return good ? 0 : 1;
}
