#include "Fit.h"
#include "Smart.h"
#include <chrono>
#include <cstdio>
#include <random>
using namespace openwork;
using namespace openwork::eq;

int main()
{
    bool good = true;
    const auto check = [&] (const char* name, double x, double limit) { good = good && x <= limit; std::printf ("%-4s %-62s %.4g (limit %g)\n", x <= limit ? "ok" : "FAIL", name, x, limit); };
    const auto near = [] (const std::vector<Ring>& r, double hz) { const Ring* best = nullptr; for (const auto& x : r) if (std::abs (std::log2 (x.hz / hz)) < 0.03) best = &x; return best; };
    std::mt19937 dice (3);

    const auto pink = [&] (double rate, double seconds, const std::vector<Band>& shape)
    {
        std::vector<float> out ((size_t) (rate * seconds));
        std::array<double, 12> pole {}, gain {}, state {};
        for (int i = 0; i < 12; ++i) { const double w = 2 * std::numbers::pi * 8 * std::exp2 (i) / rate; pole[(size_t) i] = std::exp (-w); gain[(size_t) i] = w * std::pow (2.0, -i * 0.5) * 6; }
        std::normal_distribution<double> d;
        std::vector<Design> filters;
        for (const auto& b : shape) filters.push_back (design (b.shape, b.order, b.frequency, b.gain, b.q, rate));
        std::vector<std::array<SvfState, maxSections>> memory (filters.size());
        for (auto& x : out)
        {
            double sum = 0;
            const double in = d (dice);
            for (size_t i = 0; i < 12; ++i) sum += state[i] = pole[i] * state[i] + gain[i] * in;
            for (size_t f = 0; f < filters.size(); ++f)
                for (int s = 0; s < filters[f].count; ++s) sum = memory[f][(size_t) s].tick (sum, SvfCoefficients::from (filters[f].digital[(size_t) s]));
            x = (float) (0.05 * sum);
        }
        return out;
    };
    const auto bell = [] (double hz, double db, double q) { Band b; b.on = true; b.frequency = hz; b.gain = db; b.q = q; return b; };
    const auto hear = [&] (const std::vector<float>& x, double rate) { Listen l; l.begin (rate); for (size_t i = 0; i < x.size(); i += 500) l.add (x.data() + i, nullptr, (int) std::min<size_t> (500, x.size() - i)); return l; };

    // Listening

    const auto plain = hear (pink (48000, 40, {}), 48000);
    const std::vector<Band> wrong { bell (250, 6, 0.8), bell (3000, -6, 0.7) };
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        const auto l = hear (pink (rate, 24, wrong), rate);
        const auto a = l.curve(), b = hear (pink (rate, 24, {}), rate).curve();
        std::vector<double> hz;
        for (int i = 0; i < Listen::points; ++i) hz.push_back (Listen::hertz (i));
        const auto truth = levels (wrong, hz, rate);
        double worst = 0;
        for (size_t i = 30; i < 158; ++i) worst = std::max (worst, std::abs (a[i] - b[i] - truth[i]));
        check ("the curve shows what an equaliser did, dB off at worst", worst, 1);
    }
    check ("steady noise settles", plain.settled() ? 0 : 1, 0);
    check ("silence is not listened to", hear (std::vector<float> (480000), 48000).seconds(), 0);

    // Match

    Target flat = average ({ plain.curve() });
    const auto heard = hear (pink (48000, 24, wrong), 48000).curve();
    Wish wish;
    wish.gentle = false;
    const auto left = [&] (const std::vector<Band>& bands, const std::vector<Band>& had)
    {
        std::vector<double> hz;
        for (int i = 0; i < Listen::points; ++i) hz.push_back (Listen::hertz (i));
        const auto l = levels (bands, hz, 48000), t = levels (wrong, hz, 48000), h = levels (had, hz, 48000);
        double sum = 0, square = 0, n = 0;
        for (size_t i = 17; i < 160; ++i) { const double e = l[i] + t[i] + h[i]; sum += e; square += e * e; n += 1; }
        return std::sqrt (square / n - sum * sum / n / n);
    };
    const auto t0 = std::chrono::steady_clock::now();
    const auto fixed = match (heard, flat, wish, {}, 48000);
    check ("time to match, ms", std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count(), 60);
    check ("match undoes two errors, dB left", left (fixed, {}), 0.6);
    check ("with few bands", (double) fixed.size(), 3);
    const std::vector<Band> own { bell (250, -6, 0.8) };
    check ("a band set by hand is taken into account, dB left", left (match (heard, flat, wish, own, 48000), own), 0.6);
    wish.amount = -1;
    double same = 0;
    for (const auto& b : match (heard, flat, wish, {}, 48000)) if (b.gain * (b.frequency < 900 ? 1 : -1) < 0) same += 1;
    check ("a negative amount does the opposite, bands the wrong way", same, 0);
    wish.amount = 1;
    wish.gentle = true;
    flat.spread.fill (8);
    check ("sound within the usual range is left alone, bands", (double) match (heard, flat, wish, {}, 48000).size(), 0);
    flat.spread.fill (3);
    double most = 0;
    for (const auto& b : match (heard, flat, wish, {}, 48000)) most = std::max (most, std::abs (b.gain));
    check ("sound outside it is moved to its edge, largest gain in dB", most, 4.5);
    wish = { 1, 1000, 8000, 4, false, false };
    double outside = 0;
    for (const auto& b : match (heard, flat, wish, {}, 48000)) if (b.frequency < 900) outside += 1;
    check ("the chosen frequency range is kept, bands outside", outside, 0);
    wish = { 1, 40, 16000, 4, false, true };
    double lopsided = 0;
    for (const auto& b : match (heard, flat, wish, {}, 48000)) if (! b.automatic || b.range >= 0 || b.gain < 0) lopsided += 1;
    check ("moving bands only cut, or give back a boost", lopsided, 0);

    std::vector<double> hz2;
    for (int i = 0; i < Listen::points; ++i) hz2.push_back (Listen::hertz (i));
    double wildest = 0, boosts = 0, chased = 0, trace = 0;
    for (double slope : { 0.0, -3.0, 2.0 })
        for (int most2 : { 1, 2, 4, 8 })
            for (bool gentle : { false, true })
            {
                const auto l = levels ({ bell (250, 14, 0.8), bell (1800, 9, 14) }, hz2, 48000);
                Listen::Curve c;
                for (size_t i = 0; i < c.size(); ++i) c[i] = (float) l[i];
                for (const auto& b : match (c, line (slope), { 1, 40, 16000, most2, gentle, false }, {}, 48000))
                {
                    if (slope == 0 && b.q > 3) (gentle ? chased : trace) = std::max (gentle ? chased : trace, std::abs (b.gain));
                    wildest = std::max (wildest, std::abs (b.gain));
                    if (slope == 0 && gentle) boosts = std::max (boosts, b.gain);
                }
            }
    check ("no band is ever extreme, largest gain in dB", wildest, 15);
    check ("by default a narrow 9 dB spike is left to the resonance finder, dB", chased, 0);
    check ("without the usual range it is mostly left alone, dB", trace, 2);
    check ("by default a big bump causes no boosts elsewhere, dB", boosts, 1.5);

    // Resonances

    const std::vector<Band> ring { bell (420, 12, 20), bell (1800, 11, 22), bell (5200, 10, 25) };
    auto x = pink (48000, 30, ring);
    for (size_t i = 0; i < x.size(); ++i)
        for (int k = 1; k <= 3; ++k) x[i] += (float) (0.02 / k * std::sin (2 * std::numbers::pi * 220 * k * (double) i / 48000));
    const auto found = rings (hear (x, 48000));
    for (const auto& r : found) std::printf ("     %.0f Hz, Q %.1f, %.1f dB over%s\n", r.hz, r.q, r.over, r.note ? ", probably a note" : "");
    double missed = 0, far = 0;
    for (const auto& b : ring)
    {
        const auto* r = near (found, b.frequency);
        if (r == nullptr || r->note) missed += 1;
        else far = std::max (far, std::abs (r->hz / b.frequency - 1) * 100);
    }
    check ("three resonances are found, missed", missed, 0);
    check ("at the right place, percent off", far, 2);
    const auto* held = near (found, 220);
    check ("a held note is marked as one", held == nullptr || held->note ? 0 : 1, 0);
    double loose = 0;
    for (const auto& r : found) if (! r.note && near ({ r }, 420) == nullptr && near ({ r }, 1800) == nullptr && near ({ r }, 5200) == nullptr) loose += 1;
    check ("nothing else is called a resonance", loose, 0);
    check ("plain noise has none", (double) rings (plain).size(), 0);

    std::vector<float> tune ((size_t) 48000 * 30);
    double phase = 0, hz = 220;
    for (size_t i = 0; i < tune.size(); ++i)
    {
        if (i % 14400 == 0) hz = 110 * std::exp2 (std::uniform_int_distribution<int> (0, 24) (dice) / 12.0);
        phase += hz / 48000;
        const double fade = std::exp (-(double) (i % 14400) / 9000);
        for (int k = 1; k <= 8; ++k) tune[i] += (float) (0.1 * fade / k * std::sin (2 * std::numbers::pi * k * phase));
    }
    double called = 0;
    for (const auto& r : rings (hear (tune, 48000))) if (! r.note) { called += 1; std::printf ("     melody: %.0f Hz, %.1f dB\n", r.hz, r.over); }
    check ("a melody is not called a resonance", called, 0);

    // Width

    {
        Band bass = still ({ 100, 1, 0 }, false), top = bass, tilt = bass;
        bass.shape = Shape::lowShelf; bass.frequency = 180; bass.q = 0.7; bass.gain = 6;
        top.shape = Shape::highShelf; top.frequency = 5000; top.q = 0.7; top.gain = -4;
        const auto pair = [&] (const std::vector<Band>& onSides, double level, double left)
        {
            const auto m = pink (48000, 30, {}), s = pink (48000, 30, onSides);
            auto a = m, b = s;
            for (size_t i = 0; i < a.size(); ++i)
            {
                const double side = level * s[(s.size() / 2 + i) % s.size()], l = left * (m[i] + side), r = m[i] - side;
                a[i] = (float) ((l + r) / 2);
                b[i] = (float) ((l - r) / 2);
            }
            Listen heard;
            heard.begin (48000);
            heard.add (a.data(), b.data(), (int) a.size());
            return heard;
        };
        const auto mine = pair ({ bass, top }, 0.3, 1), other = pair ({}, 0.3, 1);
        Target t = average ({ other.curve() });
        t.width = other.width();
        t.wide = hasSides (t.width);
        const auto bands = widen (mine.width(), mine.curve(), t, 1, {}, 48000);
        for (const auto& b : bands) std::printf ("     width: %.0f Hz, %+.1f dB, Q %.2f\n", b.frequency, b.gain, b.q);
        const std::vector<double> at { 60, 100, 1000, 2000, 9000, 12000 }, wanted { -6, -5.6, 0, 0.1, 3.8, 3.9 };
        const auto got = levels (bands, at, 48000);
        double worst = 0;
        for (size_t i = 0; i < at.size(); ++i) worst = std::max (worst, std::abs (got[i] - wanted[i]));
        check ("width: the sides move to the target's width, worst dB", worst, 0.9);
        check ("  with bands on the sides only", (double) std::count_if (bands.begin(), bands.end(), [] (const Band& b) { return b.place != Place::side; }) + (bands.size() > 4 ? 1 : 0), 0);
        double rest = 0;
        for (const auto& b : widen (mine.width(), mine.curve(), t, 1, bands, 48000)) rest = std::max (rest, std::abs (b.gain));
        check ("  bands that are already there count, dB left", rest, 1);
        const auto half = levels (widen (mine.width(), mine.curve(), t, 0.5, {}, 48000), at, 48000);
        check ("  half the amount, half the change", std::abs (half[0] / got[0] - 0.5), 0.12);
        const auto mono = pair ({}, 0, 1), leaning = pair ({}, 0.3, 1.122);
        check ("  a mono sound or a mono target changes nothing", (double) (widen (mono.width(), mono.curve(), t, 1, {}, 48000).size() + (hasSides (mono.width()) ? 1 : 0)), 0);
        check ("  a louder left side is seen, dB from 1", std::abs (leaning.lean() - 1), 0.15);
    }

    // Cuts

    Band low = edge (true, 60), high = edge (false, 9000);
    low.order = high.order = 8;
    const auto e = ends (hear (pink (48000, 24, { low, high }), 48000).curve());
    std::printf ("     ends at %.0f and %.0f Hz\n", e.low, e.high);
    check ("the low cut stays below the sound", e.low > 20 && e.low < 60 ? 0 : 1, 0);
    check ("the high cut stays above it", e.high > 9000 && e.high < 18000 ? 0 : 1, 0);
    check ("full-range sound needs neither", ends (plain.curve()).low + ends (plain.curve()).high, 0);
    return good ? 0 : 1;
}
