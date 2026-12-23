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

double heed (double hz) { return hz < 25 || hz > 19000 ? 0.15 : 1; }

bool solve (std::array<double, weights * weights>& m, Weights& r)
{
    constexpr int n = weights;
    const auto at = [&m] (int a, int b) -> double& { return m[(size_t) (a * n + b)]; };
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
        double s = r[(size_t) a];
        for (int c = 0; c < a; ++c) s -= at (a, c) * r[(size_t) c];
        r[(size_t) a] = s / at (a, a);
    }
    for (int a = n; --a >= 0;)
    {
        double s = r[(size_t) a];
        for (int c = a + 1; c < n; ++c) s -= at (c, a) * r[(size_t) c];
        r[(size_t) a] = s / at (a, a);
    }
    return true;
}
}

// Fixed poles

Decay::Row Decay::basis (double hz) const
{
    Row row {};
    const std::complex<double> s (0, std::tan (pi * std::min (hz / rate, 0.4999)));
    for (int i = 0; i < sections; ++i)
    {
        const double gi = g[(size_t) i], ki = k[(size_t) i];
        const auto d = s * s + ki * gi * s + gi * gi, band = gi * s / d, low = gi * gi / d;
        const auto c = (size_t) i;
        row[c] = band.real();
        row[weights + c] = band.imag();
        row[sections + c] = low.real();
        row[weights + sections + c] = low.imag();
    }
    row[weights - 1] = 1;
    return row;
}

void Decay::prepare (double r, int most)
{
    rate = r;
    longest = most;
    const double top = std::min (20000.0, 0.42 * rate), step = std::pow (top / 25, 1.0 / (sections - 1));
    for (int i = 0; i < sections; ++i)
    {
        g[(size_t) i] = (float) std::tan (pi * 25 * std::pow (step, i) / rate);
        k[(size_t) i] = (float) (3 * (std::sqrt (step) - 1 / std::sqrt (step)));
    }
    const double high = std::min (0.495 * rate, 24000.0);
    for (int i = 0; i < points; ++i)
    {
        grid[(size_t) i] = 12 * std::pow (high / 12, i / (points - 1.0));
        rows[(size_t) i] = basis (grid[(size_t) i]);
    }
    for (int i = 0; i < guards; ++i) outside[(size_t) i] = basis (i < guards / 2 ? i : high + (0.5 * rate - high) * (i - guards / 2 + 1) / (guards / 2));
    turn.assign ((size_t) (points * points), 0);
    constexpr int fine = 24;
    for (int i = 0; i < points; ++i)
        for (int j = 0; j + 1 < points; ++j)
        {
            const double w = 2 * pi * grid[(size_t) i] / rate, a = grid[(size_t) j], b = grid[(size_t) j + 1];
            double sum = 0;
            for (int q = 0; q < fine; ++q)
            {
                const double v = 2 * pi * a * std::pow (b / a, (q + 0.5) / fine) / rate;
                sum += std::log (std::abs (std::sin ((v + w) / 2) / std::sin ((v - w) / 2) ) + 1e-12) / fine;
            }
            turn[(size_t) (i * points + j)] = sum / pi;
        }
    for (int j = 0; j < nodes; ++j) length[(size_t) j] = longest * std::pow (j / (nodes - 1.0), 1.5);
    for (auto& w : ready) { w.fill (0); w[weights - 1] = 1; }
    stage = -1;
}

// Fitting

void Decay::aim (const Curve& seconds)
{
    wanted = seconds;
    stage = 0;
}

bool Decay::work()
{
    if (stage < 0) return false;
    if (stage == 0)
    {
        for (int i = 0; i < points; ++i) loss[(size_t) i] = std::log (1000.0) / (rate * wanted[(size_t) i]);
        for (int i = 0; i < points; ++i)
        {
            double sum = 0;
            for (int j = 0; j + 1 < points; ++j) sum -= turn[(size_t) (i * points + j)] * (loss[(size_t) j + 1] - loss[(size_t) j]);
            phase[(size_t) i] = sum;
        }
        made[0].fill (0);
        made[0][weights - 1] = 1;
        ++stage;
        return true;
    }
    fit (1 + (stage - 1) / passes, (stage - 1) % passes);
    if (++stage <= (nodes - 1) * passes) return true;
    ready = made;
    stage = -1;
    return false;
}

double Decay::miss (const Weights& x, double d, double most) const
{
    double sum = 0;
    for (int i = 0; i < points; ++i)
    {
        const auto& row = rows[(size_t) i];
        const double fall = std::min (loss[(size_t) i] * d, most);
        double re = 0, im = 0;
        for (int a = 0; a < weights; ++a) { re += row[(size_t) a] * x[(size_t) a]; im += row[(size_t) (weights + a)] * x[(size_t) a]; }
        const double e = heed (grid[(size_t) i]) * (-fall - 0.5 * std::log (re * re + im * im + 1e-30)) / std::max (fall, 0.0025);
        sum += e * e;
    }
    return sum;
}

void Decay::fit (int node, int pass)
{
    const double d = length[(size_t) node];
    auto& x = made[(size_t) node];
    const double least = *std::min_element (loss.begin(), loss.end()) * d, most = least + deepest / nepers;
    std::array<double, weights * weights> m {};
    Weights r {};
    const auto add = [&] (const double* j, double e)
    {
        for (int a = 0; a < weights; ++a)
        {
            r[(size_t) a] += j[a] * e;
            for (int b = 0; b <= a; ++b) m[(size_t) (a * weights + b)] += j[a] * j[b];
        }
    };
    Weights one, two;
    for (int i = 0; i < points; ++i)
    {
        const auto& row = rows[(size_t) i];
        const double fall = std::min (loss[(size_t) i] * d, most), care = heed (grid[(size_t) i]);
        if (pass == 0)
        {
            const double size = std::exp (-fall), w = care / size / std::max (fall, 0.006), angle = phase[(size_t) i] * d;
            for (int a = 0; a < weights; ++a) { one[(size_t) a] = w * row[(size_t) a]; two[(size_t) a] = w * row[(size_t) (weights + a)]; }
            add (one.data(), w * size * std::cos (angle));
            add (two.data(), w * size * std::sin (angle));
            continue;
        }
        double re = 0, im = 0;
        for (int a = 0; a < weights; ++a) { re += row[(size_t) a] * x[(size_t) a]; im += row[(size_t) (weights + a)] * x[(size_t) a]; }
        const double p = re * re + im * im + 1e-30, w = care / std::max (fall, 0.0025);
        for (int a = 0; a < weights; ++a) one[(size_t) a] = w * (re * row[(size_t) a] + im * row[(size_t) (weights + a)]) / p;
        add (one.data(), w * (-fall - 0.5 * std::log (p)));
    }
    Weights size;
    for (int a = 0; a < weights; ++a) size[(size_t) a] = 1 / std::sqrt (m[(size_t) (a * weights + a)] + 1e-30);
    for (int a = 0; a < weights; ++a)
    {
        r[(size_t) a] *= size[(size_t) a];
        for (int b = 0; b <= a; ++b) m[(size_t) (a * weights + b)] *= size[(size_t) a] * size[(size_t) b];
        m[(size_t) (a * weights + a)] += pass == 0 ? 1e-11 : 1e-8;
    }
    if (! solve (m, r)) return;
    for (int a = 0; a < weights; ++a) r[(size_t) a] *= size[(size_t) a];
    if (pass == 0) { x = r; error = miss (x, d, most); }
    else
        for (double step : { 1.0, 0.4, 0.12 })
        {
            auto next = x;
            for (int a = 0; a < weights; ++a) next[(size_t) a] += step * r[(size_t) a];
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
        for (int a = 0; a < weights; ++a) { re += row[(size_t) a] * x[(size_t) a]; im += row[(size_t) (weights + a)] * x[(size_t) a]; }
        top = std::max (top, re * re + im * im);
    };
    for (const auto& row : rows) check (row);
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
    const auto row = basis (hz);
    double re = 0, im = 0;
    for (int a = 0; a < weights; ++a) { re += row[(size_t) a] * w[(size_t) a]; im += row[(size_t) (weights + a)] * w[(size_t) a]; }
    return 10 * std::log10 (re * re + im * im + 1e-30);
}
}
