#include "Match.h"
#include "Calm.h"
#include "Fit.h"
#include <algorithm>
#include <cmath>
#include <future>
#include <memory>
#include <numbers>
#include <numeric>

namespace openwork::reverb
{
namespace
{
constexpr double hop = 0.002, skipped = 0.005;

double decibels (double power) { return 10 * std::log10 (power + 1e-30); }

struct Fall { double seconds = 0, energy = 0, range = 0; std::vector<double> rest; };

Fall fall (const std::vector<double>& power, size_t from)
{
    Fall f;
    if (power.size() < from + 20) return f;
    const size_t tail = std::max<size_t> (5, (power.size() - from) / 10);
    const double noise = std::accumulate (power.end() - (std::ptrdiff_t) tail, power.end(), 0.0) / (double) tail;
    constexpr size_t wide = 10;
    double top = 0, sum = 0;
    size_t end = power.size() - 1, peak = from;
    std::vector<double> smooth (power.size(), 0);
    for (size_t i = from; i < power.size(); ++i)
    {
        sum += power[i];
        if (i >= from + wide) sum -= power[i - wide];
        smooth[i] = sum / (double) std::min (wide, i - from + 1);
        if (smooth[i] > top) { top = smooth[i]; peak = i; }
    }
    if (top <= 0) return f;
    for (size_t i = peak; i < power.size(); ++i)
        if (smooth[i] < 4 * noise + 1e-9 * top) { end = i; break; }
    f.range = decibels (top) - decibels (std::max (noise, 1e-12 * top));
    f.rest.assign (power.size(), 0);
    const auto slope = [&] (double high, double low, double& per)
    {
        double sx = 0, sy = 0, sxx = 0, sxy = 0, n = 0;
        for (size_t i = from; i < end; ++i)
        {
            const double v = decibels (f.rest[i] / f.rest[from]);
            if (v > high) continue;
            if (v < low) break;
            sx += (double) i; sy += v; sxx += (double) i * (double) i; sxy += (double) i * v; ++n;
        }
        const double base = n * sxx - sx * sx;
        if (n < 4 || base <= 0) return false;
        per = (n * sxy - sx * sy) / base;
        return per < 0;
    };
    double per = -1e9;
    for (int pass = 0; pass < 3; ++pass)
    {
        const double last = smooth[std::min (end, power.size() - 1)], beyond = per > -1e8 ? std::max (0.0, last - noise) * 10 / std::numbers::ln10 / -per : 0;
        double all = beyond;
        for (size_t i = end; i-- > from;) f.rest[i] = all += std::max (0.0, power[i] - noise);
        if (f.rest[from] <= 0 || ! slope (-5, -std::clamp (f.range - 8, 12.0, 35.0), per)) return f;
    }
    f.energy = f.rest[from];
    f.seconds = -60 / per * hop;
    return f;
}

std::array<std::vector<double>, 2> play (const Settings& s, double seconds, double rate)
{
    auto reverb = std::make_unique<Reverb>();
    reverb->set (s);
    reverb->prepare (rate);
    std::array<std::vector<double>, 2> x;
    for (auto& c : x) { c.assign ((size_t) (seconds * rate), 0); c[0] = 1; }
    for (size_t at = 0; at < x[0].size(); at += 512) reverb->process (&x[0][at], &x[1][at], (int) std::min<size_t> (512, x[0].size() - at));
    return x;
}

double spreadOf (double sides) { return sides < 1.15 ? 0.7 * std::min (1.0, sides) : std::min (1.2, 1 + (sides - 1) / 2.4); }
}

// Listening

Heard hear (const std::vector<double>& left, const std::vector<double>& right, double rate)
{
    Heard h;
    double top = 0;
    for (const auto* c : { &left, &right })
        for (double v : *c) top = std::max (top, std::abs (v));
    if (top <= 0) return h;
    size_t begin = 0;
    while (begin < left.size() && std::max (std::abs (left[begin]), std::abs (right[begin])) < 0.1 * top) ++begin;
    h.start = (double) begin / rate;
    const size_t step = (size_t) std::lround (hop * rate), parts = left.size() > begin ? (left.size() - begin) / step : 0, from = (size_t) std::lround (skipped / hop);
    if (parts < from + 25) return h;
    double middle = 0, side = 0;
    for (size_t i = begin + (size_t) (0.05 * rate); i < left.size(); ++i)
    {
        middle += (left[i] + right[i]) * (left[i] + right[i]);
        side += (left[i] - right[i]) * (left[i] - right[i]);
    }
    h.stereo = side > 1e-6 * middle;
    h.sides = std::sqrt (side / (middle + 1e-30));
    double weight = 0;
    for (size_t b = 0; b < Heard::bands; ++b)
    {
        h.hertz[b] = 63 * std::exp2 (b / 2.0);
        if (h.hertz[b] > 0.42 * rate) continue;
        const SvfCoefficients pass { std::tan (std::numbers::pi * h.hertz[b] / rate), 0.5, 0, 0.5, 0 };
        std::vector<double> power (parts, 0);
        for (const auto* c : { &left, &right })
        {
            std::array<SvfState, 2> f;
            for (size_t p = 0; p < parts; ++p)
            {
                double sum = 0;
                for (size_t i = begin + p * step; i < begin + (p + 1) * step; ++i)
                {
                    const double v = f[1].tick (f[0].tick ((*c)[i], pass), pass);
                    sum += v * v;
                }
                power[p] += sum;
            }
        }
        const auto f = fall (power, from);
        if (f.energy <= 0 || f.seconds <= 0) continue;
        h.trust[b] = f.range > 20 ? 1 : f.range > 12 ? 0.3 : 0;
        h.seconds[b] = f.seconds;
        h.level[b] = decibels (f.energy);
        for (size_t m = 0; m < Heard::marks; ++m)
        {
            const auto i = (size_t) (Heard::times[m] / hop);
            h.left[b][m] = i < f.rest.size() && f.rest[i] > 0 ? std::max (-60.0, decibels (f.rest[i] / f.energy)) : -60;
        }
        if (h.hertz[b] < 200 || h.hertz[b] > 6000) continue;
        h.range = std::max (h.range, f.range);
        double moment = 0, all = 0;
        for (size_t p = from; p < parts; ++p) { moment += power[p] * (double) p * hop; all += power[p]; }
        h.centre += moment / all;
        weight += 1;
    }
    if (weight > 0) h.centre /= weight;
    double sum = 0, n = 0;
    for (size_t b = 0; b < Heard::bands; ++b)
        if (h.trust[b] > 0 && h.hertz[b] > 400 && h.hertz[b] < 2600) { sum += std::log (h.seconds[b]); ++n; }
    h.middle = n > 0 ? std::exp (sum / n) : 0;
    return h;
}

double apart (const Heard& wanted, const Heard& found)
{
    double mean = 0, all = 0, sum = 0;
    for (size_t b = 0; b < Heard::bands; ++b) { mean += wanted.trust[b] * (wanted.level[b] - found.level[b]); all += wanted.trust[b]; }
    if (all <= 0) return 1e9;
    mean /= all;
    for (size_t b = 0; b < Heard::bands; ++b)
    {
        double own = std::pow (wanted.level[b] - found.level[b] - mean, 2);
        for (size_t m = 0; m < Heard::marks; ++m) own += std::pow (std::max (-40.0, wanted.left[b][m]) - std::max (-40.0, found.left[b][m]), 2);
        sum += wanted.trust[b] * own / (Heard::marks + 1);
    }
    return std::sqrt (sum / all);
}

// Matching

Matched match (const std::vector<double>& left, const std::vector<double>& right, double rate, const Settings& keep, const std::atomic<bool>* stop, std::atomic<int>* percent)
{
    const Calm calm;
    Matched result;
    result.settings = keep;
    const auto wanted = hear (left, right, rate);
    const double sure = std::accumulate (wanted.trust.begin(), wanted.trust.end(), 0.0);
    if (sure < 3 || wanted.range < 15 || wanted.middle < 0.05 || wanted.middle > 40) return result;
    const bool odd = wanted.range < 25 || wanted.centre > 0.35 * wanted.middle + 0.05;

    const auto attempt = [&] (Style style)
    {
        const Calm still;
        Matched m;
        auto& s = m.settings;
        s = Settings();
        s.style = style;
        s.mix = 1;
        s.movement = 0;
        s.width = wanted.stereo ? spreadOf (wanted.sides) : 0.7;
        s.decay = std::clamp (wanted.middle, 0.2, 20.0);
        double longest = 0;
        for (size_t b = 0; b < Heard::bands; ++b) longest = std::max (longest, wanted.trust[b] * wanted.seconds[b]);
        const double length = std::clamp (0.7 * longest + 0.3, 0.6, 12.0);
        const auto listen = [&] { const auto y = play (s, length, rate); return hear (y[0], y[1], rate); };
        const auto quits = [&] { return stop != nullptr && *stop; };
        std::array<double, Heard::bands> longer {}, louder {};
        const auto draw = [&] (std::array<eq::Band, bands>& into, const std::array<double, Heard::bands>& db, bool time)
        {
            eq::Goal g;
            g.rate = rate;
            g.most = bands;
            g.cuts = false;
            g.close = time ? 0.3 : 0.5;
            g.tallest = time ? 12 : 24;
            for (size_t b = 0; b < Heard::bands; ++b)
            {
                if (wanted.trust[b] <= 0) continue;
                g.hz.push_back (wanted.hertz[b]);
                g.db.push_back (std::clamp (db[b], time ? -18.0 : -24.0, time ? 12.0 : 24.0));
                g.weight.push_back (wanted.trust[b] * (wanted.hertz[b] < 100 ? 0.5 : 1));
            }
            into = {};
            size_t n = 0;
            for (auto band : eq::fit (g))
            {
                if (n == (size_t) bands || (band.shape != eq::Shape::bell && band.shape != eq::Shape::lowShelf && band.shape != eq::Shape::highShelf)) continue;
                band.order = 2;
                band.gain = std::clamp (band.gain, time ? -18.0 : -30.0, time ? 12.0 : 30.0);
                band.q = std::clamp (band.q, 0.1, time ? 4.0 : 6.0);
                band.frequency = std::clamp (band.frequency, 20.0, 20000.0);
                into[n++] = band;
            }
        };
        {
            Shape own;
            own.set (s, rate);
            for (size_t b = 0; b < Heard::bands; ++b)
                if (wanted.trust[b] > 0) longer[b] = 20 * std::log10 (wanted.seconds[b] / own.seconds (wanted.hertz[b]));
            draw (s.times, longer, true);
        }
        const auto correct = [&] (const Heard& now)
        {
            double mean = 0;
            for (size_t b = 0; b < Heard::bands; ++b) mean += wanted.trust[b] * (wanted.level[b] - now.level[b]) / sure;
            for (size_t b = 0; b < Heard::bands; ++b)
            {
                if (wanted.trust[b] <= 0) continue;
                if (now.seconds[b] > 0) longer[b] += 0.7 * std::clamp (20 * std::log10 (wanted.seconds[b] / now.seconds[b]), -6.0, 6.0);
                louder[b] += 0.9 * (wanted.level[b] - now.level[b] - mean);
            }
            draw (s.times, longer, true);
            draw (s.tones, louder, false);
        };
        correct (listen());
        const auto early = [&]
        {
            const auto now = listen();
            double sum = 0, all = 0;
            for (size_t b = 0; b < Heard::bands; ++b)
                for (size_t k = 0; k < Heard::marks; ++k)
                {
                    const double w = wanted.trust[b] * (wanted.hertz[b] > 180 && wanted.hertz[b] < 9000 ? 1 : 0.2);
                    sum += w * std::pow (std::max (-30.0, wanted.left[b][k]) - std::max (-30.0, now.left[b][k]), 2);
                    all += w;
                }
            return sum / all;
        };
        double best = 1e30;
        const auto settle = [&] (double& value, std::initializer_list<double> tries)
        {
            double chosen = value;
            for (double t : tries)
            {
                if (quits()) return;
                value = t;
                if (const double e = early(); e < best) { best = e; chosen = t; }
            }
            value = chosen;
        };
        settle (s.distance, { 0, 0.25, 0.5, 0.75, 1 });
        settle (s.build, { -0.6, -0.3, 0.4 });
        settle (s.distance, { std::max (0.0, s.distance - 0.12), std::min (1.0, s.distance + 0.12) });
        if (percent != nullptr) *percent += 15;
        m.error = 1e30;
        auto kept = s;
        for (int round = 0; round < 4 && ! quits(); ++round)
        {
            const auto now = listen();
            if (const double e = apart (wanted, now); e < m.error) { m.error = e; kept = s; }
            if (round < 3) correct (now);
            if (percent != nullptr) *percent += 4;
        }
        s = kept;
        return m;
    };
    std::array<std::future<Matched>, styles> all;
    for (size_t i = 0; i < styles; ++i) all[i] = std::async (std::launch::async, attempt, (Style) i);
    Matched best;
    best.error = 1e30;
    for (auto& f : all)
        if (auto m = f.get(); m.error < best.error) best = m;
    if (stop != nullptr && *stop) return result;

    auto& s = result.settings;
    const auto& b = best.settings;
    s.style = b.style;
    s.decay = b.decay;
    s.pace = 1;
    s.distance = b.distance;
    s.build = b.build;
    s.predelay = wanted.start < 0.003 ? 0 : std::min (500.0, wanted.start * 1000);
    s.brightness = s.body = 0;
    s.width = b.width;
    s.centre = 0;
    s.times = b.times;
    s.tones = b.tones;
    result.error = best.error;
    result.verdict = odd || best.error > 6 ? Matched::Verdict::unsure : Matched::Verdict::good;
    if (percent != nullptr) *percent = 100;
    return result;
}
}
