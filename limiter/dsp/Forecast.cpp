#include "Forecast.h"
#include "Stages.h"
#include "Dynamics.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>

namespace openwork::limiter
{
namespace
{
Outcome play (const std::vector<float>& sound, double rate, Settings s, double gain, const Stop& stop, std::vector<float>* kept)
{
    constexpr int block = 512;
    s.gain = gain;
    s.unity = s.removed = false;
    s.hear = -1;
    const auto limiter = std::make_unique<Master>();
    const auto meter = std::make_unique<Dynamics>();
    limiter->prepare (rate);
    limiter->set (s, 0);
    limiter->reset();
    meter->prepare (rate);
    std::array<std::array<double, block>, 2> part;
    double* audio[] { part[0].data(), part[1].data() };
    double most = 0;
    const size_t frames = sound.size() / 2, late = kept == nullptr ? 0 : (size_t) limiter->latency();
    if (kept != nullptr) kept->assign (sound.size(), 0);
    for (size_t at = 0; at < frames + late && ! stop(); at += block)
    {
        const int n = (int) std::min<size_t> (block, frames + late - at);
        for (int i = 0; i < n; ++i)
            for (size_t c = 0; c < 2; ++c) part[c][(size_t) i] = at + (size_t) i < frames ? sound[2 * (at + (size_t) i) + c] : 0;
        limiter->process (audio, nullptr, 2, n, [&] (int, double down) { most = std::max (most, down); });
        meter->process (audio, 2, n);
        if (kept == nullptr) continue;
        for (size_t i = 0; i < (size_t) n; ++i)
            for (size_t c = 0; c < 2 && at + i >= late; ++c) (*kept)[2 * (at + i - late) + c] = (float) part[c][i];
    }
    return { gain, meter->loud.whole, meter->middle, most };
}
}

Outcome forecast (const std::vector<float>& sound, double rate, Settings s, double gain, const Stop& stop) { return play (sound, rate, s, gain, stop, nullptr); }

// Attacks

std::vector<double> Attacks::rises (const std::vector<float>& sound, double rate)
{
    const size_t frames = sound.size() / 2, hop = (size_t) (step * rate), shorter = (size_t) (fast * rate), longer = (size_t) (slow * rate);
    std::vector<double> sum (frames + 1), all;
    for (size_t i = 0; i < frames; ++i) sum[i + 1] = sum[i] + (double) sound[2 * i] * sound[2 * i] + (double) sound[2 * i + 1] * sound[2 * i + 1];
    for (size_t t = longer; t + shorter < frames; t += hop)
        all.push_back (10 * std::log10 (((sum[t + shorter] - sum[t]) / (double) shorter + 1e-9) / ((sum[t] - sum[t - longer]) / (double) longer + 1e-9)));
    return all;
}

Attacks Attacks::of (const std::vector<float>& sound, double rate)
{
    Attacks a;
    const auto all = rises (sound, rate);
    if (all.empty()) return a;
    auto sorted = all;
    const auto edge = sorted.begin() + (std::ptrdiff_t) (sorted.size() * 95 / 100);
    std::nth_element (sorted.begin(), edge, sorted.end());
    const double from = std::max (least, *edge);
    for (size_t i = 0; i < all.size(); ++i)
        if (all[i] >= from) { a.moments.push_back ((int) i); a.rise += all[i]; }
    if ((int) a.moments.size() < fewest) a = {};
    return a;
}

double Attacks::kept (const std::vector<float>& after, double rate) const
{
    if (moments.empty()) return -1;
    const auto all = rises (after, rate);
    double sum = 0;
    for (int m : moments) if ((size_t) m < all.size()) sum += all[(size_t) m];
    return std::max (0.0, 100 * sum / rise);
}

Trial matched (const std::vector<float>& sound, double rate, const Settings& s, double loudness, double start, const Attacks& attacks, const Stop& stop)
{
    constexpr double highest = 30, near = 0.1;
    double low = 0, high = highest, gain = std::clamp (start, 0.0, highest), lastGain = 0, last = 0;
    std::vector<float> after;
    Trial best;
    for (int run = 0; run < 9 && ! stop(); ++run)
    {
        const auto o = play (sound, rate, s, gain, stop, &after);
        const double off = loudness - o.loudness;
        best = { gain, o.loudness, -1, std::abs (off) <= near };
        if (best.reached || (off > 0 && gain >= highest) || (off < 0 && gain <= 0)) break;
        (off > 0 ? low : high) = gain;
        const double slope = run == 0 ? 0.9 : std::clamp ((o.loudness - last) / (gain - lastGain), 0.1, 1.2);
        lastGain = gain;
        last = o.loudness;
        const double next = gain + off / slope;
        gain = off > 0 && next >= highest ? highest : off < 0 && next <= 0 ? 0 : next > low && next < high ? next : (low + high) / 2;
    }
    if (best.reached) best.punch = attacks.kept (after, rate);
    return best;
}

Outcome between (const std::vector<Outcome>& curve, double gain)
{
    if (curve.empty()) return {};
    if (gain <= curve.front().gain) return curve.front();
    for (size_t i = 1; i < curve.size(); ++i)
        if (gain <= curve[i].gain)
        {
            const auto &a = curve[i - 1], &b = curve[i];
            const double t = (gain - a.gain) / (b.gain - a.gain);
            return { gain, a.loudness + t * (b.loudness - a.loudness), a.dynamics + t * (b.dynamics - a.dynamics), a.reduction + t * (b.reduction - a.reduction) };
        }
    return curve.back();
}

double gainFor (const std::vector<Outcome>& curve, double dynamics)
{
    if (! curve.empty()) dynamics = std::min (dynamics, curve[0].dynamics - 0.3);
    for (size_t i = 0; i < curve.size(); ++i)
    {
        if (curve[i].dynamics > dynamics) continue;
        if (i == 0) return curve[0].gain;
        const auto &a = curve[i - 1], &b = curve[i];
        return a.gain + (b.gain - a.gain) * (a.dynamics - dynamics) / std::max (1e-6, a.dynamics - b.dynamics);
    }
    return curve.empty() ? 0 : curve.back().gain;
}
}
