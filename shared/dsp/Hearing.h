#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>
#include <vector>

namespace openwork::hearing
{
inline constexpr int thirds = 28, zones = 21, steps = 240;

// Tables of the method

inline constexpr std::array<double, 8> ranges { 45, 55, 65, 71, 80, 90, 100, 120 };
inline constexpr std::array<std::array<double, 11>, 8> lows { {
    { -32, -24, -16, -10, -5, 0, -7, -3, 0, -2, 0 }, { -29, -22, -15, -10, -4, 0, -7, -2, 0, -2, 0 }, { -27, -19, -14, -9, -4, 0, -6, -2, 0, -2, 0 }, { -25, -17, -12, -9, -3, 0, -5, -2, 0, -2, 0 },
    { -23, -16, -11, -7, -3, 0, -4, -1, 0, -1, 0 }, { -20, -14, -10, -6, -3, 0, -4, -1, 0, -1, 0 }, { -18, -12, -9, -6, -2, 0, -3, -1, 0, -1, 0 }, { -15, -10, -8, -4, -2, 0, -3, -1, 0, -1, 0 } } };
inline constexpr std::array<double, 20> quietest { 30, 18, 12, 8, 7, 6, 5, 4, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3 };
inline constexpr std::array<double, 20> ear { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, -0.5, -1.6, -3.2, -5.4, -5.6, -4, -1.5, 2, 5, 12 };
inline constexpr std::array<double, 20> room { 0, 0, 0.5, 0.9, 1.2, 1.6, 2.3, 2.8, 3, 2, 0, -1.4, -2, -1.9, -1, 0.5, 3, 4, 4.3, 4 };
inline constexpr std::array<double, 20> fit { -0.25, -0.6, -0.8, -0.8, -0.5, 0, 0.5, 1.1, 1.5, 1.7, 1.8, 1.8, 1.7, 1.6, 1.4, 1.2, 0.8, 0.5, 0, -0.5 };
inline constexpr std::array<double, zones> ends { 0.9, 1.8, 2.8, 3.5, 4.4, 5.4, 6.6, 7.9, 9.2, 10.6, 12.3, 13.8, 15.2, 16.7, 18.1, 19.3, 20.6, 21.8, 22.7, 23.6, 24 };
inline constexpr std::array<double, 18> stairs { 21.5, 18, 15.1, 11.5, 9, 6.1, 4.4, 3.1, 2.13, 1.36, 0.82, 0.42, 0.30, 0.22, 0.15, 0.10, 0.035, 0 };
inline constexpr std::array<std::array<double, 8>, 18> slopes { {
    { 13, 8.2, 6.3, 5.5, 5.5, 5.5, 5.5, 5.5 }, { 9, 7.5, 6, 5.1, 4.5, 4.5, 4.5, 4.5 }, { 7.8, 6.7, 5.6, 4.9, 4.4, 3.9, 3.9, 3.9 }, { 6.2, 5.4, 4.6, 4.0, 3.5, 3.2, 3.2, 3.2 },
    { 4.5, 3.8, 3.6, 3.2, 2.9, 2.7, 2.7, 2.7 }, { 3.7, 3.0, 2.8, 2.35, 2.2, 2.2, 2.2, 2.2 }, { 2.9, 2.3, 2.1, 1.9, 1.8, 1.7, 1.7, 1.7 }, { 2.4, 1.7, 1.5, 1.35, 1.3, 1.3, 1.3, 1.3 },
    { 1.95, 1.45, 1.3, 1.15, 1.1, 1.1, 1.1, 1.1 }, { 1.5, 1.2, 0.94, 0.86, 0.82, 0.82, 0.82, 0.82 }, { 0.72, 0.67, 0.64, 0.63, 0.62, 0.62, 0.62, 0.62 }, { 0.59, 0.53, 0.51, 0.50, 0.42, 0.42, 0.42, 0.42 },
    { 0.40, 0.33, 0.26, 0.24, 0.24, 0.22, 0.22, 0.22 }, { 0.27, 0.21, 0.20, 0.18, 0.17, 0.17, 0.17, 0.17 }, { 0.16, 0.15, 0.14, 0.12, 0.11, 0.11, 0.11, 0.11 }, { 0.12, 0.11, 0.10, 0.08, 0.08, 0.08, 0.08, 0.08 },
    { 0.09, 0.08, 0.07, 0.06, 0.06, 0.06, 0.06, 0.05 }, { 0.06, 0.05, 0.03, 0.02, 0.02, 0.02, 0.02, 0.02 } } };

using Levels = std::array<double, thirds>;
using Core = std::array<double, zones>;
using Pattern = std::array<float, steps>;

inline double phon (double sone) { return sone >= 1 ? 40 + 10 * std::log2 (sone) : std::max (3.0, 40 * std::pow (std::max (sone, 0.0), 0.35)); }

// From third-octave levels to loudness

inline Core core (const Levels& level, bool diffuse)
{
    std::array<double, 3> power {};
    for (size_t i = 0; i < 11; ++i)
    {
        size_t j = 0;
        while (j < 7 && level[i] > ranges[j] - lows[j][i]) ++j;
        power[i < 6 ? 0 : i < 9 ? 1 : 2] += std::pow (10, (level[i] + lows[j][i]) / 10);
    }
    Core out {};
    for (size_t i = 0; i < 20; ++i)
    {
        const double at = (i < 3 ? 10 * std::log10 (power[i] + 1e-30) : level[i + 8]) - ear[i] + (diffuse ? room[i] : 0);
        if (at > quietest[i]) out[i] = std::max (0.0, 0.0635 * std::pow (10, 0.025 * quietest[i]) * (std::pow (0.75 + 0.25 * std::pow (10, 0.1 * (at - fit[i] - quietest[i])), 0.25) - 1));
    }
    out[0] *= std::min (1.0, 0.4 + 0.32 * std::pow (out[0], 0.2));
    return out;
}

inline double total (const Core& c, Pattern* pattern = nullptr)
{
    double sum = 0, from = 0, now = 0;
    size_t j = 17;
    int at = 0;
    for (size_t i = 0; i < zones; ++i)
    {
        const size_t column = i == 0 ? 0 : std::min<size_t> (i - 1, 7);
        while (from < ends[i])
        {
            double to = ends[i], next = c[i], slope = 0;
            if (now > c[i])
            {
                slope = slopes[j][column];
                next = std::max (stairs[j], c[i]);
                to = from + (now - next) / slope;
                if (to > ends[i]) { to = ends[i]; next = now - (to - from) * slope; }
                sum += (to - from) * (now + next) / 2;
            }
            else
            {
                if (now < c[i]) for (j = 0; j < 17 && stairs[j] > c[i]; ) ++j;
                now = next;
                sum += next * (to - from);
            }
            if (pattern != nullptr)
                for (; at < steps && (at + 1) * 0.1 <= to + 1e-9; ++at) (*pattern)[(size_t) at] = (float) (now - ((at + 1) * 0.1 - from) * slope);
            while (j < 17 && next <= stairs[j]) ++j;
            if (to <= from && now <= next) break;
            from = to;
            now = next;
        }
    }
    return std::max (0.0, sum);
}

// Sound that changes with time

class Listener
{
public:
    static constexpr int inner = 24, most = 16;
    static constexpr double width = 1.1053, bend = 0.9757;

    void prepare (double r, int channels = 2)
    {
        rate = r;
        states.assign ((size_t) std::clamp (channels, 1, most), {});
        for (size_t b = 0; b < thirds; ++b)
        {
            const double hz = 1000 * std::pow (10, ((double) b - 16) / 10);
            const auto warp = [this] (double at) { return std::tan (std::numbers::pi * std::min (at, 0.49 * rate) / rate); };
            const double low = warp (hz / width), high = warp (hz * width);
            gain[b] = 1;
            for (size_t s = 0; s < 3; ++s)
            {
                const std::complex<double> p = s == 1 ? std::complex<double> { -1, 0 } : std::complex<double> { -0.5, bend };
                const auto middle = p * (high - low) / 2.0, turn = std::sqrt (middle * middle - low * high), root = s == 2 ? middle - turn : middle + turn, z = (1.0 + root) / (1.0 - root);
                poles[b][s] = { -2 * z.real(), std::norm (z) };
                gain[b] /= response (s, poles[b][s][0], poles[b][s][1], hz / rate);
            }
            smooth[b] = std::exp (-1 / (rate * 2 / (3 * std::min (hz, 1000.0))));
        }
        const double step = 1 / (2000.0 * inner), brief = 0.005, slow = 0.015, reach = 0.075, p = (reach + slow) / (reach * brief), q = 1 / (brief * reach);
        const double one = -p / 2 + std::sqrt (p * p / 4 - q), two = -p / 2 - std::sqrt (p * p / 4 - q), den = reach * (one - two), e1 = std::exp (one * step), e2 = std::exp (two * step);
        fade = { (e1 - e2) / den, ((reach * two + 1) * e1 - (reach * one + 1) * e2) / den, ((reach * one + 1) * e1 - (reach * two + 1) * e2) / den, (reach * one + 1) * (reach * two + 1) * (e1 - e2) / den, std::exp (-step / slow), std::exp (-step / reach) };
        short_ = std::exp (-step / 0.0035);
        long_ = std::exp (-step / 0.07);
        reset();
    }

    void reset()
    {
        for (auto& s : states) s = {};
        power = {};
        before = {};
        held = {};
        kept = {};
        due = 0;
        last = first = second = 0;
        ticks = 0;
    }

    void set (double pascalsAtFull, bool diffuseField) { scale = pascalsAtFull * pascalsAtFull; diffuse = diffuseField; }

    template <typename Sample, typename Take> void add (const Sample* const* sound, int channels, int count, Take&& take)
    {
        for (int i = 0; i < count; ++i)
        {
            for (size_t b = 0; b < thirds; ++b)
            {
                double sum = 0;
                for (int c = 0; c < std::min (channels, (int) states.size()); ++c)
                {
                    double x = sound[c][i];
                    for (size_t s = 0; s < 3; ++s)
                    {
                        auto& z = states[(size_t) c][b][s];
                        const double y = x + z[0];
                        z[0] = (s == 0 ? 2 : s == 1 ? 0 : -2) * x - poles[b][s][0] * y + z[1];
                        z[1] = (s == 1 ? -1 : 1) * x - poles[b][s][1] * y;
                        x = y;
                    }
                    sum += gain[b] * gain[b] * x * x;
                }
                for (auto& p : power[b]) sum = p += (1 - smooth[b]) * (sum - p);
            }
            if (--due > 0) continue;
            due += rate / 2000;
            if (tick()) take (heard());
        }
    }

    double heard() const { return 0.47 * outFirst + 0.53 * outSecond; }
    const Core& zonesNow() const { return shown; }

private:
    static double response (size_t s, double a1, double a2, double turns)
    {
        const double w = 2 * std::numbers::pi * turns, c = std::cos (w), si = std::sin (w), re = 1 + a1 * c + a2 * std::cos (2 * w), im = a1 * si + a2 * std::sin (2 * w);
        const double top = s == 0 ? 2 + 2 * c : s == 1 ? 2 * std::abs (si) : 2 - 2 * c;
        return top / std::sqrt (re * re + im * im);
    }

    bool tick()
    {
        Levels level;
        for (size_t b = 0; b < thirds; ++b) level[b] = 10 * std::log10 ((scale * power[b][2] + 1e-12) / 4e-10);
        const auto next = core (level, diffuse);
        for (size_t z = 0; z < zones; ++z)
        {
            double in = before[z], &out = held[z], &store = kept[z];
            const double step = (next[z] - in) / inner;
            for (int i = 0; i < inner; ++i, in += step)
            {
                double now = in, under = 0;
                if (in < out)
                {
                    if (out > store)
                    {
                        under = out * fade[0] - store * fade[1];
                        now = std::max (in, out * fade[2] - store * fade[3]);
                        under = std::min (under, now);
                    }
                    else under = now = std::max (in, out * fade[4]);
                }
                else under = std::abs (in - out) < 1e-5 && in <= store ? in : (store - in) * fade[5] + in;
                out = now;
                store = under;
                if (i == 0) shown[z] = now;
            }
        }
        before = next;
        const double sum = total (shown), rise = (sum - last) / inner;
        double in = last;
        for (int i = 0; i < inner; ++i, in += rise)
        {
            first = in + (first - in) * short_;
            second = in + (second - in) * long_;
            if (i == 0) { outFirst = first; outSecond = second; }
        }
        last = sum;
        return ticks++ % 4 == 1;
    }

    double rate = 48000, scale = 1, due = 0, last = 0, first = 0, second = 0, outFirst = 0, outSecond = 0, short_ = 0, long_ = 0;
    bool diffuse = false;
    int ticks = 0;
    std::array<double, 6> fade {};
    std::array<double, thirds> gain {}, smooth {};
    std::array<std::array<std::array<double, 2>, 3>, thirds> poles {};
    std::vector<std::array<std::array<std::array<double, 2>, 3>, thirds>> states;
    std::array<std::array<double, 3>, thirds> power {};
    Core before {}, held {}, kept {}, shown {};
};
}
