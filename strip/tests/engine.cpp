#include "Pace.h"
#include "Rack.h"
#include "Needle.h"
#include <chrono>
#include <complex>
#include <cstdio>
#include <functional>
#include <random>

using namespace openwork::strip;
using Sound = std::array<std::vector<double>, 2>;

double db (double x) { return 20 * std::log10 (std::abs (x) + 1e-15); }

int main()
{
    bool good = true;
    const auto check = [&] (const char* name, double value, double limit) { const bool ok = value <= limit; good = good && ok; std::printf ("%-4s %-58s %.4g (limit %.4g)\n", ok ? "ok" : "FAIL", name, value, limit); };
    const auto run = [] (Sound x, const Settings& s, double rate = 48000, int block = 256, int channels = 2, const std::function<void (Rack&, size_t)>& turn = {})
    {
        Rack e;
        e.set (s);
        e.prepare (rate);
        std::vector<double> down ((size_t) block);
        for (size_t i = 0; i < x[0].size(); i += (size_t) block)
        {
            if (turn) turn (e, i);
            double* p[] { x[0].data() + i, x[1].data() + i };
            e.process (p, p, channels, (int) std::min ((size_t) block, x[0].size() - i), down.data());
        }
        return x;
    };
    const auto tone = [] (double hz, double level, double rate = 48000, int n = 96000)
    {
        Sound x;
        for (auto& c : x) for (int i = 0; i < n; ++i) c.push_back (std::pow (10, level / 20) * std::sin (2 * std::numbers::pi * hz * i / rate));
        return x;
    };
    const auto part = [] (const std::vector<double>& x, double hz, double rate = 48000)
    {
        const size_t n = (size_t) rate, from = x.size() - n;
        std::complex<double> sum;
        for (size_t i = 0; i < n; ++i) sum += x[from + i] * std::polar (1.0, -2 * std::numbers::pi * hz * (double) i / rate);
        return 2 * std::abs (sum) / (double) n;
    };
    const auto apart = [] (const Sound& a, const Sound& b, int late = 0)
    {
        double most = 0;
        for (size_t c = 0; c < 2; ++c) for (size_t i = (size_t) late; i < a[c].size(); ++i) most = std::max (most, std::abs (a[c][i] - b[c][i - (size_t) late]));
        return most;
    };
    std::mt19937 dice (7);
    std::normal_distribution<double> normal (0, 0.1);
    Sound noise;
    for (auto& c : noise) for (int i = 0; i < 48000; ++i) c.push_back (normal (dice));

    // Area under each circuit's curve
    {
        double worst = 0, jump = 0;
        for (int c = 0; c < 5; ++c)
        {
            const auto b = Bend::of ((Circuit) c, 0);
            for (double x = -40; x < 40; x += 0.0137)
            {
                worst = std::max (worst, std::abs ((b.area (x + 1e-4) - b.area (x - 1e-4)) / 2e-4 - b.added (x)) / (1 + std::abs (x)));
                jump = std::max (jump, std::abs (b.added (x + 1e-7) - b.added (x - 1e-7)));
            }
        }
        check ("area matches curve", worst, 1e-6);
        check ("curves have no steps", jump, 1e-6);
    }

    // Resting
    {
        Settings s;
        Rack e;
        e.prepare (48000);
        check ("all off is a pure delay", apart (run (noise, s), noise, e.latency()), 0);
        for (auto rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            s.on = { true, false, false, false };
            const auto x = tone (1000, -40, rate, (int) rate * 2);
            const auto y = run (x, s, rate);
            std::complex<double> sum;
            for (size_t i = (size_t) rate; i < 2 * (size_t) rate; ++i) sum += y[0][i] * std::polar (1.0, -2 * std::numbers::pi * 1000 * (double) i / rate);
            Rack at;
            at.prepare (rate);
            const double late = -(std::arg (sum) + std::numbers::pi / 2) / (2 * std::numbers::pi * 1000) * rate;
            check ("console arrives when it says (samples)", std::abs (late - at.latency()), 0.5);
        }
        s.on = { false, false, true, false };
        check ("flat equaliser is a pure delay", apart (run (noise, s), noise, e.latency()), 1e-12);
    }

    // Console harmonics against the captured console
    {
        struct Row { Circuit c; double drive, second, third; };
        for (const auto& r : { Row { Circuit::opamp, 20, -87.8, -56.5 }, Row { Circuit::opamp, 30, -68.5, -36.8 }, Row { Circuit::discrete, 20, -55.7, -52 }, Row { Circuit::discrete, 30, -36.8, -32.7 }, Row { Circuit::fet, 20, -36.6, -38.2 }, Row { Circuit::fet, 30, -21.3, -21.8 } })
        {
            Settings s;
            s.on[0] = true;
            s.console.circuit = r.c;
            s.console.drive = r.drive;
            const auto y = run (tone (1000, -18), s);
            const double one = db (part (y[0], 1000)), two = db (part (y[0], 2000)) - one, three = db (part (y[0], 3000)) - one;
            std::printf ("     circuit %d drive %.0f: %.1f %.1f (captured %.1f %.1f)\n", (int) r.c, r.drive, two, three, r.second, r.third);
            check ("harmonics near the captured console", std::max (std::abs (two - r.second), std::abs (three - r.third)), 1.5);
        }
        for (int c = 0; c < 5; ++c)
        {
            Settings s;
            s.on[0] = true;
            s.console = { .circuit = (Circuit) c, .drive = 20 };
            const auto low = run (tone (40, -18), s), mid = run (tone (1000, -18), s), high = run (tone (9000, -12), s);
            double alias = 0;
            for (double hz : { 3000.0, 6000.0, 12000.0, 21000.0, 15000.0 }) alias = std::max (alias, part (high[0], hz));
            std::printf ("     circuit %d: third at 40 Hz %.1f, at 1 kHz %.1f, second %.1f, level %.2f\n", c, db (part (low[0], 120) / part (low[0], 40)), db (part (mid[0], 3000) / part (mid[0], 1000)), db (part (mid[0], 2000) / part (mid[0], 1000)), db (part (mid[0], 1000)) + 18);
            check ("aliases stay down (dB)", db (alias), -80);
        }
        Settings s;
        s.on[0] = true;
        s.console.iron = 1;
        const auto low = run (tone (40, -10), s), mid = run (tone (1000, -10), s);
        const double a = db (part (low[0], 120) / part (low[0], 40)), b = db (part (mid[0], 3000) / part (mid[0], 1000));
        std::printf ("     iron: third at 40 Hz %.1f, at 1 kHz %.1f\n", a, b);
        check ("iron bends bass first", b - a, -30);
        s.console.iron = 0;
        const auto rest = [&] (double hum, double hiss)
        {
            s.console.hum = hum;
            s.console.hiss = hiss;
            const auto quiet = run (tone (1000, -200), s);
            double power = 0;
            for (size_t i = 48000; i < 96000; ++i) power += quiet[0][i] * quiet[0][i] / 48000;
            return std::array { db (std::sqrt (power)), db (part (quiet[0], 50)) };
        };
        const auto hum = rest (1, 0), hiss = rest (0, 1), none = rest (0, 0);
        std::printf ("     full hum %.1f dB, full hiss %.1f dB, of which at 50 Hz %.1f and %.1f\n", hum[0], hiss[0], hum[1], hiss[1]);
        check ("hum and hiss are apart", hiss[1] - hum[1], -20);
        check ("both off is silent", none[0], -190);
    }

    // Memory of tape and steel, and the output stages
    {
        const auto third = [&] (const Settings& s, double hz, double level) { const auto y = run (tone (hz, level), s); return db (part (y[0], 3 * hz) / part (y[0], hz)); };
        const char* names[] { "clean", "fine", "soft", "sweet", "tape", "core", "steel" };
        for (int k = 1; k < 7; ++k)
            for (double push : { 0.0, 18.0 })
            {
                Settings s;
                s.finish = { (Stage) k, push };
                const auto low = run (tone (50, -18), s)[0], mid = run (tone (1000, -18), s)[0], high = run (tone (9000, -12), s)[0];
                double alias = 0;
                for (double hz : { 3000.0, 6000.0, 12000.0, 21000.0, 15000.0 }) alias = std::max (alias, part (high, hz));
                std::printf ("     %-5s push %2.0f: 50 Hz %6.1f %6.1f, 1 kHz %6.1f %6.1f, level %+.2f %+.2f, alias %.0f\n", names[k], push, db (part (low, 100) / part (low, 50)), db (part (low, 150) / part (low, 50)), db (part (mid, 2000) / part (mid, 1000)), db (part (mid, 3000) / part (mid, 1000)), db (part (low, 50)) + 18, db (part (mid, 1000)) + 18, db (alias));
                check ("output stage keeps the level (dB)", std::max (std::abs (db (part (low, 50)) + 18), std::abs (db (part (mid, 1000)) + 18)), 1.5);
                check ("output stage keeps aliases down (dB)", db (alias), -75);
            }
        Settings s;
        s.finish = { Stage::steel, 12 };
        const double rise = third (s, 200, -12) - third (s, 200, -24), fall = third (s, 200, -18) - third (s, 800, -18);
        std::printf ("     steel: %.1f dB more over 12 dB, %.1f dB less two octaves up\n", rise, fall);
        check ("steel bends one for one with level, as magnetic memory does", std::abs (rise - 12), 2);
        check ("steel bends half as much an octave up", std::abs (fall - 12), 2);
        s.finish = {};
        s.on[0] = true;
        s.console.circuit = Circuit::tape;
        const double soft = third (s, 1000, -30) - third (s, 1000, -42);
        std::printf ("     tape: third at -42, -30, -18, -6 dB: %.1f %.1f %.1f %.1f\n", third (s, 1000, -42), third (s, 1000, -30), third (s, 1000, -18), third (s, 1000, -6));
        check ("quiet tape bends one for one with level", std::abs (soft - 12), 2.5);
    }

    // Desks
    {
        const auto shape = [&] (const Equaliser& q)
        {
            Settings s;
            s.on[2] = true;
            s.eq = q;
            Sound x { std::vector<double> (72000), std::vector<double> (72000) };
            x[0][24000] = x[1][24000] = 1;
            return run (x, s)[0];
        };
        const auto width = [&] (int desk, double gain)
        {
            Equaliser q;
            q.desk = desk;
            q.tone[2] = { .bell = true, .hertz = 1000, .gain = gain, .q = 1 };
            const auto y = shape (q);
            double low = 0, high = 0;
            for (double hz = 1000; hz > 30 && low == 0; hz /= 1.01) if (std::abs (db (part (y, hz) * 24000)) < std::abs (gain) / 2) low = hz;
            for (double hz = 1000; hz < 23000 && high == 0; hz *= 1.01) if (std::abs (db (part (y, hz) * 24000)) < std::abs (gain) / 2) high = hz;
            return 1000 / (high - low);
        };
        for (int d = 0; d < (int) desks.size(); ++d)
        {
            Equaliser q;
            q.desk = d;
            q.tone[4].gain = 6;
            const auto y = shape (q);
            double dip = 0;
            for (double hz = 200; hz < 20000; hz *= 1.1) dip = std::min (dip, db (part (y, hz) * 24000));
            Equaliser f;
            f.desk = d;
            f.lowOn = true;
            f.low = 100;
            const auto z = shape (f);
            std::printf ("     %-7s Q at +3 %.2f, +12 %.2f, -12 %.2f; shelf dip %.2f; low cut at 50 Hz %.1f, 100 Hz %.1f, 150 Hz %.1f\n", desks[(size_t) d].name, width (d, 3), width (d, 12), width (d, -12), dip, db (part (z, 50) * 24000), db (part (z, 100) * 24000), db (part (z, 150) * 24000));
        }
        check ("exact boosts and cuts mirror", std::abs (width (0, 12) - width (0, -12)), 0.02);
        check ("supple tightens with gain", width (2, 3) - width (2, 12), -0.3);
        check ("round cuts narrower than it boosts", width (4, 12) - width (4, -12), -0.2);
    }

    // Vintage filters
    {
        double worst = 0;
        for (auto rate : { 44100.0, 96000.0 })
            for (double peak : { 0.0, 0.5, 1.0 })
                for (double level : { 0.1, 1.0, 10.0 })
                {
                    Settings s;
                    s.on[2] = true;
                    s.eq.vintage = s.eq.lowOn = s.eq.highOn = true;
                    s.eq.peak = peak;
                    s.eq.low = 200;
                    s.eq.high = 3000;
                    auto x = noise;
                    for (auto& c : x) for (auto& v : c) v *= level;
                    const auto y = run (x, s, rate);
                    double most = 0;
                    for (double v : y[0]) most = std::isfinite (v) ? std::max (most, std::abs (v)) : 1e9;
                    worst = std::max (worst, most / level);
                }
        check ("vintage filters stay in bounds", worst, 6);
        Settings s;
        s.on[2] = true;
        s.eq.vintage = s.eq.lowOn = true;
        s.eq.low = 200;
        s.eq.peak = 0.8;
        const double soft = db (part (run (tone (200, -40), s)[0], 200)) + 40, loud = db (part (run (tone (200, 0), s)[0], 200));
        std::printf ("     vintage peak: quiet %+.1f dB, loud %+.1f dB\n", soft, loud);
        check ("vintage peak gives way when loud", loud - soft, -3);
    }

    // Changes while playing
    {
        Settings s;
        s.on = { true, true, true, true };
        s.console.drive = 12;
        s.eq.tone[0].gain = 4;
        s.gate.threshold = -60;
        const auto leap = [] (const Sound& y) { double most = 0; for (size_t i = 9601; i < y[0].size(); ++i) most = std::max (most, std::abs (y[0][i] - y[0][i - 1])); return most; };
        const auto x = tone (100, -12);
        const double still = leap (run (x, s));
        const auto change = [&] (const std::function<void (Settings&)>& f) { return leap (run (x, s, 48000, 256, 2, [&] (Rack& e, size_t i) { if (i == 48128) { auto t = s; f (t); e.set (t); } })); };
        check ("reordering does not click", change ([] (Settings& t) { t.order = { Module::comp, Module::eq, Module::gate, Module::console }; }) / still, 2);
        check ("another circuit does not click", change ([] (Settings& t) { t.console.circuit = Circuit::tape; }) / still, 2);
        check ("switching sections does not click", change ([] (Settings& t) { t.on = { false, false, false, false }; }) / still, 2);
        check ("switching a desk does not click", change ([] (Settings& t) { t.eq.desk = 4; }) / still, 2);
        check ("another output stage does not click", change ([] (Settings& t) { t.finish = { Stage::steel, 12 }; }) / still, 2);
        for (double hz : { 60.0, 220.0, 1000.0 })
        {
            const auto sound = tone (hz, -12);
            const size_t wide = std::max<size_t> (1, (size_t) (hz / 100)) * (size_t) (48000 / hz);
            double most = 0;
            const auto level = [&] (const Sound& y, size_t from) { double sum = 0; for (size_t i = from; i < from + wide; ++i) sum += y[0][i] * y[0][i]; return 10 * std::log10 (sum); };
            for (const auto& f : std::vector<std::function<void (Settings&)>> { [] (Settings& t) { t.console.circuit = Circuit::valve; }, [] (Settings& t) { t.console.circuit = Circuit::tape; }, [] (Settings& t) { t.finish = { Stage::steel, 12 }; }, [] (Settings& t) { t.finish = { Stage::sweet, 12 }; }, [] (Settings& t) { t.comp.way = Way::loop; }, [] (Settings& t) { t.order = { Module::comp, Module::eq, Module::gate, Module::console }; } })
            {
                auto base = s;
                base.comp.threshold = -30;
                auto to = base;
                f (to);
                const auto y = run (sound, base, 48000, 256, 2, [&] (Rack& e, size_t i) { if (i == 48128) e.set (to); });
                const double from = level (y, 45600), end = level (y, y[0].size() - 2 * wide);
                for (size_t i = 48000; i < 48000 + 19200 && i + 2 * wide < y[0].size(); i += 48) { const double now = level (y, i); most = std::max ({ most, std::min (from, end) - now, now - std::max (from, end) }); }
            }
            std::printf ("     changing circuit, stage, detection or order at %.0f Hz: %.2f dB at most\n", hz, most);
            check ("no gap when something else is chosen (dB)", most, 0.3);
        }
        check ("vintage switch does not click", change ([] (Settings& t) { t.eq.vintage = t.eq.lowOn = true; }) / still, 2);
        check ("turning drive does not click", change ([] (Settings& t) { t.console.drive = 24; }) / still, 2);
        auto t = s;
        t.order = { Module::eq, Module::comp, Module::console, Module::gate };
        check ("order is heard", -apart (run (x, s), run (x, t)), -1e-3);
        check ("block size does not matter", apart (run (noise, s, 48000, 256), run (noise, s, 48000, 64)), 1e-9);
        t = s;
        t.console.channel = 5;
        const auto y = run (noise, t);
        check ("channel sides differ", -apart (y, run (noise, s)), -1e-4);
        check ("same channel is always the same", apart (y, run (noise, t)), 0);
        check ("mono matches stereo", [&] { auto a = run (noise, s, 48000, 256, 1), b = run ({ noise[0], noise[0] }, s); double m = 0; for (size_t i = 0; i < a[0].size(); ++i) m = std::max (m, std::abs (a[0][i] - b[0][i])); return m; }(), 1e-9);
    }

    // Needle
    for (double rate : { 44100.0, 192000.0 })
    {
        openwork::Needle needle;
        needle.prepare (rate);
        double top = 0, reached = 0;
        for (int i = 0; i < (int) (3 * rate); ++i)
        {
            const double v = needle.add (std::sin (2 * std::numbers::pi * 1000 * i / rate)) * std::numbers::pi / 2;
            if (reached == 0 && v >= 0.99) reached = i / rate * 1000;
            top = std::max (top, v);
        }
        const double rests = needle.at() * std::numbers::pi / 2;
        std::printf ("     needle: 99 %% after %.0f ms, goes %.2f %% too far, rests at %.4f\n", reached, 100 * (top / rests - 1), rests);
        check ("needle rises in 300 ms, within a tenth", std::abs (reached - 300), 30);
        check ("needle goes 1 to 1.5 % too far", std::abs (100 * (top / rests - 1) - 1.25), 0.25);
        check ("needle rests at the level of the tone", std::abs (rests - 1), 0.002);
    }

    // Expander
    {
        Settings s;
        s.on[1] = true;
        s.gate.threshold = -30;
        const double open = db (part (run (tone (1000, -10), s)[0], 1000)) + 10, shut = db (part (run (tone (1000, -60), s)[0], 1000)) + 60;
        std::printf ("     gate: open %.2f dB, shut %.1f dB\n", open, shut);
        check ("gate leaves loud sound alone", std::abs (open), 0.05);
        check ("gate turns quiet sound down", shut, -10);
    }

    // Speed
    {
        Settings s;
        s.on = { true, true, true, true };
        s.console = { Circuit::valve, 18, 0.5, 0.3, 0.3, 3 };
        s.console.circuit = Circuit::tape;
        s.finish = { Stage::steel, 12 };
        for (auto& t : s.eq.tone) t.gain = 3;
        s.eq.lowOn = s.eq.highOn = s.eq.vintage = true;
        Sound x;
        for (int i = 0; i < 10; ++i) for (size_t c = 0; c < 2; ++c) x[c].insert (x[c].end(), noise[c].begin(), noise[c].end());
        double took = 1e9;
        for (int k = 0; k < 5; ++k)
        {
            const auto from = std::chrono::steady_clock::now();
            run (x, s);
            took = std::min (took, std::chrono::duration<double> (std::chrono::steady_clock::now() - from).count());
        }
        check ("load of one core at 48 kHz (%)", took * 10, 5 * patience());
    }
    std::puts (good ? "PASS" : "FAILED");
    return good ? 0 : 1;
}
