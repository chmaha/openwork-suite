#include "Decay.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace openwork::reverb
{
namespace
{
constexpr double pi = std::numbers::pi, nepers = 8.685889638065037, deepest = 50;

double tight (const Narrow& n) { return 1 / n.q; }
double heed (double hz) { return hz < 25 || hz > 19000 ? 0.15 : 1; }

bool solve (double* m, double* r, int n)
{
    const auto at = [m, n] (int a, int b) -> double& { return m[a * n + b]; };
    for (int a = 0; a < n; ++a)
    {
        for (int b = 0; b <= a; ++b)
        {
            double s = at (a, b);
            for (int c = 0; c < b; ++c) s -= at (a, c) * at (b, c);
            if (a != b) at (a, b) = s / at (b, b);
            else if (s <= 0) return false;
            else at (a, a) = std::sqrt (s);
        }
        double s = r[a];
        for (int c = 0; c < a; ++c) s -= at (a, c) * r[c];
        r[a] = s / at (a, a);
    }
    for (int a = n; --a >= 0;)
    {
        double s = r[a];
        for (int c = a + 1; c < n; ++c) s -= at (c, a) * r[c];
        r[a] = s / at (a, a);
    }
    return true;
}
}

// Poles: a fixed row, and up to three that sit on narrow points

void Decay::section (Row& row, int column, double angle, double gi, double ki) const
{
    const std::complex<double> s (0, angle);
    const auto d = s * s + ki * gi * s + gi * gi, band = gi * s / d, low = gi * gi / d;
    const auto c = (size_t) (2 * column + 1);
    row[c] = band.real();
    row[c + 1] = low.real();
    row[width + c] = band.imag();
    row[width + c + 1] = low.imag();
}

void Decay::reach (Row& row, double hz) const
{
    const double angle = std::tan (pi * std::min (hz / rate, 0.4999));
    for (int i = 0; i < extra; ++i) section (row, broad + i, angle, ownG[(size_t) i], ownK[(size_t) i]);
}

void Decay::prepare (double r, int most)
{
    rate = r;
    longest = most;
    high = std::min (0.495 * rate, 24000.0);
    const double top = std::min (20000.0, 0.42 * rate), step = std::pow (top / 25, 1.0 / (broad - 1));
    g.fill (0.1f);
    k.fill (1);
    for (int i = 0; i < broad; ++i)
    {
        g[(size_t) i] = (float) std::tan (pi * 25 * std::pow (step, i) / rate);
        k[(size_t) i] = (float) (3 * (std::sqrt (step) - 1 / std::sqrt (step)));
    }
    const auto fill = [this] (Row& row, double hz)
    {
        row.fill (0);
        row[0] = 1;
        for (int i = 0; i < broad; ++i) section (row, i, std::tan (pi * std::min (hz / rate, 0.4999)), g[(size_t) i], k[(size_t) i]);
    };
    for (int i = 0; i < points; ++i)
    {
        base[(size_t) i] = 12 * std::pow (high / 12, i / (points - 1.0));
        fill (baseRows[(size_t) i], base[(size_t) i]);
    }
    for (int i = 0; i < guards; ++i)
    {
        beyond[(size_t) i] = i < guards / 2 ? i : high + (0.5 * rate - high) * (i - guards / 2 + 1) / (guards / 2);
        fill (outside[(size_t) i], beyond[(size_t) i]);
    }
    for (int j = 0; j < nodes; ++j) length[(size_t) j] = longest * std::pow (j / (nodes - 1.0), 1.5);
    for (auto& w : ready) { w.fill (0); w[weights - 1] = 1; }
    extra = bank = 0;
    stage = -1;
}

void Decay::lay (const Narrow* narrow, int amount)
{
    extra = std::min (amount, sharpest);
    count = 2 * (broad + extra) + 1;
    if (extra > 0) bank = 1 - bank;
    size = points;
    grid = {};
    std::copy (base.begin(), base.end(), grid.begin());
    std::array<int, most> from;
    std::array<double, most> hz;
    for (int i = 0; i < points; ++i) hz[(size_t) i] = base[(size_t) i];
    for (int e = 0; e < extra; ++e)
    {
        const auto& n = narrow[e];
        ownG[(size_t) e] = std::tan (pi * std::min (n.hertz / rate, 0.46));
        ownK[(size_t) e] = tight (n);
        const auto slot = (size_t) (broad + bank * sharpest + e);
        g[slot] = (float) ownG[(size_t) e];
        k[slot] = (float) ownK[(size_t) e];
        for (int j = 0; j < near; ++j)
        {
            const double x = (j - near / 2) / (near / 2.0), half = 1.3 * x * std::abs (x) / n.q;
            hz[(size_t) size++] = std::clamp (n.hertz * (half + std::sqrt (1 + half * half)), 12.0, high);
        }
    }
    std::array<int, most> order;
    for (int i = 0; i < size; ++i) order[(size_t) i] = i;
    std::sort (order.begin(), order.begin() + size, [&hz] (int a, int b) { return hz[(size_t) a] < hz[(size_t) b]; });
    int kept = 0;
    for (int i = 0; i < size; ++i)
    {
        const int o = order[(size_t) i];
        const double f = hz[(size_t) o];
        if (kept > 0 && f < grid[(size_t) kept - 1] * 1.0005) continue;
        grid[(size_t) kept] = f;
        from[(size_t) kept++] = o;
    }
    size = kept;
    for (int i = 0; i < size; ++i)
    {
        auto& row = rows[(size_t) i];
        const double angle = std::tan (pi * std::min (grid[(size_t) i] / rate, 0.4999));
        if (from[(size_t) i] < points) row = baseRows[(size_t) from[(size_t) i]];
        else
        {
            row[0] = 1;
            row[width] = 0;
            for (int s = 0; s < broad; ++s) section (row, s, angle, g[(size_t) s], k[(size_t) s]);
        }
        reach (row, grid[(size_t) i]);
    }
    for (int i = 0; i < guards; ++i) reach (outside[(size_t) i], beyond[(size_t) i]);
}

// Fitting

void Decay::turn (int from, int to)
{
    const auto angle = [this] (int i) { return 2 * pi * grid[(size_t) i] / rate; };
    for (int i = from; i < std::min (to, size); ++i)
    {
        const double w = angle (i);
        double sum = 0;
        for (int j = 0; j + 1 < size; ++j)
        {
            const double a = angle (j), b = angle (j + 1), v = std::sqrt (a * b), apart = j == i || j + 1 == i ? (b - a) / (2 * std::numbers::e) : std::abs (std::sin ((v - w) / 2));
            sum -= std::log (std::sin ((v + w) / 2) / apart) / pi * (loss[(size_t) j + 1] - loss[(size_t) j]);
        }
        phase[(size_t) i] = sum;
    }
}

bool Decay::work()
{
    if (stage < 0) return false;
    const int turns = (size + share - 1) / share;
    if (stage == 0)
        for (int i = 0; i < size; ++i) loss[(size_t) i] = std::log (1000.0) / (rate * wanted[(size_t) i]);
    if (stage < turns)
    {
        turn (stage * share, (stage + 1) * share);
        ++stage;
        return true;
    }
    const int job = stage - turns;
    fit (1 + job / passes, job % passes);
    ++stage;
    if (job + 1 < (nodes - 1) * passes) return true;
    made[0].fill (0);
    made[0][0] = 1;
    for (int n = 0; n < nodes; ++n) ready[(size_t) n] = spread (made[(size_t) n]);
    stage = -1;
    return false;
}

Weights Decay::spread (const Fit& x) const
{
    Weights w {};
    w[weights - 1] = x[0];
    for (int i = 0; i < broad + extra; ++i)
    {
        const auto slot = (size_t) (i < broad ? i : i + bank * sharpest);
        w[slot] = x[(size_t) (2 * i + 1)];
        w[sections + slot] = x[(size_t) (2 * i + 2)];
    }
    return w;
}

double Decay::miss (const Fit& x, double d, double most) const
{
    double sum = 0;
    for (int i = 0; i < size; ++i)
    {
        const auto& row = rows[(size_t) i];
        const double fall = std::min (loss[(size_t) i] * d, most);
        double re = 0, im = 0;
        for (int a = 0; a < count; ++a) { re += row[(size_t) a] * x[(size_t) a]; im += row[(size_t) (width + a)] * x[(size_t) a]; }
        const double e = heed (grid[(size_t) i]) * (-fall - 0.5 * std::log (re * re + im * im + 1e-30)) / std::max (fall, 0.0025);
        sum += e * e;
    }
    return sum;
}

void Decay::fit (int node, int pass)
{
    const double d = length[(size_t) node];
    auto& x = made[(size_t) node];
    const double least = *std::min_element (loss.begin(), loss.begin() + size) * d, most = least + deepest / nepers;
    std::array<double, width * width> m {};
    Fit r {};
    const auto add = [&] (const double* j, double e)
    {
        for (int a = 0; a < count; ++a)
        {
            r[(size_t) a] += j[a] * e;
            for (int b = 0; b <= a; ++b) m[(size_t) (a * width + b)] += j[a] * j[b];
        }
    };
    Fit one, two;
    for (int i = 0; i < size; ++i)
    {
        const auto& row = rows[(size_t) i];
        const double fall = std::min (loss[(size_t) i] * d, most), care = heed (grid[(size_t) i]);
        if (pass == 0)
        {
            const double loud = std::exp (-fall), w = care / loud / std::max (fall, 0.006), angle = phase[(size_t) i] * d;
            for (int a = 0; a < count; ++a) { one[(size_t) a] = w * row[(size_t) a]; two[(size_t) a] = w * row[(size_t) (width + a)]; }
            add (one.data(), w * loud * std::cos (angle));
            add (two.data(), w * loud * std::sin (angle));
            continue;
        }
        double re = 0, im = 0;
        for (int a = 0; a < count; ++a) { re += row[(size_t) a] * x[(size_t) a]; im += row[(size_t) (width + a)] * x[(size_t) a]; }
        const double p = re * re + im * im + 1e-30, w = care / std::max (fall, 0.0025);
        for (int a = 0; a < count; ++a) one[(size_t) a] = w * (re * row[(size_t) a] + im * row[(size_t) (width + a)]) / p;
        add (one.data(), w * (-fall - 0.5 * std::log (p)));
    }
    Fit scale;
    for (int a = 0; a < count; ++a) scale[(size_t) a] = 1 / std::sqrt (m[(size_t) (a * width + a)] + 1e-30);
    for (int a = 0; a < count; ++a)
    {
        r[(size_t) a] *= scale[(size_t) a];
        for (int b = 0; b <= a; ++b) m[(size_t) (a * width + b)] *= scale[(size_t) a] * scale[(size_t) b];
        m[(size_t) (a * width + a)] += pass == 0 ? 1e-11 : 1e-8;
    }
    if (count < width)
        for (int a = 0; a < count; ++a)
            for (int b = 0; b < count; ++b) m[(size_t) (a * count + b)] = m[(size_t) (a * width + b)];
    if (! solve (m.data(), r.data(), count)) return;
    for (int a = 0; a < count; ++a) r[(size_t) a] *= scale[(size_t) a];
    if (pass == 0) { x = r; error = miss (x, d, most); }
    else
        for (double step : { 1.0, 0.4, 0.12 })
        {
            auto next = x;
            for (int a = 0; a < count; ++a) next[(size_t) a] += step * r[(size_t) a];
            const double now = miss (next, d, most);
            if (now >= error) continue;
            x = next;
            error = now;
            break;
        }
    if (pass + 1 < passes) return;
    double top = 0;
    const auto check = [&] (const Row& row)
    {
        double re = 0, im = 0;
        for (int a = 0; a < count; ++a) { re += row[(size_t) a] * x[(size_t) a]; im += row[(size_t) (width + a)] * x[(size_t) a]; }
        top = std::max (top, re * re + im * im);
    };
    for (int i = 0; i < size; ++i) check (rows[(size_t) i]);
    for (const auto& row : outside) check (row);
    const double limit = std::exp (-0.5 * least);
    if (top > limit * limit)
        for (auto& v : x) v *= limit / std::sqrt (top);
}

// Reading

Weights Decay::at (double samples) const
{
    const double place = std::pow (std::clamp (samples / longest, 0.0, 1.0), 1 / 1.5) * (nodes - 1);
    const auto i = (size_t) std::min ((int) place, nodes - 2);
    const double f = (samples - length[i]) / (length[i + 1] - length[i]);
    Weights w;
    for (size_t a = 0; a < (size_t) weights; ++a) w[a] = ready[i][a] + f * (ready[i + 1][a] - ready[i][a]);
    return w;
}

double Decay::level (const Weights& w, double hz) const
{
    const std::complex<double> s (0, std::tan (pi * std::min (hz / rate, 0.4999)));
    std::complex<double> sum = w[weights - 1];
    for (size_t i = 0; i < sections; ++i)
    {
        const double gi = g[i], ki = k[i];
        sum += (w[i] * gi * s + w[sections + i] * gi * gi) / (s * s + ki * gi * s + gi * gi);
    }
    return 20 * std::log10 (std::abs (sum) + 1e-15);
}
}
