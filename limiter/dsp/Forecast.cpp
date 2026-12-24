#include "Forecast.h"
#include "Stages.h"
#include "Dynamics.h"
#include <memory>

namespace openwork::limiter
{
Outcome forecast (const std::vector<float>& sound, double rate, Settings s, double gain, const std::atomic<bool>& stop)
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
    const size_t frames = sound.size() / 2;
    for (size_t at = 0; at < frames && ! stop; at += block)
    {
        const int n = (int) std::min<size_t> (block, frames - at);
        for (int i = 0; i < n; ++i)
            for (size_t c = 0; c < 2; ++c) part[c][(size_t) i] = sound[2 * (at + (size_t) i) + c];
        limiter->process (audio, nullptr, 2, n, [&] (int, double down) { most = std::max (most, down); });
        meter->process (audio, 2, n);
    }
    return { gain, meter->loud.whole, meter->middle, most };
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
