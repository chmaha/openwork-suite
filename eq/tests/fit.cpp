#include "Fit.h"
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <random>
using namespace openwork::eq;

int main()
{
    bool good = true;
    const auto check = [&] (const char* name, bool ok) { good = good && ok; std::printf ("%-4s %s\n", ok ? "ok" : "FAIL", name); };
    std::mt19937 dice (4);
    const auto pick = [&] (double a, double b) { return std::uniform_real_distribution<double> (a, b) (dice); };
    Goal g;
    for (int i = 0; i < 120; ++i) g.hz.push_back (12 * std::pow (20000.0 / 12, i / 119.0));
    g.weight.assign (120, 1);
    const auto error = [&] (const std::vector<Band>& b) { const auto l = levels (b, g.hz, g.rate); double s = 0; for (size_t i = 0; i < l.size(); ++i) { const double e = std::max (l[i], g.floor) - std::max (g.db[i], g.floor); s += e * e; } return std::sqrt (s / (double) l.size()); };

    g.db.assign (120, 0);
    check ("a flat line needs no bands", fit (g).empty());

    double worst = 0, sum = 0, slowest = 0;
    int extra = 0, rounds = 60;
    for (int round = 0; round < rounds; ++round)
    {
        std::vector<Band> truth;
        const int bells = 1 + round % 3;
        for (int i = 0; i < bells; ++i)
        {
            Band b;
            b.frequency = 60 * std::pow (150.0, (i + pick (0.2, 0.8)) / bells);
            b.gain = pick (2, 9) * (pick (0, 1) < 0.5 ? -1 : 1);
            b.q = pick (0.4, 2);
            truth.push_back (b);
        }
        if (round % 2) { Band b; b.shape = Shape::highShelf; b.frequency = pick (4000, 9000); b.gain = pick (-6, 6); truth.push_back (b); }
        if (round % 4 == 2) { Band b; b.shape = Shape::lowCut; b.order = 4; b.frequency = pick (25, 60); truth.push_back (b); }
        g.floor = -15;
        g.db = levels (truth, g.hz, g.rate);
        double drift = 0;
        for (auto& v : g.db) { drift += pick (-0.15, 0.15) - drift * 0.1; v += drift; }
        const auto t = std::chrono::steady_clock::now();
        const auto found = fit (g);
        slowest = std::max (slowest, std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t).count());
        const double e = error (found);
        worst = std::max (worst, e);
        sum += e;
        extra += (int) found.size() - (int) truth.size();
    }
    std::printf ("     average error %.2f dB, worst %.2f dB, %.2f bands more than needed, slowest %.0f ms\n", sum / rounds, worst, (double) extra / rounds, slowest);
    check ("drawn curves are followed", sum / rounds < 0.5 && worst < 1.2);
    check ("with few bands", extra < rounds);
    check ("quickly", slowest < 1000);

    g.floor = -14;
    g.close = 0.25;
    g.most = 12;
    double far = 0;
    for (int humps = 2; humps <= 6; ++humps)
        for (double size : { 3.0, 5.0, 8.0 })
        {
            for (size_t i = 0; i < 120; ++i)
            {
                g.db[i] = 0;
                for (int k = 1; k <= humps; ++k) g.db[i] += (k % 2 ? 1 : -1) * size * std::exp (-std::pow (((double) i / 119 - (double) k / (humps + 1)) * (humps + 1) / 0.33, 2));
            }
            const auto l = levels (fit (g), g.hz, g.rate);
            for (size_t i = 0; i < 120; ++i) far = std::max (far, std::abs (l[i] - g.db[i]));
        }
    std::printf ("     several humps of one size: %.2f dB off at most\n", far);
    check ("several humps of one size are followed", far < 1);

    g.floor = -15;
    g.db.assign (120, 0);
    for (size_t i = 0; i < 120; ++i) g.db[i] = g.hz[i] < 40 ? -40 : g.hz[i] < 80 ? -40 * (1 - std::log2 (g.hz[i] / 40)) : 0;
    const auto cut = fit (g);
    check ("a line falling off the bottom becomes a cut", ! cut.empty() && cut.front().shape == Shape::lowCut);
    return good ? 0 : 1;
}
