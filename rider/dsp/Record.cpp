#include "Record.h"

namespace openwork::rider
{
namespace
{
double lufs (double power) { return power > 1e-10 ? -0.691 + 10 * std::log10 (power) : Loudness::silent; }
double decibels (double x) { return x > 1e-5 ? 20 * std::log10 (x) : Loudness::silent; }

std::vector<double> sums (const Record& r)
{
    std::vector<double> s ((size_t) r.size() + 1, 0.0);
    for (size_t i = 0; i < r.power.size(); ++i) s[i + 1] = s[i] + std::max (0.0f, r.power[i]);
    return s;
}
}

// While the sound plays

void Recorder::prepare (double hertz, const std::vector<double>& weights)
{
    rate = std::max (1LL, std::llround (hertz));
    const double pi = std::numbers::pi;
    {
        const double k = std::tan (pi * 1681.974450955533 / hertz), q = 0.7071752369554196, vh = std::pow (10, 3.999843853973347 / 20), vb = std::pow (vh, 0.4996667741545416), a = 1 + k / q + k * k;
        shelf = { (vh + vb * k / q + k * k) / a, 2 * (k * k - vh) / a, (vh - vb * k / q + k * k) / a, 2 * (k * k - 1) / a, (1 - k / q + k * k) / a };
    }
    {
        const double k = std::tan (pi * 38.13547087602444 / hertz), q = 0.5003270373238773, a = 1 + k / q + k * k;
        cut = { 1, -2, 1, 2 * (k * k - 1) / a, (1 - k / q + k * k) / a };
    }
    for (size_t c = 0; c < weight.size(); ++c) weight[c] = c < weights.size() ? weights[c] : 1;
    state = {};
    for (auto& p : peaks) p.reset();
    filled = 0;
}

double Recorder::weigh (double x, size_t channel)
{
    const auto step = [] (double v, const Filter& f, double* z)
    {
        const double y = f[0] * v + z[0];
        z[0] = f[1] * v - f[3] * y + z[1];
        z[1] = f[2] * v - f[4] * y;
        return y;
    };
    auto& s = state[channel];
    const double y = step (step (x, shelf, s.data()), cut, s.data() + 2);
    return y * y;
}

void Recorder::begin (long long place)
{
    const auto floor = [] (long long a, long long b) { return a >= 0 ? a / b : -((-a + b - 1) / b); };
    const long long at = floor (place * each, rate);
    const auto edge = [&] (long long s) { return -floor (-s * rate, each); };
    slot = (int) std::clamp (at, -2000000000LL, 2000000000LL);
    start = edge (at);
    end = edge (at + 1);
    filled = 0;
    sum = peak = 0;
}

// What was heard

void Record::add (const Level& l)
{
    if (power.empty()) first = l.slot;
    const long long at = (long long) l.slot - first;
    if (at < 0)
    {
        if (size() - at > longest) return;
        power.insert (power.begin(), (size_t) -at, unknown);
        peak.insert (peak.begin(), (size_t) -at, 0.0f);
        first = l.slot;
    }
    else if (at >= size())
    {
        if (at >= longest) return;
        power.resize ((size_t) at + 1, unknown);
        peak.resize ((size_t) at + 1, 0.0f);
    }
    const auto i = (size_t) (l.slot - first);
    if (power[i] < 0) ++known;
    power[i] = std::max (0.0f, l.power);
    peak[i] = l.peak;
}

void Record::end (int slot)
{
    const auto keep = (size_t) std::clamp ((long long) slot - first, 0LL, (long long) size());
    known -= (int) std::count_if (power.begin() + (std::ptrdiff_t) keep, power.end(), [] (float p) { return p >= 0; });
    power.resize (keep);
    peak.resize (keep);
}

double Record::soundFrom (int slot) const
{
    const auto from = (std::ptrdiff_t) std::clamp ((long long) slot - first, 0LL, (long long) size());
    return (double) std::count_if (power.begin() + from, power.end(), [] (float p) { return lufs (p) > -70; }) / Recorder::each;
}

static constexpr std::int16_t nothing = -32768;

std::vector<std::int16_t> Record::pack() const
{
    const auto small = [] (double db) { return (std::int16_t) std::clamp (std::lround (db * 100), -20000L, 20000L); };
    std::vector<std::int16_t> all;
    all.reserve (power.size() + power.size() / 10 + 1);
    for (float p : power) all.push_back (p < 0 ? nothing : small (10 * std::log10 (p + 1e-20)));
    for (size_t i = 0; i < peak.size(); i += 10) all.push_back (small (20 * std::log10 (*std::max_element (peak.begin() + (std::ptrdiff_t) i, peak.begin() + (std::ptrdiff_t) std::min (peak.size(), i + 10)) + 1e-10)));
    return all;
}

Record Record::unpack (int from, const std::vector<std::int16_t>& all)
{
    Record r;
    const size_t n = all.size() * 10 / 11;
    if (n == 0 || n > (size_t) longest || n + (n + 9) / 10 != all.size()) return r;
    r.first = from;
    r.power.resize (n);
    r.peak.assign (n, 0);
    for (size_t i = 0; i < n; ++i)
    {
        r.power[i] = all[i] == nothing ? unknown : (float) std::pow (10, all[i] / 1000.0);
        r.known += all[i] != nothing;
    }
    for (size_t i = 0; i < n; i += 10) r.peak[i] = (float) std::pow (10, all[n + i / 10] / 2000.0);
    return r;
}

// Loudness after ITU-R BS.1770, highest values in steps of a hundredth of a second

Reading measure (const Record& r, double gain)
{
    Reading out;
    out.fill (Loudness::silent);
    if (r.empty()) return out;
    const double up = std::pow (10, gain / 10);
    const auto s = sums (r);
    const auto n = (size_t) r.size();
    const auto mean = [&] (size_t end, size_t wide) { return up * (s[end] - s[end - wide]) / (double) wide; };
    const auto highest = [&] (size_t wide)
    {
        double most = 0;
        for (size_t i = wide; i <= n; ++i) most = std::max (most, mean (i, wide));
        return lufs (most);
    };
    out[momentary] = highest (40);
    out[shortTerm] = highest (300);
    const auto gated = [&] (double from)
    {
        double total = 0;
        size_t number = 0;
        for (size_t i = 40; i <= n; i += 10)
            if (const double p = mean (i, 40); lufs (p) > from) { total += p; ++number; }
        return number > 0 ? total / (double) number : 0;
    };
    if (const double loose = gated (-70); loose > 0) out[integrated] = lufs (gated (std::max (-70.0, lufs (loose) - 10)));
    out[truePeak] = decibels (*std::max_element (r.peak.begin(), r.peak.end())) + gain;
    return out;
}

// Loudness range after EBU Tech 3342. Only shown, never aimed for

double range (const Record& r)
{
    const auto s = sums (r);
    std::vector<double> all;
    double total = 0;
    for (size_t i = 300; i <= (size_t) r.size(); i += 10)
        if (const double p = (s[i] - s[i - 300]) / 300, l = lufs (p); l >= -70) { all.push_back (l); total += p; }
    if (all.empty()) return 0;
    const double gate = lufs (total / (double) all.size()) - 20;
    std::erase_if (all, [gate] (double l) { return l < gate; });
    if (all.size() < 2) return 0;
    std::sort (all.begin(), all.end());
    const auto part = [&] (double p) { return all[(size_t) std::lround (p * (double) (all.size() - 1))]; };
    return part (0.95) - part (0.1);
}

std::vector<Peak> above (const Record& r, double gain, double ceiling)
{
    std::vector<Peak> all;
    const double edge = std::pow (10, (ceiling - gain + 0.005) / 20);
    int last = -1000;
    for (int i = 0; i < r.size(); ++i)
    {
        const float p = r.peak[(size_t) i];
        if (p <= edge) continue;
        const double over = decibels (p) + gain - ceiling;
        const int at = r.first + i;
        if (i - last > 100) all.push_back ({ at, over, 0, at, at });
        auto& now = all.back();
        now.to = at;
        if (over > now.over) { now.over = over; now.slot = at; }
        last = i;
    }
    return all;
}

Fit fit (const Record& r, Aim aim, double target, double ceiling)
{
    Fit f;
    f.before = f.after = measure (r);
    f.rangeBefore = f.rangeAfter = range (r);
    if (f.before[(size_t) aim] <= -70 || f.before[truePeak] <= -99) return f;
    f.any = true;
    f.wish = target - f.before[(size_t) aim];
    if (aim == integrated)
        for (int k = 0; k < 4; ++k)
        {
            const double now = measure (r, f.wish)[integrated];
            if (now <= -70) break;
            f.wish += target - now;
        }
    f.room = ceiling - f.before[truePeak];
    f.gain = std::clamp (std::min (f.wish, f.room), -60.0, 60.0);
    f.after = measure (r, f.gain);
    if (f.wish > f.room + 0.005) f.above = above (r, f.wish, ceiling);
    return f;
}

std::vector<float> course (const Record& r, int columns)
{
    std::vector<float> all;
    const int n = r.size();
    if (n < 1 || columns < 1) return all;
    const auto s = sums (r);
    for (int k = 0; k < columns; ++k)
    {
        const auto end = (size_t) std::clamp ((int) ((long long) (k + 1) * n / columns), 1, n);
        const size_t wide = std::min<size_t> (300, end);
        all.push_back (r.power[end - 1] < 0 ? -200.0f : (float) lufs ((s[end] - s[end - wide]) / (double) wide));
    }
    return all;
}
}
