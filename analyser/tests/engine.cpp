#include "Measure.h"
#include "Plan.h"
#include <chrono>
#include <cstdio>
#include <random>

using namespace openwork;
using namespace openwork::analyser;

static bool good = true;
static void check (const char* name, bool ok) { good = good && ok; std::printf ("%-4s %s\n", ok ? "ok" : "FAIL", name); }
static bool close (double a, double b, double by) { return std::abs (a - b) <= by; }

int main()
{
    constexpr double pi = std::numbers::pi;

    // Needles

    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        Needle vu;
        vu.prepare (rate);
        double rest = 0, top = 0, reached = 0;
        for (int i = 0; i < 4 * rate; ++i) rest = vu.add (std::sin (2 * pi * 1000 * i / rate));
        vu.reset();
        for (int i = 0; i < 2 * rate; ++i)
        {
            const double v = vu.add (std::sin (2 * pi * 1000 * i / rate));
            top = std::max (top, v);
            if (reached == 0 && v > 0.99 * rest) reached = i / rate;
        }
        int fall = 0;
        while (vu.add (0) > 0.01 * rest) ++fall;
        std::printf ("     VU at %.0f: 99 %% after %.0f ms, %.2f %% too far, back after %.0f ms, sine %.4f\n", rate, reached * 1000, 100 * (top / rest - 1), fall / rate * 1000, rest * pi / 2);
        check ("VU: 300 ms, and 1 to 1.5 % overshoot, as in IEC 60268-17", close (reached, 0.3, 0.01) && top / rest > 1.01 && top / rest < 1.015 && close (fall / rate, 0.3, 0.03) && close (rest * pi / 2, 1, 0.003));
        Needle same;
        same.prepare (rate);
        vu.reset();
        bool alike = true;
        for (int i = 0; i < 9000; ++i) { const double x = std::sin (i * 0.1) * (i < 4000 ? 1 : 0.2); alike = alike && std::abs (vu.add (x) - same.add (x, 1, 1)) < 1e-12; }
        check ("VU: normal speed is the standard one", alike);

        for (bool second : { false, true })
        {
            struct Burst { double ms, under, loose; };
            const std::vector<Burst> table = second ? std::vector<Burst> { { 100, 0, 0.5 }, { 10, 2, 0.5 }, { 5, 4, 0.75 }, { 1.5, 9, 1 }, { 0.5, 17, 2 } } : std::vector<Burst> { { 10, 1, 0.5 }, { 5, 2, 0.5 }, { 3, 4, 1 }, { 0.4, 15, 4 } };
            bool fits = true;
            std::printf ("     type %s at %.0f:", second ? "II" : "I", rate);
            for (const auto& b : table)
            {
                Programme p;
                p.prepare (rate, second);
                double most = 0;
                for (int i = 0; i < 0.3 * rate; ++i) most = std::max (most, p.add (i < b.ms * rate / 1000 ? std::sin (2 * pi * 5000 * i / rate) : 0));
                std::printf (" %.1f ms %.1f dB", b.ms, level (most));
                fits = fits && close (-level (most), b.under, b.loose);
            }
            Programme p;
            p.prepare (rate, second);
            double steady = 0;
            for (int i = 0; i < 3 * rate; ++i) steady = std::max (steady, p.add (std::sin (2 * pi * 1000 * i / rate)));
            const double goal = steady * std::pow (10, (second ? -24 : -20) / 20.0);
            int back = 0;
            while (p.add (0) > goal) ++back;
            std::printf (", back in %.2f s, sine %.2f dB\n", back / rate, level (steady));
            check (second ? "BBC and EBU: bursts and fall of type II in IEC 60268-10" : "DIN and Nordic: bursts and fall of type I in IEC 60268-10", fits && close (back / rate, second ? 2.8 : 1.7, second ? 0.3 : 0.3) && close (level (steady), 0, 0.1));
        }
        Average k;
        k.prepare (rate);
        double at = 0;
        for (int i = 0; i < 0.6 * rate; ++i) at = k.add (std::sin (2 * pi * 1000 * i / rate));
        check ("K-meter: 99 % after 600 ms", close (std::sqrt (2 * at), 0.99, 0.01));
    }

    // Bits

    {
        std::mt19937 random (3);
        std::uniform_int_distribution<int> any (-(1 << 23) + 1, (1 << 23) - 1);
        for (int depth : { 16, 20, 24 })
        {
            Bits::Count c;
            for (int i = 0; i < 20000; ++i) Bits::add (c, (double) ((any (random) >> (24 - depth)) << (24 - depth)) / (1 << 23));
            check ("bits: 16, 20 and 24 are told apart", Bits::used (c) == depth && c.finer == 0);
        }
        Bits::Count c;
        for (int i = 0; i < 1000; ++i) Bits::add (c, 0.7 * std::sin (i * 0.1));
        check ("bits: finer than 24 is seen", c.finer > 900 && close (c.high, 0.7, 0.001));
        Bits::Count silent;
        Bits::add (silent, 0);
        Bits::add (silent, -1);
        check ("bits: silence uses none, full scale counts as over", silent.over == 1 && silent.samples == 2);
    }

    // Spectrum

    for (int shape = 0; shape < 3; ++shape)
        for (int size : { 1024, 16384 })
        {
            Shot s;
            s.set (size, shape);
            std::vector<float> a ((size_t) size), b ((size_t) size);
            const int bin = size / 16;
            for (int i = 0; i < size; ++i) { a[(size_t) i] = (float) std::sin (2 * pi * bin * i / size); b[(size_t) i] = (float) (0.1 * std::sin (2 * pi * 2 * bin * i / size + 0.5)); }
            s.take (a.data(), b.data());
            check ("spectrum: a full sine reads 0 dB on its own side only", close (level (std::abs (s.one[(size_t) bin])), 0, 0.01) && close (level (std::abs (s.two[(size_t) (2 * bin)])), -20, 0.01) && level (std::abs (s.one[(size_t) (2 * bin)])) < -90 && level (std::abs (s.two[(size_t) bin])) < -90);
        }
    {
        Shot s;
        s.set (4096, 2);
        std::vector<float> a (4096), b (4096);
        for (int i = 0; i < 4096; ++i) a[(size_t) i] = (float) std::sin (2 * pi * 200.5 * i / 4096);
        s.take (a.data(), b.data());
        check ("spectrum: flat top reads right between two lines", close (level (std::abs (s.one[200])), 0, 0.02));
    }

    // Correlation

    {
        const double rate = 48000;
        std::mt19937 random (1);
        std::normal_distribution<float> hiss (0, 0.1f);
        std::vector<float> l (96000), r (96000);
        const auto run = [&] (auto&& pair) { Alike a; a.set (32, 1, rate); for (size_t i = 0; i < l.size(); ++i) pair (l[i], r[i], (double) i); a.process (l.data(), r.data(), (int) l.size(), 0.5); return a; };
        const auto same = run ([&] (float& x, float& y, double) { x = y = hiss (random); });
        const auto turned = run ([&] (float& x, float& y, double) { x = hiss (random); y = -x; });
        const auto apart = run ([&] (float& x, float& y, double) { x = hiss (random); y = hiss (random); });
        const auto split = run ([&] (float& x, float& y, double i) { const double t = 2 * pi * i / rate; x = (float) (0.2 * std::sin (100 * t) + 0.2 * std::sin (5000 * t)); y = (float) (0.2 * std::sin (100 * t) - 0.2 * std::sin (5000 * t)); });
        bool one = true, minus = true, none = true;
        double low = 0, high = 0;
        for (int i = 0; i < 32; ++i)
        {
            one = one && same.at (i) > 0.999;
            minus = minus && turned.at (i) < -0.999;
            none = none && (i < 12 || std::abs (apart.at (i)) < 0.4);
            if (std::abs (std::log2 (split.hz (i) / 100)) < 0.3) low = split.at (i);
            if (std::abs (std::log2 (split.hz (i) / 5000)) < 0.3) high = split.at (i);
        }
        check ("correlation: equal, turned over and unrelated", one && minus && none);
        check ("correlation: bass together and treble apart are told apart", low > 0.99 && high < -0.99);
        for (size_t i = 0; i < l.size(); ++i) { const double t = 2 * pi * (double) i / rate; l[i] = (float) (0.2 * std::sin (100 * t) + 0.2 * std::sin (15000 * t)); r[i] = (float) (0.2 * std::sin (100 * t) - 0.2 * std::sin (15000 * t)); }
        Kinship wide, narrow;
        wide.process (l.data(), r.data(), (int) l.size(), 0.3, false, rate);
        narrow.process (l.data(), r.data(), (int) l.size(), 0.3, true, rate);
        check ("correlation: highs turned over cancel the bass, unless only the lows are heard", std::abs (wide.now()) < 0.01 && narrow.now() > 0.95);
        const std::vector<float> none2 (96000, 0.0f);
        wide.process (none2.data(), none2.data(), 96000, 0.05, false, rate);
        check ("correlation: silence is silent and keeps the lowest", ! wide.heard() && wide.settled());
        Alike a;
        a.set (64, 1, rate);
        const auto from = std::chrono::steady_clock::now();
        a.process (l.data(), r.data(), 48000, 1);
        const double cost = std::chrono::duration<double> (std::chrono::steady_clock::now() - from).count();
        std::printf ("     64 bands: %.1f %% of a core\n", 100 * cost);
        check ("correlation: 64 bands stay light", cost < 0.12);
    }

    // Tuner

    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        Pitch p;
        p.prepare (rate);
        double worst = 0;
        std::vector<float> x ((size_t) p.length());
        for (double hz : { 41.2, 82.41, 110.0, 196.3, 329.0, 440.0, 441.7, 880.0, 1318.5, 2637.0, 4186.0 })
            for (int kind = 0; kind < 3; ++kind)
            {
                for (int i = 0; i < p.length(); ++i)
                {
                    const double t = 2 * pi * hz * i / rate;
                    x[(size_t) i] = (float) (0.2 * (kind == 0 ? std::sin (t) : kind == 1 ? std::sin (t) + 0.6 * std::sin (2 * t + 1) + 0.4 * std::sin (3 * t + 2) + 0.2 * std::sin (4 * t) : 0.25 * std::sin (t) + std::sin (2 * t + 1) + 0.7 * std::sin (3 * t)));
                }
                if (kind > 0 && 4 * hz > 0.45 * rate) continue;
                const double off = 1200 * std::log2 (p.find (x.data()).hz / hz);
                worst = std::max (worst, std::isfinite (off) ? std::abs (off) : 9999);
                if (! (std::abs (off) < 0.5)) std::printf ("     %.1f Hz kind %d at %.0f: %.2f cents\n", hz, kind, rate, off);
            }
        std::printf ("     tuner at %.0f: within %.3f cents\n", rate, worst);
        check ("tuner: from 41 to 4186 Hz within half a cent, strong overtones too", worst < 0.5);
        std::mt19937 random (9);
        std::normal_distribution<float> hiss (0, 0.1f);
        for (auto& v : x) v = hiss (random);
        check ("tuner: noise is no note, silence neither", p.find (x.data()).clear < 0.5 && p.find (std::vector<float> (x.size()).data()).hz == 0);
    }

    // Layouts

    {
        const auto sound = [] (const Plan& p)
        {
            const auto l = p.lay ({ 0, 0, 1300, 700 }, 6);
            double area = 0;
            for (size_t i = 0; i < l.cells.size(); ++i)
            {
                const auto& a = l.cells[i].box;
                area += a.w * a.h;
                if (a.x < -0.001 || a.y < -0.001 || a.x + a.w > 1300.001 || a.y + a.h > 700.001 || a.w <= 0 || a.h <= 0) return false;
                for (size_t k = i + 1; k < l.cells.size(); ++k)
                {
                    const auto& b = l.cells[k].box;
                    if (a.x < b.x + b.w - 0.001 && b.x < a.x + a.w - 0.001 && a.y < b.y + b.h - 0.001 && b.y < a.y + a.h - 0.001) return false;
                }
            }
            for (const auto& b : l.bars) area += b.box.w * b.box.h;
            return p.empty() || close (area, 1300 * 700, 1);
        };
        auto p = Plan::read ("h(v(loud:600,true:400):270,v(spec:500,gram:500):460,v(gonio:620,corr:380):270)");
        check ("layout: read and written the same", p.all().size() == 6 && Plan::read (p.text()) == p && sound (p));
        p.trade (loud, gonio);
        check ("layout: two trade places", p.all()[0] == gonio && sound (p));
        const auto l = p.lay ({ 0, 0, 1300, 700 }, 6);
        const double was = l.cells[0].box.w;
        p.drag (l.bars[1], 50, 90);
        const auto after = p.lay ({ 0, 0, 1300, 700 }, 6);
        double widest = 0;
        for (const auto& c : after.cells) if (c.module == gonio) widest = c.box.w;
        check ("layout: a bar moves by what it is dragged", (close (widest, was + 50, 0.01) || l.bars[1].across == false) && sound (p));
        std::mt19937 random (7);
        bool fine = true;
        for (int i = 0; i < 20000 && fine; ++i)
        {
            const int m = (int) (random() % modules), b = (int) (random() % modules);
            const auto look = p.lay ({ 0, 0, 1300, 700 }, 6);
            switch (random() % 5)
            {
                case 0: p.hide (m); break;
                case 1: p.add (m, look); break;
                case 2: p.trade (m, b); break;
                case 3: if (p.has (b)) p.put (m, b, (Plan::Side) (random() % 4)); break;
                default: if (! look.bars.empty()) p.drag (look.bars[random() % look.bars.size()], (double) (random() % 400) - 200, 90);
            }
            auto v = p.all();
            std::sort (v.begin(), v.end());
            fine = sound (p) && std::adjacent_find (v.begin(), v.end()) == v.end() && Plan::read (p.text()).all() == p.all();
        }
        check ("layout: 20000 random moves leave no gap, overlap or double", fine);
        bool safe = true;
        for (const char* t : { "", "h(", "h()", "v(h(v(", "loud:999999999999", "x:5", "h(loud,loud,loud)", "h(loud:-5,spec:0)", ")))", "h(,,,)", ":::", "h(spec" }) safe = safe && sound (Plan::read (t));
        check ("layout: broken text does no harm", safe && Plan::read ("h(loud,loud)").all().size() == 1);
        while (! p.empty()) p.hide (p.all()[0]);
        p.add (vu, {});
        check ("layout: an empty window takes a module", p.all().size() == 1 && sound (p));
    }
    std::printf ("%s\n", good ? "PASS" : "FAIL");
    return good ? 0 : 1;
}
