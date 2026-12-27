#include "Ride.h"

namespace openwork::rider
{
namespace
{
double lufs (double power) { return power > 1e-10 ? -0.691 + 10 * std::log10 (power) : Loudness::silent; }

struct Steps
{
    explicit Steps (const Record& r) : n ((r.size() + stride - 1) / stride), sums ((size_t) n + 1, 0.0)
    {
        for (int k = 0; k < n; ++k)
        {
            double total = 0;
            for (int i = k * stride; i < std::min (r.size(), (k + 1) * stride); ++i) total += std::max (0.0f, r.power[(size_t) i]);
            sums[(size_t) k + 1] = sums[(size_t) k] + total / stride;
        }
    }
    double mean (int from, int to) const { from = std::max (0, from); to = std::min (n, to); return to > from ? (sums[(size_t) to] - sums[(size_t) from]) / (to - from) : 0; }
    double back (int k, int wide) const { return mean (k + 1 - wide, k + 1); }
    bool falls (int k, int wide) const { return k > 0 && back (k, wide) < back (k - 1, wide); }
    int n;
    std::vector<double> sums;
};

std::vector<double> evened (const std::vector<double>& x, int wide)
{
    const int n = (int) x.size();
    std::vector<double> sum (x.size() + 1, 0.0), y (x.size());
    for (size_t i = 0; i < x.size(); ++i) sum[i + 1] = sum[i] + x[i];
    for (int i = 0; i < n; ++i)
    {
        const int from = std::max (0, i - wide / 2), to = std::min (n, i + wide / 2 + 1);
        y[(size_t) i] = (sum[(size_t) to] - sum[(size_t) from]) / (to - from);
    }
    return y;
}

std::vector<double> lowest (const std::vector<double>& x, int back, int ahead)
{
    std::vector<double> y (x.size());
    std::vector<int> line;
    size_t head = 0;
    const int n = (int) x.size();
    for (int i = 0, next = 0; i < n; ++i)
    {
        for (; next < n && next <= i + ahead; ++next)
        {
            while (line.size() > head && x[(size_t) line.back()] >= x[(size_t) next]) line.pop_back();
            line.push_back (next);
        }
        while (line[head] < i - back) ++head;
        y[(size_t) i] = x[(size_t) line[head]];
    }
    return y;
}

struct Shape { std::vector<float> curve; std::vector<Peak> peaks; };
}

double at (const std::vector<float>& c, double step)
{
    if (c.empty()) return 0;
    if (! (step > 0)) return c.front();
    if (step >= (double) c.size() - 1) return c.back();
    const auto i = (size_t) step;
    return c[i] + (step - (double) i) * (c[i + 1] - c[i]);
}

Reading measure (const Record& r, const std::vector<float>& curve)
{
    Record turned = r;
    for (int i = 0; i < r.size(); ++i)
    {
        const auto k = (size_t) i;
        const double a = at (curve, (double) i / stride), b = at (curve, (double) (i + 1) / stride), middle = std::pow (10, (a + b) / 40);
        if (r.power[k] > 0) turned.power[k] = (float) (r.power[k] * middle * middle);
        turned.peak[k] = (float) (r.peak[k] * std::pow (10, std::max (a, b) / 20));
    }
    return measure (turned);
}

std::vector<float> path (const Record& r, const Ride& s)
{
    const Steps e (r);
    const double each = (double) stride / Recorder::each, usual = measure (r)[integrated];
    std::vector<double> g ((size_t) e.n + 1, 0.0);
    if (e.n < 1 || usual <= -70) return std::vector<float> (g.size(), 0.0f);
    for (int k = 0; k <= e.n; ++k)
    {
        const double near = lufs (e.mean (k - 60, k + 60));
        double v = std::clamp (s.amount * (usual - near), -s.down, s.up);
        if (v > 0) v *= std::clamp ((near - s.floor) / 6 + 1, 0.0, 1.0);
        g[(size_t) k] = v;
    }
    g = lowest (g, 60, 90);
    for (size_t k = g.size() - 1; k-- > 0;) g[k] = std::min (g[k], g[k + 1] + s.fall * each);
    for (size_t k = 1; k < g.size(); ++k) g[k] = std::min (g[k], g[k - 1] + s.rise * each);
    g = evened (evened (g, 30), 30);
    for (size_t k = 1; k < g.size(); ++k) g[k] = std::min (g[k], g[k - 1] + (e.falls ((int) k - 1, 30) ? 0 : s.rise * each));
    for (const auto& edit : s.edits)
        for (size_t k = 0; k < g.size(); ++k)
            if (const double x = std::abs ((double) k * stride - (edit.slot - r.first)) / (editReach * Recorder::each); x < 1) g[k] += edit.by * (0.5 + 0.5 * std::cos (std::numbers::pi * x));
    return { g.begin(), g.end() };
}

static std::vector<Peak> over (const Record& r, const std::vector<float>& curve, double ceiling)
{
    Record turned;
    turned.first = r.first;
    turned.power = r.power;
    turned.peak = r.peak;
    for (int i = 0; i < r.size(); ++i) turned.peak[(size_t) i] = (float) (r.peak[(size_t) i] * std::pow (10, std::max (at (curve, (double) i / stride), at (curve, (double) (i + 1) / stride)) / 20));
    return above (turned, 0, ceiling);
}

// Down before the hit, back slowly and never while it dies away

static Shape dipped (const Record& r, const Steps& e, const std::vector<float>& curve, double ceiling, const Ride& s)
{
    Shape out { curve, over (r, curve, ceiling) };
    std::vector<double> d (curve.size(), 0.0);
    const int last = (int) d.size() - 1;
    for (auto& p : out.peaks)
    {
        const bool spare = std::any_of (s.spared.begin(), s.spared.end(), [&] (int slot) { return std::abs (slot - p.slot) <= spareReach * Recorder::each; });
        if (spare || p.lasting() || s.peak <= 0) continue;
        p.done = std::min (p.over, s.peak);
        const int from = std::clamp ((p.from - r.first) / stride, 0, last), to = std::clamp ((p.to - r.first) / stride + 1, 0, last);
        for (int k = std::max (0, from - 10); k <= to; ++k) d[(size_t) k] = std::max (d[(size_t) k], p.done * (k < from ? 0.5 + 0.5 * std::cos (std::numbers::pi * (from - k) / 10) : 1));
        double left = p.done;
        for (int k = to + 1; k <= last && left > 0; ++k)
        {
            if (! e.falls (k - 1, 4) && ! e.falls (k - 1, 30)) left -= 0.05;
            d[(size_t) k] = std::max (d[(size_t) k], left);
        }
    }
    for (size_t k = 0; k < d.size(); ++k) out.curve[k] -= (float) d[k];
    return out;
}

Fit ride (const Record& r, Aim aim, double target, double ceiling, const Ride& s)
{
    Fit f;
    f.before = f.after = measure (r);
    if (f.before[(size_t) aim] <= -70 || f.before[truePeak] <= -99) return f;
    f.any = true;
    const Steps e (r);
    const auto plain = path (r, s);
    const auto moved = [&] (double by) { auto c = plain; for (auto& v : c) v += (float) by; return c; };
    double shift = 0;
    Shape best;
    for (int k = 0; k < 10; ++k)
    {
        best = dipped (r, e, moved (shift), ceiling, s);
        f.after = measure (r, best.curve);
        const double off = target - f.after[(size_t) aim];
        if (std::abs (off) < 0.005 || std::abs (shift + off) > 60) break;
        shift += off;
    }
    f.wish = f.gain = shift;
    f.room = ceiling - f.before[truePeak];
    f.curve = std::move (best.curve);
    f.above = std::move (best.peaks);
    return f;
}

// Live

void Leveller::reset()
{
    std::fill (kept.begin(), kept.end(), 0);
    lately = {};
    written = seen = wide = 0;
    sum = before = now = 0;
}

double Leveller::step (double power, const Pace& p)
{
    const double each = (double) stride / Recorder::each;
    lately[(size_t) (seen % 30)] = power;
    seen = seen >= 60000 ? seen - 59970 : seen + 1;
    double total = 0;
    for (double v : lately) total += v;
    const double recent = total / std::min (seen, 30);
    const bool falls = recent < before;
    before = recent;
    if (lufs (recent) < p.hold || lufs (power) < p.hold) return now;
    kept[(size_t) written] = power;
    sum += power;
    written = (written + 1) % longest;
    ++wide;
    for (const int most = std::clamp ((int) std::lround (p.time / each), 10, longest - 1); wide > most; --wide) sum -= kept[(size_t) ((written - wide + longest) % longest)];
    if (written == 0)
    {
        sum = 0;
        for (int i = 1; i <= wide; ++i) sum += kept[(size_t) ((written - i + longest) % longest)];
    }
    if (wide < 30) return now;
    const double wanted = std::clamp (p.target - lufs (sum / wide), -p.down, p.up);
    if (wanted < now) now = std::max (wanted, now - p.fall * each);
    else if (! falls) now = std::min (wanted, now + p.rise * each);
    return now;
}

Fit follow (const Record& r, const Pace& p)
{
    Fit f;
    f.before = f.after = measure (r);
    if (f.before[integrated] <= -70) return f;
    f.any = true;
    const Steps e (r);
    Leveller level;
    level.reset();
    f.curve.push_back (0);
    for (int k = 0; k < e.n; ++k) f.curve.push_back ((float) level.step (e.mean (k, k + 1), p));
    f.after = measure (r, f.curve);
    f.wish = f.gain = p.target - f.before[integrated];
    return f;
}
}
