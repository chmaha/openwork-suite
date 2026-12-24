#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace openwork::hearing
{
inline constexpr int thirds = 28, zones = 21, steps = 240;

// Tables of ISO 532-1:2017, annex A

struct Third { double gain; std::array<std::array<double, 2>, 3> pole; };
inline constexpr std::array<Third, thirds> filters { {
    { 4.30764e-11, { { { -6.70260e-4, 6.59453e-4 }, { -3.75071e-4, 3.61926e-4 }, { -3.06523e-4, 2.97634e-4 } } } },
    { 8.59340e-11, { { { -8.47258e-4, 8.30131e-4 }, { -4.76448e-4, 4.55616e-4 }, { -3.88773e-4, 3.74685e-4 } } } },
    { 1.71424e-10, { { { -1.07210e-3, 1.04496e-3 }, { -6.06567e-4, 5.73553e-4 }, { -4.94004e-4, 4.71677e-4 } } } },
    { 3.41944e-10, { { { -1.35836e-3, 1.31535e-3 }, { -7.74327e-4, 7.22007e-4 }, { -6.29154e-4, 5.93771e-4 } } } },
    { 6.82035e-10, { { { -1.72380e-3, 1.65564e-3 }, { -9.91780e-4, 9.08866e-4 }, { -8.03529e-4, 7.47455e-4 } } } },
    { 1.36026e-9, { { { -2.19188e-3, 2.08388e-3 }, { -1.27545e-3, 1.14406e-3 }, { -1.02976e-3, 9.40900e-4 } } } },
    { 2.71261e-9, { { { -2.79386e-3, 2.62274e-3 }, { -1.64828e-3, 1.44006e-3 }, { -1.32520e-3, 1.18438e-3 } } } },
    { 5.40870e-9, { { { -3.57182e-3, 3.30071e-3 }, { -2.14252e-3, 1.81258e-3 }, { -1.71397e-3, 1.49082e-3 } } } },
    { 1.07826e-8, { { { -4.58305e-3, 4.15355e-3 }, { -2.80413e-3, 2.28135e-3 }, { -2.23006e-3, 1.87646e-3 } } } },
    { 2.14910e-8, { { { -5.90655e-3, 5.22622e-3 }, { -3.69947e-3, 2.87118e-3 }, { -2.92205e-3, 2.36178e-3 } } } },
    { 4.28228e-8, { { { -7.65243e-3, 6.57493e-3 }, { -4.92540e-3, 3.61318e-3 }, { -3.86007e-3, 2.97240e-3 } } } },
    { 8.54316e-8, { { { -1.00023e-2, 8.29610e-3 }, { -6.63788e-3, 4.55999e-3 }, { -5.15982e-3, 3.75306e-3 } } } },
    { 1.70009e-7, { { { -1.31230e-2, 1.04220e-2 }, { -9.02274e-3, 5.73132e-3 }, { -6.94543e-3, 4.71734e-3 } } } },
    { 3.38215e-7, { { { -1.73693e-2, 1.30947e-2 }, { -1.24176e-2, 7.20526e-3 }, { -9.46002e-3, 5.93145e-3 } } } },
    { 6.71990e-7, { { { -2.31934e-2, 1.64308e-2 }, { -1.73009e-2, 9.04761e-3 }, { -1.30358e-2, 7.44926e-3 } } } },
    { 1.33531e-6, { { { -3.13292e-2, 2.06370e-2 }, { -2.44342e-2, 1.13731e-2 }, { -1.82108e-2, 9.36778e-3 } } } },
    { 2.65172e-6, { { { -4.28261e-2, 2.59325e-2 }, { -3.49619e-2, 1.43046e-2 }, { -2.57855e-2, 1.17912e-2 } } } },
    { 5.25477e-6, { { { -5.91733e-2, 3.25054e-2 }, { -5.06072e-2, 1.79513e-2 }, { -3.69401e-2, 1.48094e-2 } } } },
    { 1.03780e-5, { { { -8.26348e-2, 4.05894e-2 }, { -7.40348e-2, 2.24476e-2 }, { -5.34977e-2, 1.85371e-2 } } } },
    { 2.04870e-5, { { { -1.17018e-1, 5.08116e-2 }, { -1.09516e-1, 2.81387e-2 }, { -7.85097e-2, 2.32872e-2 } } } },
    { 4.05198e-5, { { { -1.67714e-1, 6.37872e-2 }, { -1.63378e-1, 3.53729e-2 }, { -1.16419e-1, 2.93723e-2 } } } },
    { 7.97914e-5, { { { -2.42528e-1, 7.98576e-2 }, { -2.45161e-1, 4.43370e-2 }, { -1.73972e-1, 3.70015e-2 } } } },
    { 1.56511e-4, { { { -3.53142e-1, 9.96330e-2 }, { -3.69163e-1, 5.53535e-2 }, { -2.61399e-1, 4.65428e-2 } } } },
    { 3.04954e-4, { { { -5.16316e-1, 1.24177e-1 }, { -5.55473e-1, 6.89403e-2 }, { -3.93998e-1, 5.86715e-2 } } } },
    { 5.99157e-4, { { { -7.56635e-1, 1.55023e-1 }, { -8.34281e-1, 8.58123e-2 }, { -5.94547e-1, 7.43960e-2 } } } },
    { 1.16544e-3, { { { -1.10165, 1.91713e-1 }, { -1.23939, 1.05243e-1 }, { -8.91666e-1, 9.40354e-2 } } } },
    { 2.27488e-3, { { { -1.58477, 2.39049e-1 }, { -1.80505, 1.28794e-1 }, { -1.32500, 1.21333e-1 } } } },
    { 3.91006e-3, { { { -2.50630, 1.42308e-1 }, { -2.19464, 2.76470e-1 }, { -1.90231, 1.47304e-1 } } } } } };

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
    static constexpr int inner = 24;

    void prepare (double r)
    {
        rate = r;
        const double k = 48000 / rate;
        for (size_t b = 0; b < thirds; ++b)
        {
            const double hz = 1000 * std::pow (10, ((double) b - 16) / 10);
            double wanted = filters[b].gain, got = 1;
            for (size_t s = 0; s < 3; ++s)
            {
                const double a1 = -2 - filters[b].pole[s][0], a2 = 1 - filters[b].pole[s][1], size = std::sqrt (a2), turn = std::acos (std::clamp (-a1 / (2 * size), -1.0, 1.0));
                poles[b][s] = { -2 * std::pow (size, k) * std::cos (turn * k), std::pow (a2, k) };
                wanted *= response (s, a1, a2, hz / 48000);
                got *= response (s, poles[b][s][0], poles[b][s][1], hz / rate);
            }
            gain[b] = wanted / got;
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
        states = {};
        power = {};
        before = {};
        held = {};
        kept = {};
        due = 0;
        last = first = second = 0;
        ticks = 0;
    }

    void set (double pascalsAtFull, bool diffuseField) { scale = pascalsAtFull * pascalsAtFull; diffuse = diffuseField; }

    template <typename Take> void add (const float* const* sound, int channels, int count, Take&& take)
    {
        for (int i = 0; i < count; ++i)
        {
            for (size_t b = 0; b < thirds; ++b)
            {
                double sum = 0;
                for (int c = 0; c < std::min (channels, 2); ++c)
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
            if (tick() && take (heard())) {}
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
    std::array<std::array<std::array<std::array<double, 2>, 3>, thirds>, 2> states {};
    std::array<std::array<double, 3>, thirds> power {};
    Core before {}, held {}, kept {}, shown {};
};
}
