#include "Dither.h"
#include "Limiter.h"
#include "Loudness.h"
#include <chrono>
#include <cstdio>
#include <functional>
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
                        if (tp) between = std::max (between, db (standardPeak (c, 0)));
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
    slow.style = { 1, 1, 0 };
    const auto jump = tone (120000, [] (int i) { return i < 48000 ? 4.0 : 0.01; });
    const auto back = run (jump, slow, 48000);
    const auto gainAt = [&] (const Sound& y, const Sound& x, int at, size_t c) { double p = 0, q = 0; for (int i = at; i < at + 480; ++i) { p += std::pow (y[c][(size_t) (i + probe.latency())], 2); q += std::pow (x[c][(size_t) i], 2); } return 10 * std::log10 (p / q); };
    check ("recovery after one release time, dB from 1/e", std::abs (gainAt (back, jump, 48000 + 19200 - 240, 0) + 12.04 / std::numbers::e), 0.15);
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

    // Dither

    for (bool shaped : { false, true })
    {
        openwork::Dither d;
        double bias = 0, power = 0, grid = 0;
        const int n = 200000;
        for (int i = 0; i < n; ++i)
        {
            const double x = 0.3 / 32768, y = d.next (x, 16, shaped) * 32768;
            bias += y - 0.3;
            power += (y - 0.3) * (y - 0.3);
            grid = std::max (grid, std::abs (y - std::round (y)));
        }
        check (shaped ? "shaped dither: average error, 16-bit steps" : "plain dither: average error, 16-bit steps", std::abs (bias / n), 0.01);
        check ("  distance from a 16-bit value", grid, 1e-9);
        check ("  noise, 16-bit steps rms", std::sqrt (power / n), shaped ? 2.6 : 0.51);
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
