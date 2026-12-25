#include "Spread.h"
#include "Compressor.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace openwork::compressor
{
static constexpr double toLinear = std::numbers::ln10 / 20;

// The average balance of music, counted from the peak level of the whole sound

double Spread::line (double hertz)
{
    const double up = std::log2 (std::clamp (hertz, 20.0, 9000.0) / 500);
    return -16 - 4.5 * std::max (0.0, up) + 4 * std::min (0.0, up + 1.3);
}

void Spread::prepare (double r)
{
    rate = r;
    size = 2048 * (rate > 100000 ? 4 : rate > 50000 ? 2 : 1);
    hop = size / 8;
    fft = Fft (size);
    const auto n = (size_t) bins();
    window.resize ((size_t) size);
    for (int i = 0; i < size; ++i) window[(size_t) i] = std::sin (std::numbers::pi * (i + 0.5) / size);
    scale = 8.0 / ((double) size * size);
    base.resize (n);
    low.resize (n);
    high.resize (n);
    for (int k = 0; k < (int) n; ++k)
    {
        const auto at = (size_t) k;
        base[at] = line (hertz (k));
        low[at] = std::clamp ((int) std::lround (k * std::exp2 (-1.0 / 6)), 0, std::max (0, k - 1));
        high[at] = std::min ((int) n - 1, std::max (k + 1, (int) std::lround (k * std::exp2 (1.0 / 6))));
    }
    for (auto* set : { &sound, &key }) for (auto& v : *set) v.assign ((size_t) size, 0);
    for (auto* set : { &power, &levels, &weights }) for (auto& v : *set) v.assign (n, 0);
    for (auto* set : { &sum, &ready }) for (auto& pair : *set) for (auto& v : pair) v.assign ((size_t) size, 0);
    for (auto& v : spectrum) v.assign (n, {});
    run.assign (n + 1, 0);
    sparing.assign (n, 1);
    work.assign ((size_t) size, {});
    heard.assign ((size_t) size, {});
    shape = -1;
    reset();
}

void Spread::reset()
{
    for (auto* set : { &sound, &key }) for (auto& v : *set) std::fill (v.begin(), v.end(), 0);
    for (auto* set : { &sum, &ready }) for (auto& pair : *set) for (auto& v : pair) std::fill (v.begin(), v.end(), 0);
    for (auto& v : weights) std::fill (v.begin(), v.end(), 1);
    filled = 0;
}

void Spread::feed (const double* const* in, const double* const* side, int channels, int count)
{
    for (int c = 0; c < channels; ++c)
    {
        std::copy_n (in[c], count, sound[(size_t) c].begin() + size - hop + filled);
        std::copy_n (side[c], count, key[(size_t) c].begin() + size - hop + filled);
    }
}

void Spread::next (int count, std::array<std::array<const double*, 2>, parts>& out)
{
    for (size_t p = 0; p < parts; ++p)
        for (size_t c = 0; c < 2; ++c) out[p][c] = ready[p][c].data() + filled;
    filled += count;
}

void Spread::look (int channels)
{
    const auto n = (size_t) bins();
    for (int i = 0; i < size; ++i) heard[(size_t) i] = Complex (key[0][(size_t) i], channels > 1 ? key[1][(size_t) i] : 0) * window[(size_t) i];
    fft.forward (heard.data());
    for (size_t k = 0; k < n; ++k)
    {
        const auto [l, r] = Fft::split (heard[k], heard[(size_t) ((size - (int) k) % size)]);
        power[0][k] = std::norm (l) * scale;
        power[1][k] = std::norm (r) * scale;
    }
    for (size_t c = 0; c < (size_t) channels; ++c)
    {
        run[0] = 0;
        for (size_t k = 0; k < n; ++k) run[k + 1] = run[k] + power[c][k];
        for (size_t k = 0; k < n; ++k) levels[c][k] = run[(size_t) high[k] + 1] - run[(size_t) low[k]];
    }
    if (channels > 1 && ! wish.apart)
        for (size_t k = 0; k < n; ++k)
        {
            const double top = std::max (levels[0][k], levels[1][k]);
            for (auto& v : levels) v[k] += wish.link * (top - v[k]);
        }
}

void Spread::split (int channels, double reduction)
{
    const auto n = (size_t) bins();
    if (wish.spare != shape || wish.hertz != shapeHertz)
    {
        shape = wish.spare;
        shapeHertz = wish.hertz;
        for (size_t k = 0; k < n; ++k)
        {
            const double x = std::log2 (std::max (1.0, hertz ((int) k)) / shapeHertz);
            sparing[k] = shape == 1 ? 1 / (1 + std::exp2 (4 * x)) : shape == 3 ? 1 / (1 + std::exp2 (-4 * x)) : shape == 2 ? std::exp (-3 * x * x) : 0;
        }
    }
    const double now = std::clamp (reduction, 1.0, 24.0);
    std::array<double, parts> gains {};
    for (size_t p = 0; p < parts; ++p) gains[p] = std::exp (-toLinear * now * steps[p]);
    for (size_t c = 0; c < (size_t) channels; ++c)
    {
        auto& w = weights[c];
        double total = 1e-20, taken = 0;
        for (size_t k = 0; k < n; ++k)
        {
            const double db = 10 * std::log10 (levels[c][k] + 1e-16);
            w[k] = 0.25 + knee (db - wish.threshold - base[k], wish.knee);
            total += power[c][k];
            taken += power[c][k] * w[k];
        }
        const double even = total / std::max (1e-30, taken);
        for (size_t k = 0; k < n; ++k) w[k] = std::min (most, (1 + wish.amount * (std::min (most, even * w[k]) - 1)) * (1 - wish.spared * sparing[k]));
    }
    const bool coded = wish.coded && channels > 1;
    for (int i = 0; i < size; ++i)
    {
        const double l = sound[0][(size_t) i], r = channels > 1 ? sound[1][(size_t) i] : 0;
        work[(size_t) i] = Complex (coded ? (l + r) / 2 : l, coded ? (l - r) / 2 : r) * window[(size_t) i];
    }
    fft.forward (work.data());
    for (size_t k = 0; k < n; ++k)
    {
        const auto [l, r] = Fft::split (work[k], work[(size_t) ((size - (int) k) % size)]);
        spectrum[0][k] = l;
        spectrum[1][k] = r;
    }
    const auto share = [&] (size_t c, size_t k, size_t p)
    {
        const double w = weights[c][k];
        size_t at = 0;
        while (at + 2 < (size_t) parts && w > steps[at + 1]) ++at;
        if (p != at && p != at + 1) return 0.0;
        const double upper = std::clamp ((gains[at] - std::exp (-toLinear * now * w)) / (gains[at] - gains[at + 1]), 0.0, 1.0);
        return p == at ? 1 - upper : upper;
    };
    const double level = 2.0 * hop / size;
    for (size_t p = 0; p < parts; ++p)
    {
        for (size_t c = 0; c < 2; ++c)
        {
            auto& s = sum[p][c];
            std::copy (s.begin() + hop, s.end(), s.begin());
            std::fill (s.end() - hop, s.end(), 0);
        }
        bool any = false;
        for (size_t k = 0; k < n; ++k)
        {
            const double a = share (0, k, p), b = channels > 1 ? share (1, k, p) : 0;
            any = any || a > 0 || b > 0;
            const Complex l = spectrum[0][k] * a, r = spectrum[1][k] * b;
            const size_t mirror = ((size_t) size - k) % (size_t) size;
            work[k] = { l.real() - r.imag(), l.imag() + r.real() };
            if (mirror != k) work[mirror] = { l.real() + r.imag(), r.real() - l.imag() };
        }
        if (any)
        {
            fft.inverse (work.data());
            for (int i = 0; i < size; ++i)
            {
                const auto at = (size_t) i;
                sum[p][0][at] += work[at].real() * window[at] * level;
                sum[p][1][at] += work[at].imag() * window[at] * level;
            }
        }
        for (size_t c = 0; c < 2; ++c) std::copy_n (sum[p][c].begin(), hop, ready[p][c].begin());
    }
    for (auto* set : { &sound, &key }) for (auto& v : *set) std::copy (v.begin() + hop, v.end(), v.begin());
    filled = 0;
}

void Spread::turn (std::span<Spread* const> all, const int* channels, const bool* joins, const Bond& bond, const double* reduction)
{
    if (all.empty() || all[0]->filled < all[0]->hop) return;
    for (size_t g = 0; g < all.size(); ++g) all[g]->look (channels[g]);
    for (int ring = 0; ring < 2; ++ring)
        for (size_t k = 0; bond.amount (ring) > 0 && k < (size_t) all[0]->bins(); ++k)
        {
            const double share = bond.amount (ring);
            const auto each = [&] (auto&& what)
            {
                for (size_t g = 0; g < all.size(); ++g)
                    for (int c = 0; bond.member (ring, g, joins[g]) && c < channels[g]; ++c) what (all[g]->levels[(size_t) c][k], all[g]->wish.apart ? c : 0);
            };
            double top[2] {};
            each ([&] (double& v, int side) { top[side] = std::max (top[side], v); });
            each ([&] (double& v, int side) { v += share * (top[side] - v); });
        }
    for (size_t g = 0; g < all.size(); ++g) all[g]->split (channels[g], reduction[g]);
}
}
