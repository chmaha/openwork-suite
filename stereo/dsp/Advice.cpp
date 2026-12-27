#include "Advice.h"
#include <functional>

namespace openwork::stereo
{
static double read (const Listen::Curve& c, double hz)
{
    const double x = std::clamp (16.8 * std::log2 (hz / 20), 0.0, Listen::points - 1.001);
    const auto i = (size_t) x;
    return c[i] + (x - (double) i) * (c[i + 1] - c[i]);
}

Loss losses (const Listen::Curve& wide, double limit)
{
    Loss best, now;
    double sum = 0, top = 0;
    const auto close = [&] { if (now.any() && now.to >= now.from * 1.2 && sum > top) { top = sum; best = now; } now = {}; sum = 0; };
    for (int i = 0; i < Listen::points; ++i)
    {
        const double hz = Listen::hertz (i), l = lost (wide[(size_t) i]);
        if (hz < 40 || hz > 16000 || l < limit) { close(); continue; }
        if (! now.any()) now.from = hz;
        now.to = hz;
        now.most = std::max (now.most, l);
        sum += l;
    }
    close();
    return best;
}

// A curve with a few points

static Curve fitted (double low, const std::function<double (double)>& width, bool never)
{
    constexpr double first = 100, last = 12000;
    const double step = std::log2 (last / first) / (mostPoints - 1);
    Curve c;
    c.low = low;
    for (int i = 0; i < mostPoints; ++i)
    {
        const double hz = first * std::exp2 (i * step);
        double sum = 0, least = 1e9;
        for (int k = -8; k <= 8; ++k)
        {
            const double w = std::max (0.02, width (hz * std::exp2 (k * step / (never ? 8 : 16))));
            sum += std::log (w) / 17;
            least = std::min (least, w);
        }
        c.points.push_back ({ std::round (hz), std::clamp (never ? least : std::exp (sum), 0.0, 2.0) });
    }
    for (size_t i = 1; i + 1 < c.points.size();)
    {
        auto less = c;
        less.points.erase (less.points.begin() + (std::ptrdiff_t) i);
        bool same = true;
        for (const auto& p : c.points) same = same && std::abs (less.drawn (p.hz) - p.width) < 0.03;
        if (same) c = less; else ++i;
    }
    if (c.points.size() == 2 && std::abs (c.points[0].width - c.points[1].width) < 0.03) c.points.pop_back();
    return c;
}

Curve gentler (const Curve& now, const Listen::Curve& wide, double most)
{
    const double limit = 10 * std::log10 (std::pow (10, most / 10) - 1);
    return fitted (now.low, [&] (double hz) { return now.drawn (hz) * std::pow (10, std::clamp (limit - read (wide, hz), -24.0, 0.0) / 20); }, true);
}

Curve toward (const Curve& now, const Listen::Curve& wide, const Listen::Curve& wanted, double most)
{
    return fitted (now.low, [&] (double hz) { return now.drawn (hz) * std::pow (10, std::clamp (read (wanted, hz) - read (wide, hz), -most, most) / 20); }, false);
}

// Timing

void Timing::begin (double r)
{
    rate = r;
    length = rate > 100000 ? 131072 : rate > 50000 ? 65536 : 32768;
    fft = Fft (length);
    window.resize ((size_t) length);
    for (int i = 0; i < length; ++i) window[(size_t) i] = 0.5 - 0.5 * std::cos (2 * std::numbers::pi * (i + 0.5) / length);
    in.assign ((size_t) length, {});
    work.resize ((size_t) length);
    cross.assign ((size_t) length / 2 + 1, {});
    left.assign (cross.size(), 0);
    right = left;
    filled = heard = 0;
}

void Timing::add (const float* middle, const float* sides, int count)
{
    for (int i = 0; i < count; ++i)
    {
        in[(size_t) filled] = { (double) middle[i] + sides[i], (double) middle[i] - sides[i] };
        if (++filled < length) continue;
        filled = length / 2;
        for (size_t k = 0; k < in.size(); ++k) work[k] = in[k] * window[k];
        std::copy (in.begin() + length / 2, in.end(), in.begin());
        fft.forward (work.data());
        double sum = 0;
        for (size_t k = 1; k + 1 < cross.size(); ++k) sum += std::norm (work[k]);
        if (sum < 1e-3) continue;
        ++heard;
        for (size_t k = 1; k + 1 < cross.size(); ++k)
        {
            const auto [l, r] = Fft::split (work[k], work[(size_t) length - k]);
            cross[k] += std::conj (l) * r;
            left[k] += std::norm (l);
            right[k] += std::norm (r);
        }
    }
}

Timing::Result Timing::result() const
{
    Result out;
    if (heard < 4) return out;
    constexpr int finer = 8;
    const int n = length * finer;
    std::vector<Complex> x ((size_t) n);
    double full = 0, bins = 0;
    for (size_t k = 1; k + 1 < cross.size(); ++k)
    {
        const double hz = (double) k * rate / length;
        if (hz < 60 || hz > 12000) continue;
        const double size = std::abs (cross[k]), alike = size * size / (left[k] * right[k] + 1e-30);
        if (size <= 0) continue;
        const double weight = std::min (1.0, alike) / hz;
        x[k] = cross[k] / size * weight;
        x[(size_t) n - k] = std::conj (x[k]);
        full += 2 * weight;
        bins += 2 / hz;
    }
    if (full <= 0) return out;
    Fft (n).forward (x.data());
    const int reach = (int) (0.02 * rate) * finer;
    int best = 0;
    double top = 0;
    for (int i = -reach; i <= reach; ++i)
        if (const double v = x[(size_t) ((n - i) % n)].real(); std::abs (v) > std::abs (top)) { top = v; best = i; }
    out.samples = (double) best / finer;
    out.reversed = top < 0;
    out.sure = std::abs (top) > 0.5 * full && full > 0.15 * bins;
    return out;
}
}
