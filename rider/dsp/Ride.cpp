#include "Ride.h"

namespace openwork::rider
{
namespace
{
double lufs (double power) { return power > 1e-10 ? -0.691 + 10 * std::log10 (power) : Loudness::silent; }

double decibels (double x) { return x > 1e-5 ? 20 * std::log10 (x) : Loudness::silent; }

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

struct Shape { std::vector<float> curve, quick; std::vector<Peak> peaks; };
}

double at (const std::vector<float>& c, double step)
{
    if (c.empty()) return 0;
    if (! (step > 0)) return c.front();
    if (step >= (double) c.size() - 1) return c.back();
    const auto i = (size_t) step;
    return c[i] + (step - (double) i) * (c[i + 1] - c[i]);
}

double dip (const std::vector<float>& q, double slot)
{
    slot -= 0.5;
    if (q.empty() || ! (slot > -1) || slot >= (double) q.size()) return 0;
    const auto i = (long long) std::floor (slot);
    const auto value = [&] (long long k) { return k < 0 || k >= (long long) q.size() ? 0.0 : (double) q[(size_t) k]; };
    const double a = value (i), b = value (i + 1);
    return a == b ? a : a + (b - a) * (0.5 - 0.5 * std::cos (std::numbers::pi * (slot - (double) i)));
}

Record ridden (const Record& r, const std::vector<float>& curve, const std::vector<float>& quick)
{
    Record turned = r;
    for (int i = 0; i < r.size(); ++i)
    {
        const auto k = (size_t) i;
        const double a = at (curve, (double) i / stride), b = at (curve, (double) (i + 1) / stride), middle = std::pow (10, (a + b) / 40);
        if (r.power[k] > 0) turned.power[k] = (float) (r.power[k] * middle * middle);
        turned.peak[k] = (float) (r.peak[k] * std::pow (10, std::max (a, b) / 20));
        if (quick.empty() || (quick[k] <= 0 && dip (quick, i) <= 0 && dip (quick, i + 1) <= 0)) continue;
        double sum = 0;
        for (double part : { 0.125, 0.375, 0.625, 0.875 }) sum += std::pow (10, -dip (quick, i + part) / 10) / 4;
        if (r.power[k] > 0) turned.power[k] *= (float) sum;
        turned.peak[k] *= (float) std::pow (10, -std::min ({ (double) quick[k], dip (quick, i), dip (quick, i + 1) }) / 20);
    }
    return turned;
}

Reading measure (const Record& r, const std::vector<float>& curve, const std::vector<float>& quick) { return measure (ridden (r, curve, quick)); }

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
    for (size_t k = g.size() - 1; k-- > 0;)
    {
        const int i = (int) k;
        const bool softer = e.mean (i, i + 30) < e.mean (i - 30, i);
        g[k] = std::min (g[k], g[k + 1] + (softer ? 1 : whileBuilding) * s.fall * each);
    }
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

// A stray peak gets a quick dip. One that lasts for tenths of a second is turned down before it comes, and back slowly,
// never while it dies away. What stays loud for seconds is no single peak and is left to the ride

static std::vector<double> single (const std::vector<double>& over)
{
    std::vector<double> dense (over.size());
    for (size_t i = 0; i < over.size(); ++i) dense[i] = -std::clamp (over[i] / 0.5, 0.0, 1.0);
    dense = lowest (dense, 50, 50);
    std::vector<double> sum (dense.size() + 1, 0.0);
    for (size_t i = 0; i < dense.size(); ++i) sum[i + 1] = sum[i] - dense[i];
    const int n = (int) dense.size();
    for (int i = 0; i < n; ++i) dense[(size_t) i] = std::clamp (5 - (sum[(size_t) std::min (n, i + 250)] - sum[(size_t) std::max (0, i - 250)]) / Recorder::each, 0.0, 1.0);
    return lowest (dense, 250, 250);
}

static std::vector<double> lasting (const std::vector<double>& over)
{
    std::vector<double> sum (over.size() + 1, 0.0), y (over.size());
    for (size_t i = 0; i < over.size(); ++i) sum[i + 1] = sum[i] + std::clamp (over[i] / 0.5, 0.0, 1.0);
    const int n = (int) over.size();
    for (int i = 0; i < n; ++i) y[(size_t) i] = -std::clamp ((sum[(size_t) std::min (n, i + 25)] - sum[(size_t) std::max (0, i - 25)]) / 15 - 1, 0.0, 1.0);
    y = lowest (y, 25, 25);
    for (auto& v : y) v = -v;
    return y;
}

static Shape dipped (const Record& r, const Steps& e, const std::vector<float>& curve, double ceiling, const Ride& s)
{
    Shape out { curve, {}, over (r, curve, ceiling) };
    if (out.peaks.empty()) return out;
    std::vector<double> above ((size_t) r.size(), 0.0), need (curve.size(), 0.0), d (curve.size(), 0.0);
    for (const auto& p : out.peaks)
        for (int i = p.from - r.first; i <= p.to - r.first; ++i) above[(size_t) i] = std::max (0.0, decibels (r.peak[(size_t) i]) + std::max (at (curve, (double) i / stride), at (curve, (double) (i + 1) / stride)) - ceiling);
    const auto share = single (above), slow = lasting (above);
    const auto spared = [&] (const Peak& p) { return s.peak <= 0 || std::any_of (s.spared.begin(), s.spared.end(), [&] (int slot) { return std::abs (slot - p.slot) <= spareReach * Recorder::each; }); };
    for (auto& p : out.peaks)
    {
        p.share = share[(size_t) (p.slot - r.first)];
        if (spared (p)) continue;
        for (int i = p.from - r.first; i <= p.to - r.first; ++i)
        {
            const double most = share[(size_t) i] * slow[(size_t) i] * std::min (above[(size_t) i], s.peak);
            for (const int k : { i / stride, i / stride + 1 }) if (k < (int) need.size()) need[(size_t) k] = std::max (need[(size_t) k], most);
        }
    }
    const int n = (int) d.size();
    double left = 0;
    for (int k = 0; k < n; ++k)
    {
        if (k > 0 && ! e.falls (k - 1, 4) && ! e.falls (k - 1, 30)) left = std::max (0.0, left - 0.05);
        for (int j = 0; j <= 10 && k + j < n; ++j) d[(size_t) k] = std::max (d[(size_t) k], need[(size_t) (k + j)] * (0.5 + 0.5 * std::cos (std::numbers::pi * j / 10)));
        left = std::max (left, need[(size_t) k]);
        d[(size_t) k] = std::max (d[(size_t) k], left);
    }
    for (size_t k = 0; k < d.size(); ++k) out.curve[k] -= (float) d[k];

    std::vector<double> rest ((size_t) r.size(), 0.0);
    for (auto& p : out.peaks)
    {
        if (spared (p)) continue;
        for (int i = p.from - r.first; i <= p.to - r.first; ++i)
        {
            const double began = std::max (at (curve, (double) i / stride), at (curve, (double) (i + 1) / stride)), now = std::max (at (out.curve, (double) i / stride), at (out.curve, (double) (i + 1) / stride)), taken = began - now;
            const double most = share[(size_t) i] * std::min (std::max (0.0, above[(size_t) i] - taken), std::max (0.0, s.peak - taken));
            rest[(size_t) i] = -most;
            if (above[(size_t) i] > 0) p.done = std::max (p.done, std::min (above[(size_t) i], taken + most));
        }
    }
    if (std::none_of (rest.begin(), rest.end(), [] (double v) { return v < 0; })) return out;
    rest = lowest (rest, 1, 1);
    for (double v : rest) out.quick.push_back ((float) -v);
    return out;
}

// Where it still goes down while the music builds up. Only shown

static void judge (Fit& f, const Steps& e, const std::vector<float>& c)
{
    f.against.assign (c.size(), false);
    double all = 0, some = 0;
    for (size_t k = 1; k < c.size(); ++k)
    {
        const double down = std::max (0.0f, c[k - 1] - c[k]);
        all += down;
        const int i = (int) k;
        if (down < 0.001 || lufs (e.mean (i, i + 30)) < lufs (e.mean (i - 30, i)) + 1) continue;
        some += down;
        f.against[k] = true;
    }
    f.building = all > 0.05 ? some / all : 0;
}

Fit ride (const Record& r, Aim aim, double target, double ceiling, const Ride& s)
{
    Fit f;
    f.before = f.after = measure (r);
    f.rangeBefore = f.rangeAfter = range (r);
    if (f.before[(size_t) aim] <= -70 || f.before[truePeak] <= -99) return f;
    f.any = true;
    const Steps e (r);
    const auto plain = path (r, s);
    const auto moved = [&] (double by) { auto c = plain; for (auto& v : c) v += (float) by; return c; };
    double shift = 0, low = -120, high = 120, next = 0, nearest = 1e9;
    Shape best;
    for (int k = 0; k < 24 && nearest > 0.005 && std::abs (next) <= 60; ++k)
    {
        auto made = dipped (r, e, moved (next), ceiling, s);
        const auto now = measure (r, made.curve, made.quick);
        const double off = target - now[(size_t) aim];
        (off > 0 ? low : high) = next;
        if (std::abs (off) < nearest)
        {
            nearest = std::abs (off);
            shift = next;
            f.after = now;
            best = std::move (made);
        }
        next += off;
        if (k > 5 || next <= low || next >= high) next = low > -120 && high < 120 ? (low + high) / 2 : next;
        if (high - low < 1e-4) break;
    }
    f.wish = f.gain = shift;
    f.room = ceiling - f.before[truePeak];
    f.rangeAfter = range (ridden (r, best.curve, best.quick));
    f.curve = std::move (best.curve);
    f.quick = std::move (best.quick);
    f.above = std::move (best.peaks);
    judge (f, e, plain);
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
    f.rangeBefore = f.rangeAfter = range (r);
    if (f.before[integrated] <= -70) return f;
    f.any = true;
    const Steps e (r);
    Leveller level;
    level.reset();
    f.curve.push_back (0);
    for (int k = 0; k < e.n; ++k) f.curve.push_back ((float) level.step (e.mean (k, k + 1), p));
    f.after = measure (r, f.curve);
    f.rangeAfter = range (ridden (r, f.curve));
    f.wish = f.gain = p.target - f.before[integrated];
    return f;
}
}
