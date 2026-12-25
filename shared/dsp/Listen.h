#pragma once
#include "Fft.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace openwork
{
class Listen
{
public:
    static constexpr int points = 169;
    using Curve = std::array<float, points>;
    static double hertz (int i) { return 20 * std::exp2 (i / 16.8); }

    void begin (double sampleRate)
    {
        rate = sampleRate;
        length = rate > 100000 ? 131072 : rate > 50000 ? 65536 : 32768;
        fft = Fft (length);
        window.resize ((size_t) length);
        double sum = 0;
        for (int i = 0; i < length; ++i)
        {
            window[(size_t) i] = 0.5 - 0.5 * std::cos (2 * std::numbers::pi * (i + 0.5) / length);
            sum += window[(size_t) i];
        }
        for (auto& w : window) w *= 2 / sum;
        mid.assign ((size_t) length, 0);
        side = mid;
        work.resize ((size_t) length);
        total.assign ((size_t) length / 2 + 1, 0);
        steady = total;
        one = total;
        aside = total;
        leftPower = rightPower = 0;
        filled = 0;
        frames = heard = 0;
        earlier = {};
        drift = 100;
    }

    void add (const float* m, const float* s, int count)
    {
        for (int i = 0; i < count; ++i)
        {
            mid[(size_t) filled] = m[i];
            side[(size_t) filled] = s != nullptr ? s[i] : 0;
            if (++filled < length) continue;
            take();
            filled = length - length / 4;
            std::copy (mid.begin() + length / 4, mid.end(), mid.begin());
            std::copy (side.begin() + length / 4, side.end(), side.begin());
        }
    }

    double seconds() const { return heard * (length / 4) / rate; }
    bool ready() const { return heard >= 8; }
    bool settled() const { return seconds() >= 15 && drift < 0.35; }
    double progress() const { return settled() ? 1 : std::min (0.95, seconds() / 15 * std::min (1.0, 0.6 / std::max (drift, 0.1))); }
    double sampleRate() const { return rate; }
    double spacing() const { return rate / length; }

    Curve curve() const { return smooth (total, heard, spacing()); }

    Curve width() const
    {
        auto middle = total;
        for (size_t i = 0; i < middle.size(); ++i) middle[i] = std::max (0.0, middle[i] - aside[i]);
        const auto s = smooth (aside, heard, spacing()), m = smooth (middle, heard, spacing());
        Curve out;
        for (size_t i = 0; i < out.size(); ++i) out[i] = std::clamp (s[i] - m[i], -60.0f, 20.0f);
        return out;
    }

    double lean() const { return leftPower > 0 && rightPower > 0 ? 10 * std::log10 (leftPower / rightPower) : 0; }

    static Curve smooth (const std::vector<double>& power, double count, double spacing)
    {
        Curve out {};
        std::vector<double> sums (power.size() + 1, 0);
        for (size_t i = 0; i < power.size(); ++i) sums[i + 1] = sums[i] + power[i];
        const auto upTo = [&] (double bin)
        {
            const double x = std::clamp (bin + 0.5, 0.0, (double) power.size() - 0.001);
            const auto k = (size_t) x;
            return sums[k] + (x - (double) k) * power[k];
        };
        for (int i = 0; i < points; ++i)
        {
            const double centre = hertz (i) / spacing, low = centre * std::exp2 (-1.0 / 12), high = std::max (centre * std::exp2 (1.0 / 12), low + 1);
            out[(size_t) i] = (float) (10 * std::log10 ((upTo (high) - upTo (low)) / (high - low) * hertz (i) / std::max (1.0, count) + 1e-20));
        }
        return out;
    }
    double levelAt (int bin) const { return 10 * std::log10 (total[(size_t) bin] / std::max (1, heard) + 1e-20); }
    double steadiness (int bin) const { return heard > 0 ? steady[(size_t) bin] / heard : 0; }
    int bins() const { return (int) total.size(); }

private:
    void take()
    {
        for (int i = 0; i < length; ++i) work[(size_t) i] = { mid[(size_t) i] * window[(size_t) i], side[(size_t) i] * window[(size_t) i] };
        fft.forward (work.data());
        double sum = 0;
        const int half = length / 2;
        for (int i = 1; i < half; ++i)
        {
            const auto [a, b] = Fft::split (work[(size_t) i], work[(size_t) (length - i)]);
            sum += one[(size_t) i] = std::norm (a) + std::norm (b);
        }
        ++frames;
        if (sum < 1e-7) return;
        ++heard;
        running.resize (one.size() + 1);
        running[0] = 0;
        for (size_t i = 0; i < one.size(); ++i) running[i + 1] = running[i] + one[i];
        for (int i = 1; i < half; ++i)
        {
            total[(size_t) i] += one[(size_t) i];
            const auto [a, b] = Fft::split (work[(size_t) i], work[(size_t) (length - i)]);
            aside[(size_t) i] += std::norm (b);
            leftPower += std::norm (a + b);
            rightPower += std::norm (a - b);
            const int reach = std::max (6, i / 8), low = std::max (1, i - reach), high = std::min (half, i + reach + 1);
            const double around = (running[(size_t) high] - running[(size_t) low]) / (high - low);
            if (one[(size_t) i] > around * 1.8) steady[(size_t) i] += 1;
        }
        const int every = std::max (1, (int) (4 * rate / (length / 4)));
        if (heard % every != 0) return;
        const auto now = curve();
        double apart = 0, mean = 0;
        for (int i = 17; i < 150; ++i) mean += (now[(size_t) i] - earlier[(size_t) i]) / 133.0;
        for (int i = 17; i < 150; ++i) apart += std::pow (now[(size_t) i] - earlier[(size_t) i] - mean, 2) / 133.0;
        drift = heard == every ? 100 : std::sqrt (apart);
        earlier = now;
    }

    double rate = 48000, drift = 100;
    int length = 0, filled = 0, frames = 0, heard = 0;
    Fft fft;
    std::vector<double> window, mid, side, total, steady, one, running, aside;
    double leftPower = 0, rightPower = 0;
    std::vector<Complex> work;
    Curve earlier {};
};
}
