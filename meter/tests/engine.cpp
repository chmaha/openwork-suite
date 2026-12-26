#include <array>
#include "Loudness.h"
#include "Balance.h"
#include "Dynamics.h"
#include "Hearing.h"
#include "Heard.h"
#include "Course.h"
#include <chrono>
#include <cstdio>
#include <memory>
#include <random>
#include <vector>
#include <tuple>
#include <numbers>

using namespace openwork;
using namespace openwork::meter;

int main()
{
    bool good = true;
    const auto check = [&] (const char* name, double value, double limit) { const bool ok = value <= limit; good = good && ok; std::printf ("%-4s %-62s %.4g (limit %.4g)\n", ok ? "ok" : "FAIL", name, value, limit); };
    std::mt19937 dice (3);
    std::normal_distribution<float> noise (0, 0.1f);
    const auto hear = [&] (double rate, double seconds, auto&& wave, int block = 512)
    {
        auto b = std::make_unique<Balance>();
        b->prepare (rate);
        std::vector<float> m ((size_t) block), s ((size_t) block);
        for (int at = 0; at < (int) (seconds * rate); at += block)
        {
            for (int i = 0; i < block; ++i)
            {
                const auto [l, r] = wave (at + i);
                m[(size_t) i] = (l + r) / 2;
                s[(size_t) i] = (l - r) / 2;
            }
            b->add (m.data(), s.data(), block, true);
        }
        return b;
    };

    // Stereo image

    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        const double seconds = rate > 50000 ? 6 : 12;
        std::printf ("     %.0f Hz\n", rate);
        const auto mono = hear (rate, seconds, [&] (int) { const float v = noise (dice); return std::pair (v, v); })->picture();
        const auto wide = hear (rate, seconds, [&] (int) { return std::pair (noise (dice), noise (dice)); })->picture();
        const auto flipped = hear (rate, seconds, [&] (int) { const float v = noise (dice); return std::pair (v, -v); })->picture();
        double image = 0, lost = 0, even = 0;
        for (size_t r = 0; r < ranges.size(); ++r)
        {
            image = std::max ({ image, (double) std::abs (mono.images[r].correlation - 1), (double) mono.images[r].width, (double) std::abs (flipped.images[r].correlation + 1), (double) std::abs (flipped.images[r].width - 1) });
            image = std::max (image, std::abs (wide.images[r].correlation) - (r == 0 ? 0.15 : 0.03));
            lost = std::max ({ lost, (double) std::abs (mono.images[r].lost), std::abs (wide.images[r].lost + 3.01) - (r == 0 ? 0.7 : 0.1), flipped.images[r].lost + 50.0 });
        }
        for (int i = 84; i < Listen::points - 6; ++i) even = std::max (even, std::abs (wide.average[(size_t) i] - wide.average[100] - 10 * std::log10 (Listen::hertz (i) / Listen::hertz (100))));
        check ("mono, unrelated and opposite sides: correlation and width", image, 0.01);
        check ("  loss in mono 0, 3 and all, error in dB", lost, 0.1);
        check ("  white noise rises 3 dB an octave, error in dB", even, 1.5);
        double live = 0, count = 0;
        for (int i = 100; i < Listen::points - 6; ++i, ++count) live += wide.live[(size_t) i] - wide.average[(size_t) i];
        check ("  live and average agree, dB", std::abs (live / count), 0.6);
        check ("  the peak line is never under the live one", [&] { double under = 0; for (size_t i = 0; i < wide.peak.size(); ++i) under = std::max (under, (double) (wide.live[i] - wide.peak[i])); return under; }(), 1e-6);
    }
    {
        const auto hz = [] (int i, double f) { return (float) std::sin (2 * std::numbers::pi * f * i / 48000); };
        const auto fresh = std::make_unique<Balance>();
        fresh->prepare (48000);
        const auto play = [&] (int from, int samples, double f) { std::vector<float> m ((size_t) samples), s ((size_t) samples, 0); for (int i = 0; i < samples; ++i) m[(size_t) i] = hz (from + i, f); fresh->add (m.data(), s.data(), samples, true); };
        const auto spot = [] (double f) { int best = 0; for (int i = 0; i < Listen::points; ++i) if (std::abs (std::log (Listen::hertz (i) / f)) < std::abs (std::log (Listen::hertz (best) / f))) best = i; return (size_t) best; };
        play (0, 48000 * 60, 1000);
        const float full = fresh->picture().live[spot (1000)];
        int wait = 0;
        while (wait < 48000 && fresh->picture().live[spot (4000)] < full - 6) { play (wait, 480, 4000); wait += 480; }
        check ("the live line follows a new tone to 6 dB within, ms", wait / 48.0, 80);
        play (wait, 48000 * 15, 4000);
        const float all = fresh->picture().average[spot (1000)];
        fresh->lately (true);
        check ("the last ten seconds forget what came before, dB", fresh->picture().average[spot (1000)] - all, -10);
        fresh->lately (false);
        check ("  and the whole song is still there, dB", std::abs (fresh->picture().average[spot (1000)] - all), 1e-4);
    }
    const auto turned = hear (48000, 12, [&] (int i) { const double w = 2 * std::numbers::pi * 1000 * i / 48000; return std::pair ((float) std::sin (w), (float) std::sin (w + std::numbers::pi / 3)); })->picture();
    check ("a tone turned by 60 degrees: correlation 0.5, error", std::abs (turned.images[1].correlation - 0.5), 0.002);
    const auto left = hear (48000, 12, [&] (int) { return std::pair (noise (dice), 0.0f); })->picture();
    check ("one side alone: width 50 %, correlation 0, error", std::max (std::abs (left.images[3].width - 0.5f), std::abs (left.images[3].correlation)), 0.002);

    // The same curve as the EQ and as recordings

    {
        Listen ear;
        ear.begin (48000);
        std::mt19937 again (5);
        std::vector<float> m (48000 * 12), s (m.size());
        for (size_t i = 0; i < m.size(); ++i) { m[i] = noise (again); s[i] = noise (again) / 3; }
        ear.add (m.data(), s.data(), (int) m.size());
        const auto b = hear (48000, 12, [&] (int i) { const auto k = std::min ((size_t) i, m.size() - 1); return std::pair (m[k] + s[k], m[k] - s[k]); });
        const auto a = ear.curve();
        double apart = 0;
        for (size_t i = 0; i < a.size(); ++i) apart = std::max (apart, (double) std::abs (a[i] - b->picture().average[i]));
        check ("music and recordings are measured alike, dB", apart, 0.01);
    }

    // Loudness and dynamics

    {
        const auto d = std::make_unique<Dynamics>();
        d->prepare (48000);
        std::vector<double> x (48000 * 30);
        for (size_t i = 0; i < x.size(); ++i) x[i] = std::pow (10, -23 / 20.0) * std::sin (2 * std::numbers::pi * 1000 * (double) i / 48000);
        const double* p[] { x.data(), x.data() };
        d->process (p, 2, (int) x.size());
        check ("a tone of -23 dBFS on both sides reads -23 LUFS, error", std::abs (d->loud.whole + 23), 0.05);
        check ("  its dynamics are 0 dB, error", std::abs (d->middle), 0.06);
        check ("  and over the whole piece, error", std::abs (d->overall()), 0.06);
        int all = 0;
        for (int i = 0; i < Dynamics::levels; ++i) all += d->countAt (i);
        check ("  every tenth of a second is on the map once", std::abs (all - 271), 0);
        check ("  and in its dynamics once", [&] { int sum = 0; for (int i = 0; i < Dynamics::bins; ++i) sum += d->count (i); return std::abs (sum - 271) + std::abs (d->written() - 271); }(), 0);
        check ("  and as a dot at its loudness and dynamics", std::abs (d->at (100).loudness + 23) + std::abs (d->at (100).dynamics), 0.11);
        d->reset();
        for (size_t i = 0; i < x.size(); ++i) x[i] *= i % 480000 < 240000 ? 1 : 0.3162;
        d->process (p, 2, (int) x.size());
        check ("  loud and quiet halves: peak over the loudness of the whole, error", std::abs (d->overall() - 2.6), 0.2);
        d->reset();
        check ("  a restart empties it", d->written() + d->countAt (74) + (d->loud.whole > -70), 0);
    }

    const auto began = std::chrono::steady_clock::now();
    hear (48000, 60, [] (int i) { const float v = (float) (((i % 1000) * 7919) % 1000) / 5000; return std::pair (v, -v / 2); });
    check ("time beside the sound, percent of one core", 100 * std::chrono::duration<double> (std::chrono::steady_clock::now() - began).count() / 60, 4);
    // Loudness as heard, against the values printed in ISO 532-1

    {
        namespace ear = openwork::hearing;
        const ear::Levels machine { -60, -60, 78, 79, 89, 72, 80, 89, 75, 87, 85, 79, 86, 80, 71, 70, 72, 71, 72, 74, 69, 65, 67, 77, 68, 58, 45, 30 };
        ear::Pattern pattern {};
        const double all = ear::total (ear::core (machine, false), &pattern);
        double area = 0;
        for (float v : pattern) area += 0.1 * v;
        check ("a steady machine, 83.296 sone, error in %", 100 * std::abs (all / 83.296 - 1), 0.1);
        check ("  and the drawn pattern adds up to it, error in %", 100 * std::abs (area / all - 1), 2);
        const auto tone = [] (double rate, double hz, double level, double from, double length, int channels = 1)
        {
            ear::Listener l;
            l.prepare (rate);
            l.set (1, false);
            std::vector<float> x;
            for (int i = 0; i < (int) (1.2 * rate); ++i)
            {
                constexpr double edge = 0.00158, half = 0.00093;
                const double t = i / rate - from, away = std::max ({ 0.0, half - t, t - (length - half) }) / edge;
                x.push_back ((float) (2e-5 * std::pow (10, level / 20) * std::numbers::sqrt2 * std::exp (-away * away) * std::sin (2 * std::numbers::pi * hz * t)));
            }
            const float* both[] { x.data(), x.data() };
            double top = 0;
            l.add (both, channels, (int) x.size(), [&] (double n) { top = std::max (top, n); return true; });
            return top;
        };
        for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            double worst = 0;
            for (const auto& [hz, level, sone] : { std::tuple { 250.0, 80.0, 14.655 }, { 1000.0, 60.0, 4.019 }, { 4000.0, 40.0, 1.549 } }) worst = std::max (worst, std::abs (tone (rate, hz, level, 0.1, 9) / sone - 1));
            check ("steady tones at every sample rate, error in %", 100 * worst, 2);
        }
        double worst = 0;
        for (const auto& [length, sone] : { std::pair { 0.01, 4.2998 }, { 0.05, 5.9746 }, { 0.5, 8.0772 } }) worst = std::max (worst, std::abs (tone (48000, 1000, 70, 0.1, length) / sone - 1));
        check ("short tones of 10, 50 and 500 ms, error in %", 100 * worst, 5);
        check ("two speakers sound like 3 dB more, error in %", 100 * std::abs (tone (48000, 1000, 60, 0.1, 9, 2) / tone (48000, 1000, 60 + 10 * std::log10 (2.0), 0.1, 9) - 1), 0.01);
        check ("silence is silent, sone", tone (48000, 1000, -100, 0.1, 9), 1e-6);
        check ("4 sone are 60 phon", std::abs (ear::phon (4) - 60), 1e-9);
        using openwork::meter::Hiss, openwork::meter::Heard;
        for (double rate : { 44100.0, 192000.0 })
        {
            Hiss hiss;
            hiss.prepare (rate);
            double left = 0, right = 0, both = 0;
            const int n = (int) (20 * rate);
            for (int i = 0; i < n; ++i) { const double a = hiss.next (0), b = hiss.next (1); left += a * a; right += b * b; both += a * b; }
            check ("the test sound is at -20 dB, error in dB", std::max (std::abs (10 * std::log10 (left / n) + 20), std::abs (10 * std::log10 (right / n) + 20)), 0.15);
            check ("  and its two sides have nothing in common", std::abs (both) / std::sqrt (left * right), 0.02);
        }
        const auto seat = [] (std::vector<double> weights, std::vector<double> amplitudes, double level)
        {
            const auto h = std::make_unique<Heard>();
            h->prepare (48000, weights);
            std::vector<std::vector<double>> x;
            for (double a : amplitudes) { x.emplace_back (96000); for (size_t i = 0; i < x.back().size(); ++i) x.back()[i] = a * std::sin (2 * std::numbers::pi * 1000 * (double) i / 48000); }
            std::vector<const double*> p;
            for (const auto& v : x) p.push_back (v.data());
            h->process (p.data(), (int) p.size(), 96000, level);
            return std::pair<double, double> { h->now.load(), h->loudest() };
        };
        const double sixty = Hiss::level * std::numbers::sqrt2 * std::pow (10, -15.0 / 20);
        const auto two = seat ({ 1, 1 }, { sixty, sixty }, 75);
        check ("a seat where the test sound reads 75 dB: a tone 15 dB below it is 60 dB, 4.02 sone, error in %", 100 * std::abs (two.first / 4.019 - 1), 1);
        check ("  and the loudest moments agree, error in %", 100 * std::abs (two.second / two.first - 1), 2);
        check ("one speaker alone, mono, error in %", 100 * std::abs (seat ({ 1 }, { sixty }, 75).first / 4.019 - 1), 1);
        check ("10 dB more sound twice as loud, error in %", 100 * std::abs (seat ({ 1, 1 }, { sixty, sixty }, 85).first / two.first / 2 - 1), 3);
        check ("in surround the LFE does not count, error in %", 100 * std::abs (seat ({ 1, 1, 1, 0, 1.41, 1.41 }, { sixty, sixty, 0, 1, 0, 0 }, 75).first / two.first - 1), 0.01);
        {
            const auto h = std::make_unique<Heard>();
            h->prepare (48000, std::vector<double> (16, 1.0));
            std::vector<double> x (48000);
            for (size_t i = 0; i < x.size(); ++i) x[i] = 0.1 * std::sin (0.1 * (double) i);
            const std::vector<const double*> p (16, x.data());
            const auto start = std::chrono::steady_clock::now();
            h->process (p.data(), 16, 48000, 75);
            check ("sixteen speakers, percent of one core", 100 * std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count(), 25);
        }
    }

    // Signals described in EBU Tech 3341 and 3342

    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        using Parts = std::vector<std::pair<double, double>>;
        const auto play = [rate] (const Parts& parts)
        {
            auto l = std::make_unique<Loudness>();
            l->prepare (rate);
            std::vector<double> x;
            double done = 0;
            for (const auto& [level, seconds] : parts)
            {
                done += seconds;
                while (x.size() < (size_t) std::llround (done * rate)) x.push_back (level < -150 ? 0 : std::pow (10, level / 20) * std::sin (2 * std::numbers::pi * 1000 * (double) x.size() / rate));
            }
            const double* p[] { x.data(), x.data() };
            l->process (p, 2, (int) x.size());
            return l;
        };
        const auto off = [] (double value, double wanted) { return std::abs (value - wanted); };
        std::printf ("     %.0f Hz\n", rate);
        double whole = off (play ({ { -33, 20 } })->whole, -33);
        for (const Parts& parts : { Parts { { -23, 20 } }, Parts { { -36, 10 }, { -23, 60 }, { -36, 10 } }, Parts { { -72, 10 }, { -36, 10 }, { -23, 60 }, { -36, 10 }, { -72, 10 } }, Parts { { -26, 20 }, { -20, 20.1 }, { -26, 20 } } }) whole = std::max (whole, off (play (parts)->whole, -23));
        check ("integrated, 3341 signals 1 to 5, error in LU", whole, 0.1);
        Parts slow, quick;
        for (int i = 0; i < 5; ++i) slow.insert (slow.end(), { { -20, 1.34 }, { -30, 1.66 } });
        for (int i = 0; i < 25; ++i) quick.insert (quick.end(), { { -20, 0.18 }, { -30, 0.22 } });
        check ("short-term and momentary, signals 9 and 12, error in LU", std::max (off (play (slow)->recent, -23), off (play (quick)->momentary, -23)), 0.1);
        double longer = 0, shorter = 0;
        for (int i = 0; i < 20; ++i)
        {
            longer = std::max (longer, off (play ({ { -200, 0.15 * i }, { -23, 3 }, { -200, 1 } })->topRecent, -23));
            shorter = std::max (shorter, off (play ({ { -200, 0.02 * i }, { -23, 0.4 }, { -200, 1 } })->topMomentary, -23));
        }
        check ("highest short-term, 20 starting points, signal 10, error in LU", longer, 0.1);
        check ("highest momentary, 20 starting points, signal 13, error in LU", shorter, 0.1);
        const double range = std::max ({ off (play ({ { -20, 20 }, { -30, 20 } })->range, 10), off (play ({ { -20, 20 }, { -15, 20 } })->range, 5), off (play ({ { -40, 20 }, { -20, 20 } })->range, 20), off (play ({ { -50, 20 }, { -35, 20 }, { -20, 20 }, { -35, 20 }, { -50, 20 } })->range, 15) });
        check ("loudness range, 3342 signals 1 to 4, error in LU", range, 1);
        double over = 0, under = 0;
        for (const auto& [part, phase, level, wanted] : { std::tuple { 4.0, 0.0, 0.5, -6.0 }, { 4.0, 45.0, 0.5, -6.0 }, { 6.0, 60.0, 0.5, -6.0 }, { 8.0, 67.5, 0.5, -6.0 }, { 4.0, 45.0, 1.41, 3.0 } })
        {
            Peaks peaks;
            double top = 0;
            const double n = 2 * rate, edge = 0.1 * rate;
            for (int k = 0; k < (int) n; ++k) top = std::max (top, peaks.next (level * std::min ({ 1.0, k / edge, (n - k) / edge }) * std::sin (2 * std::numbers::pi * k / part + phase * std::numbers::pi / 180)));
            over = std::max (over, 20 * std::log10 (top) - wanted);
            under = std::max (under, wanted - 20 * std::log10 (top));
        }
        check ("true peak, signals 15 to 19, too high by dB", over, 0.2);
        check ("  too low by dB", under, 0.4);
    }

    // The course of a whole piece

    {
        const auto d = std::make_unique<Dynamics>();
        const auto course = std::make_unique<Course>();
        d->prepare (8000);
        std::vector<double> x (800);
        const double* p[] { x.data() };
        const int ticks = 5001;
        for (int t = 0; t < ticks; ++t)
        {
            for (size_t i = 0; i < x.size(); ++i) x[i] = (t == 4321 ? 1.2 : t == 100 || t == 101 ? 1.1 : 0.1) * std::sin (0.3 * (double) i);
            d->process (p, 1, 800);
            course->add (*d, p, 1, 800);
        }
        const auto trip = course->read();
        check ("a long piece fits in 2048 columns", trip.columns.size() > 1024 && trip.columns.size() <= 2048 && std::abs (trip.each - 0.4) < 1e-9 ? 0 : 1, 0);
        check ("  length and time of the highest peak, error in s", std::max (std::abs (trip.seconds - 500.1), std::abs (trip.peakAt - 432.1)), 0.001);
        check ("  the peak is in its column", std::abs (trip.columns[1080].reach[0].second - 1.2), 0.01);
        check ("  two moments over full scale", std::abs (trip.overs - 2), 0);
        d->restart();
        d->process (p, 1, 800);
        course->add (*d, p, 1, 800);
        check ("  a restart empties it", std::abs ((double) course->read().columns.size() - 1), 0);
        d->loud.paused = true;
        d->process (p, 1, 800);
        course->add (*d, p, 1, 800);
        check ("  a pause holds it", std::abs ((double) course->read().columns.size() - 1), 0);
        const Loudness::Tally tally = d->loud.tally();
        check ("  one piece together with nothing is itself", std::abs (Loudness::together ({ &tally }).whole - d->loud.whole), 1e-6);
    }

    // Surround loudness, EBU Tech 3341 test signal 6

    {
        openwork::Loudness l;
        l.weigh ({ 1, 1, 1, 1.41, 1.41, 0 });
        l.prepare (48000);
        std::array<std::vector<double>, 6> x;
        const double levels[] { -28, -28, -24, -30, -30, 0 };
        for (size_t c = 0; c < 6; ++c)
            for (int i = 0; i < 48000 * 20; ++i) x[c].push_back (std::pow (10, levels[c] / 20) * std::sin (2 * std::numbers::pi * 1000 * i / 48000.0));
        const double* p[] { x[0].data(), x[1].data(), x[2].data(), x[3].data(), x[4].data(), x[5].data() };
        l.process (p, 6, 48000 * 20);
        check ("five speakers read -23 LUFS and the LFE does not count, off by", std::abs (l.whole + 23), 0.1);
    }

    return good ? 0 : 1;
}
