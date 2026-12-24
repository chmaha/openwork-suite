#include "Balance.h"
#include "Dynamics.h"
#include <chrono>
#include <cstdio>
#include <memory>
#include <random>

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
        check ("  and in the trail", std::abs (d->written() - 271) + std::abs (d->at (100).loudness + 23), 0.05);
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
    return good ? 0 : 1;
}
