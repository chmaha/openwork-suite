#include "Multiband.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdio>
#include <functional>
#include <numbers>
#include <random>
#include <string>
#include <utility>
#include <vector>

using namespace openwork::multiband;
using Sound = std::array<std::vector<double>, 2>;

static double db (double x) { return 20 * std::log10 (std::abs (x) + 1e-15); }

static std::complex<double> tone (const std::vector<double>& x, size_t from, size_t count, double hz, double rate)
{
    std::complex<double> sum = 0;
    double weight = 0;
    for (size_t i = 0; i < count; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2 * std::numbers::pi * (double) i / (double) count);
        sum += w * x[from + i] * std::polar (1.0, -2 * std::numbers::pi * hz * (double) (from + i) / rate);
        weight += w;
    }
    return 2.0 * sum / weight;
}

int main (int count, char** words)
{
    const std::string only = count > 1 ? words[1] : "";
    const auto part = [&] (const char* name) { return only.empty() || only == name; };
    bool good = true;
    const auto check = [&] (const char* name, double value, double limit) { const bool ok = value <= limit; good = good && ok; std::printf ("%-4s %-66s %.4g (limit %.4g)\n", ok ? "ok" : "FAIL", name, value, limit); };
    std::vector<Multiband::Seen> seen;
    int late = 0;
    using Turn = std::function<void (Multiband&, size_t)>;
    const auto run = [&] (Sound x, const Settings& s, double rate = 48000, int channels = 2, const Sound* side = nullptr, const Turn& turn = {})
    {
        Multiband m;
        m.set (s);
        m.prepare (rate);
        late = m.latency();
        seen.assign (x[0].size(), {});
        for (size_t i = 0; i < x[0].size(); ++i)
        {
            if (turn) turn (m, i);
            double io[2] { x[0][i], x[1][i] };
            const double key[2] { side ? (*side)[0][i] : 0, side ? (*side)[1][i] : 0 };
            m.next (io, key, channels, seen[i]);
            x[0][i] = io[0];
            x[1][i] = io[1];
        }
        return x;
    };
    const auto wave = [] (double hz, double level, double seconds, double rate = 48000)
    {
        Sound s;
        for (int i = 0, n = (int) (seconds * rate); i < n; ++i) s[0].push_back (std::pow (10, level / 20) * std::sin (2 * std::numbers::pi * hz * i / rate));
        s[1] = s[0];
        return s;
    };
    const auto band = [] (double low, double high, double level = 0, int low4 = 2, int high4 = -1)
    {
        Band b;
        b.used = true;
        b.low = low;
        b.high = high;
        b.level = level;
        b.lowSlope = low4 == 0 ? 1 : 2 * low4;
        b.highSlope = high4 < 0 ? b.lowSlope : high4 == 0 ? 1 : 2 * high4;
        b.range = 0;
        return b;
    };
    const auto gainAt = [&] (const Settings& s, double hz, double rate = 48000)
    {
        const auto y = run (wave (hz, -20, 0.9, rate), s, rate);
        return tone (y[0], (size_t) (0.4 * rate), (size_t) (0.4 * rate), hz, rate) / tone (wave (hz, -20, 0.9, rate)[0], (size_t) (0.4 * rate) - (size_t) late, (size_t) (0.4 * rate), hz, rate) * std::polar (1.0, 2 * std::numbers::pi * hz * late / rate);
    };
    const Phase phases[] { Phase::dynamic, Phase::minimum, Phase::linear };
    const char* names[] { "dynamic", "minimum", "linear" };

    std::mt19937 dice (4);
    std::uniform_real_distribution<double> flat (-0.5, 0.5);
    Sound noise;
    for (int i = 0; i < 48000; ++i) for (auto& c : noise) c.push_back (flat (dice));

    // Shape of the bands

    if (part ("shape"))
    {
    for (int p = 0; p < 3; ++p)
        for (double rate : { 48000.0, 96000.0 })
        {
            double worst = 0;
            const double spots[] { 100, 300, 900, 2000, 5000, 12000 };
            Sound chord = wave (0, 0, 0.7, rate);
            for (double hz : spots)
            {
                const auto one = wave (hz, -30, 0.7, rate);
                for (size_t c = 0; c < 2; ++c) for (size_t i = 0; i < chord[c].size(); ++i) chord[c][i] += one[c][i];
            }
            for (int slope = 1; slope <= 4; ++slope)
                for (auto [low, high] : { std::pair { 20.0, 300.0 }, { 300.0, 3000.0 }, { 800.0, 1100.0 }, { 3000.0, 20000.0 }, { 20.0, 20000.0 } })
                    for (double level : { -30.0, -6.0, 12.0 })
                    {
                        Settings s;
                        s.phase = phases[p];
                        s.band[2] = band (low, high, level, slope);
                        const auto y = run (chord, s, rate);
                        for (double hz : spots) worst = std::max (worst, std::abs (db (std::abs (tone (y[0], (size_t) (0.3 * rate), (size_t) (0.4 * rate), hz, rate))) + 30 - response (s, { 0, 0, level, 0, 0, 0 }, hz, rate)));
                    }
            check ((std::string (names[p]) + " phase follows the drawn curve, dB off at " + std::to_string ((int) rate)).c_str(), worst, 0.02);
        }
    for (int p = 0; p < 3; ++p)
    {
        double even = 0, gentle = 0;
        const double spots[] { 100, 300, 900, 2000, 5000, 12000 };
        Sound chord = wave (0, 0, 0.5);
        for (double hz : spots)
        {
            const auto one = wave (hz, -30, 0.5);
            for (size_t c = 0; c < 2; ++c) for (size_t i = 0; i < chord[c].size(); ++i) chord[c][i] += one[c][i];
        }
        for (int low4 = 0; low4 <= 4; ++low4)
            for (int high4 = 0; high4 <= 4; ++high4)
                for (auto [low, high] : { std::pair { 20.0, 500.0 }, { 300.0, 3000.0 }, { 900.0, 1100.0 }, { 3000.0, 20000.0 } })
                    for (double level : { -30.0, 18.0 })
                    {
                        if (low4 == high4 && low4 > 0) continue;
                        Settings s;
                        s.phase = phases[p];
                        s.band[2] = band (low, high, level, low4, high4);
                        const auto y = run (chord, s);
                        double& worst = low4 > 0 && high4 > 0 ? even : gentle;
                        for (double hz : spots) worst = std::max (worst, std::abs (db (std::abs (tone (y[0], 12000, 9600, hz, 48000))) + 30 - response (s, { 0, 0, level, 0, 0, 0 }, hz, 48000)));
                    }
        check ((std::string (names[p]) + " phase, a slope for each edge follows the drawn curve, dB off").c_str(), even, 0.02);
        check ("  with 6 dB per octave at one or both edges", gentle, p == 0 ? 0.08 : 0.02);
    }
    for (int p = 0; p < 3; ++p)
    {
        double worst = 0;
        for (int slope = 1; slope <= 4; ++slope)
            for (double hz : { 150.0, 400.0, 500.0, 700.0, 4000.0 })
            {
                Settings s;
                s.phase = phases[p];
                s.band[0] = band (20, 500, 6, slope);
                s.band[1] = band (500, 20000, 6, slope);
                worst = std::max (worst, std::abs (db (std::abs (gainAt (s, hz))) - (p == 0 ? response (s, { 6, 6 }, hz, 48000) : 6)));
            }
        check ((std::string (names[p]) + (p == 0 ? " phase: touching bands follow the drawn sum, dB off" : " phase: touching bands at 6 dB give 6 dB everywhere, dB off")).c_str(), worst, 0.05);
    }
    }

    // Phase and doing nothing

    if (part ("phase"))
    {
    const auto far = [&] (const Sound& y, const Sound& x, size_t from) { double worst = 0; for (size_t i = from; i < y[0].size(); ++i) for (size_t c = 0; c < 2; ++c) worst = std::max (worst, std::abs (y[c][i] - x[c][i - (size_t) late])); return worst; };
    for (int p : { 0, 2 })
    {
        Settings s;
        s.phase = phases[p];
        for (size_t i = 0; i < 6; ++i) s.band[i] = band (30 * std::pow (3, i), 80 * std::pow (3, i), 0, 1 + (int) i % 4);
        check ((std::string (names[p]) + " phase leaves the sound untouched when nothing moves").c_str(), db (far (run (noise, s), noise, 12000)), -200);
    }
    {
        Settings s;
        s.phase = Phase::minimum;
        for (auto& b : s.band) { b = band (300, 3000); b.on = false; }
        check ("minimum phase with every band switched off changes nothing", db (far (run (noise, s), noise, 12000)), -200);
        Settings one;
        one.band[0] = band (300, 3000, -12);
        double worst = 0;
        for (double hz : { 200.0, 1000.0, 6000.0 }) { one.phase = Phase::minimum; one.band[0].level = 0; worst = std::max (worst, std::abs (db (std::abs (gainAt (one, hz))))); }
        check ("minimum phase at 0 dB changes only the phase, dB", worst, 0.001);
        one.phase = Phase::linear;
        one.band[0].level = -12;
        worst = 0;
        for (double hz : { 200.0, 500.0, 1000.0, 6000.0 }) worst = std::max (worst, std::abs (std::arg (gainAt (one, hz))));
        check ("linear phase turns nothing, radians", worst, 1e-6);
    }
    }

    // Levels

    if (part ("levels"))
    {
    double worst = 0;
    for (bool expand : { false, true })
        for (double range : { -24.0, -9.0, 6.0 })
            for (double level : { -50.0, -30.0, -24.0, -15.0, -5.0 })
                for (int p = 0; p < 3; ++p)
                {
                    Settings s;
                    s.phase = phases[p];
                    s.band[0] = band (100, 10000);
                    auto& b = s.band[0];
                    b.range = range;
                    b.expand = expand;
                    b.ratio = 2;
                    b.release = 400;
                    run (wave (1000, level, 1.6), s);
                    worst = std::max (worst, std::abs (seen.back().moved[0] - change (b, level)));
                }
    check ("steady tones settle on the curve, dB off", worst, 0.35);
    Band ideal;
    ideal.range = -60;
    ideal.knee = 0;
    ideal.ratio = 2;
    ideal.threshold = -30;
    check ("compression follows its ratio, dB off", std::abs (change (ideal, -10) + 10), 1e-9);
    ideal.expand = true;
    ideal.ratio = 3;
    check ("expansion follows its ratio, dB off", std::abs (change (ideal, -40) + 20), 1e-9);
    ideal.range = 60;
    check ("expansion with a range above zero lifts loud sound", std::abs (change (ideal, -20) - 20) + std::abs (change (ideal, -40)), 1e-9);
    ideal.expand = false;
    ideal.ratio = 2;
    check ("compression with a range above zero lifts quiet sound", std::abs (change (ideal, -50) - 10) + std::abs (change (ideal, -20)), 1e-9);
    }

    // Timing

    if (part ("timing"))
    {
    double worst = 0;
    Settings t;
    t.band[0] = band (100, 10000);
    auto& b = t.band[0];
    b.range = -24;
    b.knee = 0;
    b.ratio = 2;
    b.threshold = -30;
    b.release = 300;
    const auto jump = [&] (double first, double second, double at) { auto x = wave (1000, 0, 1.8); for (size_t i = 0; i < x[0].size(); ++i) for (auto& c : x) c[i] *= std::pow (10, ((double) i < at * 48000 ? first : second) / 20); return x; };
    worst = 0;
    for (double ms : { 5.0, 20.0, 100.0 })
    {
        b.attack = ms;
        run (jump (-60, -10, 0.5), t);
        size_t i = 24000;
        while (i < seen.size() - 1 && seen[i].moved[0] > 0.9 * seen.back().moved[0]) ++i;
        check ("steady level after a slow attack, dB short of the curve", std::abs (seen.back().moved[0] + 10), 0.6);
        worst = std::max (worst, std::abs (((double) i - 24000) / 48 - ms) / ms);
    }
    check ("attack reaches 90 % in about the set time at 1 kHz, share off", worst, 0.3);
    b.attack = 1;
    run (jump (-10, -60, 0.5), t);
    size_t i = 24000;
    while (i < seen.size() - 1 && seen[i].moved[0] < -1) ++i;
    check ("release recovers 90 % in the set time, ms off", std::abs (((double) i - 24000) / 48 - 300), 12);
    b.attack = 5;
    for (int p = 0; p < 3; ++p)
    {
        t.phase = phases[p];
        for (double look : { 0.0, 4.0, 20.0 })
        {
            b.look = look;
            run (jump (-60, -10, 0.5), t);
            i = 24000;
            while (i < seen.size() - 1 && seen[i].moved[0] > -5) ++i;
            const double ahead = (24000 + late - (double) i) / 48;
            worst = std::max (look == 0 && p == 0 ? 0 : worst, std::abs (ahead - (look - 1.6)));
        }
    }
    check ("lookahead moves the gain ahead of the sound by the set time, ms off", worst, 0.8);
    b.look = 0;
    t.phase = Phase::dynamic;
    run (noise, t);
    check ("no delay in dynamic phase without lookahead", late, 0);
    }

    // Listening and sides

    if (part ("listen"))
    {
    {
        Settings s;
        s.band[0] = band (20, 500, -6);
        s.band[1] = band (500, 20000);
        for (int p = 0; p < 3; ++p)
        {
            s.phase = phases[p];
            s.band[0].solo = true;
            check ((std::string ("solo plays only its band, ") + names[p] + " phase, dB").c_str(), std::max (std::abs (db (std::abs (gainAt (s, 60))) + 6), 40 + db (std::abs (gainAt (s, 5000)))), 0.1);
            s.band[0].solo = false;
            s.band[0].mute = true;
            check ((std::string ("mute takes a band out, ") + names[p] + " phase, dB").c_str(), std::max (60 + db (std::abs (gainAt (s, 60))), std::abs (db (std::abs (gainAt (s, 5000))))), 0.1);
            s.band[0].mute = false;
        }
        Sound opposite = wave (1000, -10, 0.6);
        for (auto& v : opposite[1]) v = -v;
        for (int p = 0; p < 3; ++p)
        {
            Settings q;
            q.phase = phases[p];
            q.band[0] = band (100, 10000, -12);
            q.band[0].place = Place::mid;
            const auto y = run (opposite, q), z = run (wave (1000, -10, 0.6), q);
            check ((std::string ("mid only leaves the sides alone, ") + names[p] + " phase, dB").c_str(), std::max (std::abs (db (std::abs (tone (y[0], 14400, 9600, 1000, 48000))) + 10), std::abs (db (std::abs (tone (z[0], 14400, 9600, 1000, 48000))) + 22)), 0.05);
        }
        for (int p = 0; p < 3; ++p)
        {
            double off = 0;
            Sound mixed = wave (1000, -10, 0.8);
            for (double& v : mixed[1]) v *= 0.6;
            const auto parts = [&] (const Sound& y, int sign) { return std::abs (tone (y[0], 24000, 9600, 1000, 48000) + (double) sign * tone (y[1], 24000, 9600, 1000, 48000)) / 2; };
            const double middle = parts (mixed, 1), sides = parts (mixed, -1);
            for (auto place : { Place::mid, Place::side })
                for (double u : { 0.0, 0.25, 0.5, 1.0 })
                    for (bool alone : { false, true })
                    {
                        Settings q;
                        q.phase = phases[p];
                        q.band[0] = band (100, 10000);
                        auto& a = q.band[0];
                        a.place = place;
                        a.only = u;
                        a.solo = alone;
                        a.range = -60;
                        a.ratio = 2;
                        a.knee = 0;
                        a.threshold = -50;
                        const auto y = run (mixed, q);
                        const double m = parts (y, 1) / middle, s = parts (y, -1) / sides, g = place == Place::mid ? m : s, rest = place == Place::mid ? s : m;
                        const double loud = place == Place::mid ? middle + (1 - u) * sides : sides + (1 - u) * middle;
                        off = std::max ({ off, std::abs (db (rest) - db (g + (1 - g) * u)), std::abs (db (g) + 0.5 * (db (loud) + 50)) });
                    }
            check ((std::string ("only that part: both gains follow the measured law, ") + names[p] + " phase, dB").c_str(), off, 0.3);
        }
        for (int p = 0; p < 3; ++p)
        {
            Settings q;
            q.phase = phases[p];
            q.band[0] = band (100, 10000);
            auto& a = q.band[0];
            a.place = Place::apart;
            a.range = -12;
            a.ratio = 100;
            a.threshold = -40;
            a.link = 0;
            Sound both = wave (1000, -10, 0.8);
            const auto thin = wave (1500, -60, 0.8);
            for (size_t n = 0; n < thin[0].size(); ++n) { both[0][n] += thin[0][n]; both[1][n] -= thin[0][n]; }
            const auto level = [&] (const Sound& y, double hz) { return db (std::abs (tone (y[0], 24000, 9600, hz, 48000))); };
            const auto y = run (both, q);
            check ((std::string ("mid and sides move apart, ") + names[p] + " phase, dB").c_str(), std::max (std::abs (level (y, 1000) + 22), std::abs (level (y, 1500) + 60)), 0.1);
            a.solo = true;
            const auto alone = run (both, q);
            check ((std::string ("alone it sounds the same, ") + names[p] + " phase, dB").c_str(), std::max (std::abs (level (alone, 1000) + 22), std::abs (level (alone, 1500) + 60)), 0.1);
            a.solo = false;
            a.range = 0;
            a.balance = 0.5;
            const auto tilted = run (both, q);
            check ((std::string ("balance turns down the middle only, ") + names[p] + " phase, dB").c_str(), std::max (std::abs (level (tilted, 1000) + 16.02), std::abs (level (tilted, 1500) + 60)), 0.1);
            a.place = Place::stereo;
            const auto right = run (wave (1000, -10, 0.8), q);
            check ((std::string ("in stereo it turns down the left side, ") + names[p] + " phase, dB").c_str(), std::max (std::abs (level (right, 1000) + 16.02), std::abs (db (std::abs (tone (right[1], 24000, 9600, 1000, 48000))) + 10)), 0.1);
        }
        Settings q;
        q.band[0] = band (100, 400);
        auto& k = q.band[0];
        k.range = -20;
        k.ratio = 20;
        k.external = true;
        const auto loud = wave (200, -5, 0.6);
        run (wave (200, -5, 0.6), q);
        const double silent = seen.back().moved[0];
        run (wave (200, -40, 0.6), q, 48000, 2, &loud);
        check ("an external band answers only to the sidechain, dB", std::max (std::abs (silent), 15 + seen.back().moved[0]), 0.1);
        k.external = false;
        k.ranged = true;
        k.sideLow = 2000;
        k.sideHigh = 8000;
        run (wave (4000, -5, 0.6), q);
        const double heard = seen.back().moved[0];
        run (wave (200, -5, 0.6), q);
        check ("a free range hears only that range, dB", std::max (15 + heard, std::abs (seen.back().moved[0])), 0.1);
        k.ranged = false;
        k.link = 0;
        auto left = wave (200, -5, 0.6);
        left[1] = wave (200, -60, 0.6)[1];
        const auto side = [&] (size_t c) { return db (std::abs (tone (run (left, q)[c], 14400, 9600, 200, 48000))) + (c == 0 ? 5 : 60); };
        const double apart = std::abs (side (1));
        k.link = 1;
        check ("link joins the two sides, dB", std::max ({ apart, std::abs (side (1) - side (0)), 10 + side (1) }), 0.1);
        check ("a wide knee also softens the way to the range, dB", std::abs (change ({ .threshold = -30, .range = -12, .ratio = 2, .knee = 24 }, 0) + 10.3125), 1e-9);
    }
    }

    // Changes while playing

    if (part ("changes"))
    {
    {
        const auto rough = [&] (const Settings& s, const Turn& turn)
        {
            const auto y = run (wave (300, -10, 1.5), s, 48000, 2, nullptr, turn);
            double most = 0;
            double z[4] {};
            for (size_t n = 0; n < y[0].size(); ++n)
            {
                double v = y[0][n];
                for (double& d : z) { const double next = v; v -= d; d = next; }
                if (n > 24000) most = std::max (most, std::abs (v));
            }
            return db (most);
        };
        for (int p = 0; p < 3; ++p)
        {
            Settings s;
            s.phase = phases[p];
            s.band[0] = band (20, 500, 9);
            s.band[1] = band (500, 5000, -9);
            const double still = rough (s, {});
            double loudest = -200;
            const auto turn = [&] (const std::function<void (Settings&)>& what) { auto other = s; what (other); const double v = rough (s, [other] (Multiband& m, size_t n) { if (n == 36000) m.set (other); }); std::printf (" %.0f", v); loudest = std::max (loudest, v); };
            turn ([] (Settings& q) { q.band[0].high = q.band[1].low = 250; });
            turn ([] (Settings& q) { q.band[0].high = 200; });
            turn ([] (Settings& q) { q.band[1].highSlope = 8; });
            turn ([] (Settings& q) { q.band[1].lowSlope = 1; });
            turn ([] (Settings& q) { q.band[1].on = false; });
            turn ([] (Settings& q) { q.band[0].mute = true; });
            turn ([] (Settings& q) { q.band[1].solo = true; });
            turn ([] (Settings& q) { q.band[0].level = -12; });
            turn ([] (Settings& q) { q.band[3] = q.band[1]; q.band[3].low = 6000; q.band[3].high = 9000; });
            std::printf (" (still %.0f)\n", still);
            check ((std::string ("changes while playing are smooth, ") + names[p] + " phase, dB").c_str(), loudest, std::max (still + 20, -65.0));
        }
        {
            Settings g;
            g.band[0] = band (20, 500, 9, 0);
            g.band[1] = band (500, 5000, -9, 0, 3);
            const double still = rough (g, {});
            double loudest = -200;
            for (int k = 0; k < 4; ++k)
            {
                auto moved = g;
                if (k == 0) moved.band[0].high = moved.band[1].low = 250;
                if (k == 1) moved.band[1].high = 1500;
                if (k == 2) moved.band[1].level = 12;
                if (k == 3) moved.band[1].lowSlope = 2;
                loudest = std::max (loudest, rough (g, [moved] (Multiband& m, size_t n) { if (n == 36000) m.set (moved); }));
            }
            check ("and with unequal slopes, dynamic phase, dB", loudest, std::max (still + 20, -65.0));
        }
        Settings s;
        s.band[0] = band (200, 2000, 9);
        auto other = s;
        double most = 0;
        const auto y = run (wave (300, -20, 3), s, 48000, 2, nullptr, [&] (Multiband& m, size_t n) { if (n % 24000 == 12000) { other.phase = phases[(n / 24000) % 3]; m.set (other); } });
        for (double v : y[0]) most = std::max (most, std::abs (v));
        check ("switching phase never gets louder, dB", db (most), -10.5);
    }
    {
        double most = 0;
        for (int round = 0; round < 60; ++round)
        {
            const auto any = [&]
            {
                Settings s;
                s.phase = phases[dice() % 3];
                for (auto& q : s.band)
                {
                    q.used = dice() % 4 > 0;
                    q.low = 20 * std::pow (1000, flat (dice) + 0.5);
                    q.high = 20 * std::pow (1000, flat (dice) + 0.5);
                    if (q.low > q.high) std::swap (q.low, q.high);
                    q.high = std::max (q.high, q.low * 1.05);
                    q.lowSlope = std::array { 1, 2, 4, 6, 8 }[dice() % 5];
                    q.highSlope = std::array { 1, 2, 4, 6, 8 }[dice() % 5];
                    q.level = 12 * flat (dice);
                    q.range = 48 * flat (dice);
                    q.expand = dice() % 2;
                    q.attack = 0.1;
                    q.release = 10;
                    q.look = dice() % 2 ? 20 * (flat (dice) + 0.5) : 0;
                    q.place = (Place) (dice() % 4);
                    q.balance = 2 * flat (dice);
                }
                return s;
            };
            const auto y = run (noise, any(), 44100, 2, nullptr, [&] (Multiband& m, size_t n) { if (n % 3000 == 0) m.set (any()); });
            for (const auto& c : y) for (double v : c) most = std::isfinite (v) ? std::max (most, std::abs (v)) : 1e9;
        }
        check ("wild changes never blow up, dB", db (most), 90);
    }
    }

    // Cost

    if (part ("cost"))
    {
    for (int turn = 0; turn < 4; ++turn)
    {
        const int p = turn % 3;
        const bool uneven = turn == 3;
        Settings s;
        s.phase = phases[p];
        for (size_t n = 0; n < 6; ++n) { s.band[n] = band (n == 0 ? 20 : 40 * std::pow (3, n), n == 5 ? 20000 : 40 * std::pow (3, n + 1)); s.band[n].range = -12; s.band[n].link = 0; if (uneven) { s.band[n].lowSlope = n % 2 ? 1 : 6; s.band[n].highSlope = n % 2 ? 8 : 1; } }
        Multiband m;
        m.set (s);
        m.prepare (48000);
        Multiband::Seen last;
        double longest = 0;
        const auto began = std::chrono::steady_clock::now();
        for (int block = 0; block < 1500; ++block)
        {
            const auto from = std::chrono::steady_clock::now();
            for (size_t n = 0; n < 64; ++n) { const size_t at = ((size_t) block * 64 + n) % 48000; double io[2] { noise[0][at], noise[1][at] }; m.next (io, io, 2, last); }
            if (block > 20) longest = std::max (longest, std::chrono::duration<double> (std::chrono::steady_clock::now() - from).count());
        }
        const double spent = std::chrono::duration<double> (std::chrono::steady_clock::now() - began).count();
        std::printf ("     slowest block of 64 samples: %.0f %% of its time\n", 100 * longest / (64 / 48000.0));
        check ((std::string ("share of one core with six bands, ") + names[p] + (uneven ? " phase, unequal slopes, %" : " phase, %")).c_str(), 100 * spent / 2, 12);
    }
    }

    return good ? 0 : 1;
}
