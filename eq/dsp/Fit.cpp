#include "Fit.h"
#include <cstddef>
#include <limits>

namespace openwork::eq
{
namespace
{
using Line = std::vector<double>;

bool isCut (Shape s) { return s == Shape::lowCut || s == Shape::highCut; }
double decibel (double power) { return 10 * std::log10 (power + 1e-14); }

Line level (const Band& b, const Line& hz, double rate)
{
    const auto d = prototype (b.shape, b.order, b.frequency, b.gain, b.q, rate);
    Line out (hz.size());
    for (size_t i = 0; i < hz.size(); ++i) out[i] = decibel (analoguePower (d, 2 * std::numbers::pi * hz[i] / rate));
    return out;
}

struct Set
{
    std::vector<Band> bands;
    std::vector<Line> parts;
    double cost = 0;
    double score() const { double sum = 0; for (const auto& b : bands) sum += std::abs (b.gain); return cost * (1 + sum / 20); }
};

class Fitter
{
public:
    explicit Fitter (const Goal& g) : goal (g)
    {
        double all = 0;
        for (double w : g.weight) all += w * w;
        total = std::max (all, 1e-9);
    }

    Set start() const { Set s; s.cost = cost (s.parts); return s; }

    Set with (Set s, const Band& b) const
    {
        s.bands.push_back (held (b));
        s.parts.push_back (level (s.bands.back(), goal.hz, goal.rate));
        s.cost = cost (s.parts);
        return s;
    }

    Set without (Set s, size_t i) const
    {
        s.bands.erase (s.bands.begin() + (std::ptrdiff_t) i);
        s.parts.erase (s.parts.begin() + (std::ptrdiff_t) i);
        s.cost = cost (s.parts);
        return s;
    }

    Line left (const Set& s) const
    {
        Line r (goal.hz.size());
        for (size_t i = 0; i < r.size(); ++i)
        {
            double sum = 0;
            for (const auto& p : s.parts) sum += p[i];
            r[i] = goal.weight[i] > 0 ? std::max (goal.db[i], goal.floor) - std::max (sum, goal.floor) : 0;
        }
        return r;
    }

    // Levenberg-Marquardt

    void refine (Set& s, int rounds) const
    {
        const size_t count = s.bands.size() * 3, points = goal.hz.size();
        if (count == 0) return;
        double damping = 1e-2;
        for (int round = 0; round < rounds; ++round)
        {
            const auto r = left (s);
            std::vector<Line> slope (count);
            for (size_t b = 0; b < s.bands.size(); ++b)
                for (int k = 0; k < 3; ++k)
                {
                    if (isCut (s.bands[b].shape) && k == 1) continue;
                    constexpr double step[] { 0.004, 0.02, 0.01 };
                    const auto moved = level (nudged (s.bands[b], k, step[k]), goal.hz, goal.rate);
                    auto& column = slope[b * 3 + (size_t) k];
                    column.resize (points);
                    for (size_t i = 0; i < points; ++i) column[i] = std::abs (r[i]) == 0 && goal.db[i] <= goal.floor ? 0 : goal.weight[i] * (moved[i] - s.parts[b][i]) / step[k];
                }
            std::vector<Line> normal (count, Line (count + 1));
            for (size_t a = 0; a < count; ++a)
            {
                if (slope[a].empty()) { normal[a][a] = 1; continue; }
                for (size_t b = a; b < count; ++b)
                    if (! slope[b].empty())
                    {
                        double sum = 0;
                        for (size_t i = 0; i < points; ++i) sum += slope[a][i] * slope[b][i];
                        normal[a][b] = normal[b][a] = sum;
                    }
                for (size_t i = 0; i < points; ++i) normal[a][count] += slope[a][i] * goal.weight[i] * r[i];
            }
            bool better = false;
            const double before = s.cost;
            for (int attempt = 0; attempt < 6 && ! better; ++attempt)
            {
                auto m = normal;
                for (size_t a = 0; a < count; ++a) m[a][a] += damping * (m[a][a] + 1e-3);
                const auto by = solve (m);
                Set next = s;
                for (size_t b = 0; b < s.bands.size(); ++b)
                {
                    auto& x = next.bands[b];
                    for (int k = 0; k < 3; ++k) x = nudged (x, k, std::clamp (by[b * 3 + (size_t) k], k == 1 ? -6.0 : -0.5, k == 1 ? 6.0 : 0.5));
                    x = held (x);
                    next.parts[b] = level (x, goal.hz, goal.rate);
                }
                next.cost = cost (next.parts);
                better = next.cost < s.cost;
                damping = better ? std::max (1e-6, damping / 4) : damping * 6;
                if (better) s = std::move (next);
            }
            if (! better || before - s.cost < before * 1e-4) return;
        }
    }

private:
    double cost (const std::vector<Line>& parts) const
    {
        double sum = 0;
        for (size_t i = 0; i < goal.hz.size(); ++i)
        {
            double at = 0;
            for (const auto& p : parts) at += p[i];
            const double e = goal.weight[i] * (std::max (at, goal.floor) - std::max (goal.db[i], goal.floor));
            sum += e * e;
        }
        return sum / total;
    }

    static Band nudged (Band b, int which, double by)
    {
        if (which == 0) b.frequency *= std::exp (by);
        else if (which == 1) b.gain += by;
        else b.q *= std::exp (by);
        return b;
    }

    Band held (Band b) const
    {
        const bool bell = b.shape == Shape::bell;
        b.frequency = std::clamp (b.frequency, std::max (10.0, goal.hz.front()), std::min (30000.0, goal.hz.back()));
        b.gain = isCut (b.shape) ? 0 : std::clamp (b.gain, -goal.tallest, goal.tallest);
        b.q = std::clamp (b.q, bell ? 0.18 : 0.5, bell ? 12.0 : isCut (b.shape) ? 1.0 : 0.9);
        b.on = true;
        return b;
    }

    static Line solve (std::vector<Line>& m)
    {
        const size_t n = m.size();
        for (size_t c = 0; c < n; ++c)
        {
            size_t best = c;
            for (size_t r = c + 1; r < n; ++r)
                if (std::abs (m[r][c]) > std::abs (m[best][c])) best = r;
            std::swap (m[c], m[best]);
            if (std::abs (m[c][c]) < 1e-12) continue;
            for (size_t r = 0; r < n; ++r)
            {
                if (r == c) continue;
                const double f = m[r][c] / m[c][c];
                for (size_t k = c; k <= n; ++k) m[r][k] -= f * m[c][k];
            }
        }
        Line x (n);
        for (size_t i = 0; i < n; ++i) x[i] = std::abs (m[i][i]) < 1e-12 ? 0 : m[i][n] / m[i][i];
        return x;
    }

    const Goal& goal;
    double total = 1;
};

// First guesses

std::vector<Band> guesses (const Goal& g, const Line& rest)
{
    std::vector<Band> out;
    const auto n = rest.size();
    Line r (n);
    for (size_t i = 0; i < n; ++i)
    {
        double sum = 0, weight = 0;
        for (size_t k = i >= 2 ? i - 2 : 0; k <= std::min (n - 1, i + 2); ++k) { sum += rest[k]; weight += 1; }
        r[i] = sum / weight * std::min (1.0, g.weight[i]);
    }
    std::vector<size_t> tops;
    for (size_t i = 0; i < n; ++i)
        if ((i == 0 || std::abs (r[i]) >= std::abs (r[i - 1])) && (i == n - 1 || std::abs (r[i]) > std::abs (r[i + 1]))) tops.push_back (i);
    std::sort (tops.begin(), tops.end(), [&] (size_t a, size_t b) { return std::abs (r[a]) > std::abs (r[b]); });
    for (size_t t = 0; t < std::min<size_t> (3, tops.size()); ++t)
    {
        const size_t at = tops[t];
        size_t a = at, b = at;
        while (a > 0 && r[a] * r[at] > r[at] * r[at] / 2) --a;
        while (b < n - 1 && r[b] * r[at] > r[at] * r[at] / 2) ++b;
        const double octaves = std::max (0.12, std::log2 (g.hz[b] / g.hz[a]));
        Band one;
        one.frequency = g.hz[at];
        one.gain = r[at];
        one.q = 1 / (2 * std::sinh (std::numbers::ln2 / 2 * octaves)) * std::numbers::sqrt2 / 2;
        out.push_back (one);
    }
    for (bool low : { true, false })
    {
        const auto from = [&] (size_t i) { return low ? i : n - 1 - i; };
        const size_t span = std::max<size_t> (2, n / 16);
        double edge = 0;
        for (size_t i = 0; i < span; ++i) edge += r[from (i)] / (double) span;
        if (std::abs (edge) < 0.3) continue;
        size_t i = 0;
        while (i < n - 1 && r[from (i)] * edge > edge * edge / 2) ++i;
        for (size_t shift : { size_t (0), n / 10 })
        {
            Band shelf;
            shelf.shape = low ? Shape::lowShelf : Shape::highShelf;
            shelf.frequency = g.hz[from (std::min (n - 1, i + shift))];
            shelf.gain = edge;
            out.push_back (shelf);
        }
        if (! g.cuts || r[from (0)] > -7) continue;
        size_t k = 0;
        while (k < n - 1 && r[from (k)] < -3) ++k;
        for (double order : { 1.0, 2.0, 4.0, 8.0 })
        {
            Band cut;
            cut.shape = low ? Shape::lowCut : Shape::highCut;
            cut.order = order;
            cut.frequency = g.hz[from (k)];
            out.push_back (cut);
        }
    }
    return out;
}
}

std::vector<double> levels (const std::vector<Band>& bands, const std::vector<double>& hz, double rate)
{
    Line sum (hz.size());
    for (const auto& b : bands)
    {
        const auto one = level (b, hz, rate);
        for (size_t i = 0; i < sum.size(); ++i) sum[i] += one[i];
    }
    return sum;
}

std::vector<Band> fit (const Goal& g)
{
    if (g.hz.size() < 8 || g.db.size() != g.hz.size() || g.weight.size() != g.hz.size()) return {};
    const Fitter fitter (g);
    auto best = fitter.start();
    const double aim = g.close * g.close;
    const auto near = [&] (const Set& s)
    {
        const auto r = fitter.left (s);
        double most = 0;
        for (size_t i = 0; i < r.size(); ++i)
            if (g.weight[i] >= 1) most = std::max (most, std::abs (r[i]));
        return s.cost <= aim && most < 3 * g.close;
    };
    std::vector<Set> paths { best };
    int idle = 0;
    while ((int) paths[0].bands.size() < g.most && ! near (best) && idle < 2)
    {
        std::vector<Set> next;
        for (const auto& p : paths)
            for (const auto& b : guesses (g, fitter.left (p)))
            {
                next.push_back (fitter.with (p, b));
                fitter.refine (next.back(), 10);
            }
        if (next.empty()) break;
        const auto lower = [] (const Set& a, const Set& b) { return a.score() < b.score(); };
        std::sort (next.begin(), next.end(), lower);
        paths.clear();
        for (auto& s : next)
        {
            if (paths.size() == 3) break;
            if (std::any_of (paths.begin(), paths.end(), [&] (const Set& p) { return std::abs (p.cost - s.cost) < 0.01 * p.cost; })) continue;
            fitter.refine (s, 30);
            paths.push_back (std::move (s));
        }
        std::sort (paths.begin(), paths.end(), lower);
        const Set* chosen = nullptr;
        for (const auto& p : paths)
            if (near (p)) { chosen = &p; break; }
        if (chosen == nullptr) chosen = &paths[0];
        idle = chosen->cost > best.cost * 0.95 ? idle + 1 : 0;
        if (chosen->cost < best.cost) best = *chosen;
    }
    while (best.bands.size() > 1)
    {
        Set least;
        for (size_t i = 0; i < best.bands.size(); ++i)
        {
            auto s = fitter.without (best, i);
            fitter.refine (s, 20);
            if (least.bands.empty() || s.score() < least.score()) least = std::move (s);
        }
        if (! near (least) && least.cost > best.cost * 1.04) break;
        best = std::move (least);
    }
    std::sort (best.bands.begin(), best.bands.end(), [] (const Band& a, const Band& b) { return a.frequency < b.frequency; });
    return best.bands;
}
}
