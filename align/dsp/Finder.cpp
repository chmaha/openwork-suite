#include "Finder.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace openwork::align
{
void Finder::prepare (double newRate)
{
    rate = newRate;
    length = 16384;
    while (length < 0.3 * rate) length *= 2;
    wide = Fft (length);
    window.resize ((size_t) length);
    for (int i = 0; i < length; ++i) window[(size_t) i] = 0.5 - 0.5 * std::cos (2 * std::numbers::pi * i / length);
    in.assign ((size_t) length, {});
    work = in;
    turned.assign ((size_t) narrow.size(), {});
    low = (int) std::ceil (300 * length / rate);
    bins = std::min (narrow.size(), (int) (9000 * length / rate) - low);
    frames = (int) (passage * rate / (length / 4));
    const auto all = (size_t) frames * (size_t) bins;
    phase.assign (all, {});
    ratio.assign (all, 0);
    power = ratio;
    restart();
}

int Finder::add (const float* spot, const float* main, int count)
{
    const int hop = length / 4;
    for (int i = 0; i < count; ++i)
    {
        in[(size_t) filled] = { spot[i], main[i] };
        if (++filled < length) continue;
        filled = length - hop;
        double a = 0, b = 0;
        for (size_t k = 0; k < in.size(); ++k)
        {
            a += in[k].real() * in[k].real();
            b += in[k].imag() * in[k].imag();
            work[k] = in[k] * window[k];
        }
        std::copy (in.begin() + hop, in.end(), in.begin());
        if (std::min (a, b) < 1e-7 * length) continue;
        wide.forward (work.data());
        for (int k = 0; k < bins; ++k)
        {
            const auto n = (size_t) (low + k), at = (size_t) used * (size_t) bins + (size_t) k;
            const auto [s, m] = Fft::split (work[n], work[(size_t) length - n]);
            const auto x = std::conj (times (m, std::conj (s)));
            const double p = std::norm (s), q = std::norm (m);
            phase[at] = std::complex<float> (x / (std::abs (x) + 1e-20));
            power[at] = (float) p;
            ratio[at] = (float) (std::log (p + 1e-20) - std::log (q + 1e-20));
        }
        ++used;
        if (ready()) return i + 1;
    }
    return count;
}

Curve Finder::finish()
{
    std::vector<float> column ((size_t) used), least ((size_t) bins), quiet ((size_t) bins);
    for (int k = 0; k < bins; ++k)
    {
        const auto at = [&] (int f) { return (size_t) f * (size_t) bins + (size_t) k; };
        for (int f = 0; f < used; ++f) column[(size_t) f] = power[at (f)];
        std::nth_element (column.begin(), column.begin() + used / 2, column.end());
        quiet[(size_t) k] = column[(size_t) used / 2];
        for (int f = 0; f < used; ++f) column[(size_t) f] = power[at (f)] > quiet[(size_t) k] ? ratio[at (f)] : -1e9f;
        const int best = (int) (0.75 * (used - 1));
        std::nth_element (column.begin(), column.begin() + best, column.end());
        least[(size_t) k] = std::max (-1e8f, column[(size_t) best]);
    }
    const int n = narrow.size();
    std::vector<double> sum ((size_t) n);
    for (int f = 0; f < used; ++f)
    {
        std::fill (turned.begin(), turned.end(), Complex {});
        int many = 0;
        for (int k = 0; k < bins; ++k)
        {
            const auto at = (size_t) f * (size_t) bins + (size_t) k;
            if (ratio[at] < least[(size_t) k] || power[at] <= quiet[(size_t) k]) continue;
            turned[(size_t) k] = Complex (phase[at]);
            ++many;
        }
        if (many < 0.03 * bins) continue;
        narrow.forward (turned.data());
        for (int i = 0; i < n; ++i) sum[(size_t) i] += std::norm (turned[(size_t) i]) / many;
    }
    const double each = length / rate * 1000 / n;
    const int reach = std::max (1, (int) std::lround (0.3 / each));
    std::vector<double> soft ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        double total = 0;
        for (int d = -reach; d <= reach; ++d)
        {
            const double w = 0.5 + 0.5 * std::cos (std::numbers::pi * d / (reach + 1));
            soft[(size_t) i] += w * sum[(size_t) ((i + d + n) % n)];
            total += w;
        }
        soft[(size_t) i] /= total;
    }
    std::array<double, points> fine {};
    for (int p = 0; p < points; ++p)
    {
        const double x = toMs (p) / each, whole = std::floor (x), part = x - whole;
        const int i = ((int) whole % n + n) % n;
        fine[(size_t) p] = soft[(size_t) i] + part * (soft[(size_t) ((i + 1) % n)] - soft[(size_t) i]);
    }
    const auto [least_, most_] = std::minmax_element (fine.begin(), fine.end());
    const double floor = *least_, span = std::max (1e-12, *most_ - floor);
    Curve out {};
    for (size_t p = 0; p < fine.size(); ++p) out[p] = (std::uint8_t) std::lround (255 * (fine[p] - floor) / span);
    used = 0;
    return out;
}

// All passages together

static bool allowed (double ms, double tape) { return tape <= 0 || (ms >= 0 && ms <= tape / metre + 1.5); }

template <typename Values> static double highest (const Values& v, double tape)
{
    int best = -1;
    for (int p = 0; p < points; ++p)
        if (allowed (toMs (p), tape) && (best < 0 || v[(size_t) p] > v[(size_t) best])) best = p;
    return best < 0 ? 0 : toMs (best);
}

Answer answer (const std::vector<Curve>& all, double tape)
{
    Answer out;
    if (all.empty()) return out;
    std::vector<double> sum ((size_t) points);
    for (const auto& c : all)
    {
        for (size_t p = 0; p < c.size(); ++p) sum[p] += c[p];
        out.passages.push_back (highest (c, tape));
    }
    out.ms = highest (sum, tape);
    auto sorted = sum;
    std::nth_element (sorted.begin(), sorted.begin() + points / 2, sorted.end());
    const double base = sorted[(size_t) points / 2], top = std::max (1e-9, *std::max_element (sum.begin(), sum.end()) - base);
    for (double v : sum) out.curve.push_back ((float) std::max (0.0, (v - base) / top));
    for (int p = 1; p + 1 < points; ++p)
    {
        const float v = out.curve[(size_t) p];
        if (v < 0.45f || ! allowed (toMs (p), tape) || toMs (p) < 0) continue;
        const auto dip = [&] (int way)
        {
            float lowest = v;
            for (int q = p + way; q >= 0 && q < points && std::abs (q - p) < 50; q += way)
            {
                if (out.curve[(size_t) q] > v || (way < 0 && out.curve[(size_t) q] == v)) return std::abs (q - p) < 8 ? v : lowest;
                lowest = std::min (lowest, out.curve[(size_t) q]);
            }
            return lowest;
        };
        if (v - std::max (dip (-1), dip (1)) > 0.09f) out.hills.push_back ({ toMs (p), v });
    }
    std::sort (out.hills.begin(), out.hills.end(), [] (const Hill& a, const Hill& b) { return a.height > b.height; });
    if (out.hills.size() > 5) out.hills.resize (5);
    return out;
}

int agreeing (const Answer& a, double ms) { return (int) std::count_if (a.passages.begin(), a.passages.end(), [ms] (double p) { return std::abs (p - ms) < 2; }); }

Verdict judge (const Answer& a, double ms)
{
    const int all = (int) a.passages.size(), n = agreeing (a, ms);
    if (all == 0) return Verdict::nothing;
    if (all < 3) return Verdict::few;
    if (ms < -1) return n >= 0.45 * all ? Verdict::room : Verdict::unclear;
    return n >= 0.7 * all && all >= 6 ? Verdict::clear : n >= 0.45 * all ? Verdict::likely : Verdict::unclear;
}
}
