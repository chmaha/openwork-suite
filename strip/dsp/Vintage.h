#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace openwork::strip
{
// A low cut and a high cut whose resonance gives way when it gets loud

class Vintage
{
public:
    struct Settings { bool low = false, high = false; double lowHertz = 60, highHertz = 18000, q = 0.7071; bool operator== (const Settings&) const = default; };
    void prepare (double sampleRate) { rate = sampleRate; pace = 1 - std::exp (-1 / (0.005 * rate)); set (now, true); reset(); }
    void set (const Settings& s, bool force = false)
    {
        if (s == now && ! force) return;
        now = s;
        const auto warp = [this] (double hz) { return std::tan (std::numbers::pi * std::min (0.47, hz / rate)); };
        aim = { warp (s.lowHertz), warp (s.highHertz), 1 / s.q, s.low ? 1.0 : 0.0, s.high ? 1.0 : 0.0 };
    }
    void reset() { state = {}; glide = aim; }
    bool rests() const { return ! now.low && ! now.high && glide[3] < 1e-5 && glide[4] < 1e-5; }

    void process (double* const* audio, int channels, int count)
    {
        for (int n = 0; n < count; ++n)
        {
            for (size_t i = 0; i < aim.size(); ++i) glide[i] += pace * (aim[i] - glide[i]);
            const double give = std::max (0.0, 1.4142 - glide[2]) * 2;
            for (int c = 0; c < channels; ++c)
            {
                double x = audio[c][n];
                for (size_t f = 0; f < 2; ++f)
                {
                    auto& s = state[(size_t) c][f];
                    const double g = glide[f], k = glide[2] + give * std::min (16.0, s.ring * s.ring * (s.ring > 0 ? 1.4 : 0.6));
                    const double a = 1 / (1 + g * (g + k)), v3 = x - s.s2, v1 = a * (s.s1 + g * v3), v2 = s.s2 + g * v1;
                    s.s1 = 2 * v1 - s.s1;
                    s.s2 = 2 * v2 - s.s2;
                    s.ring = v1;
                    x += glide[3 + f] * ((f == 0 ? x - k * v1 - v2 : v2) - x);
                }
                audio[c][n] = x;
            }
        }
    }

private:
    struct State { double s1 = 0, s2 = 0, ring = 0; };
    Settings now;
    std::array<std::array<State, 2>, 2> state {};
    std::array<double, 5> aim { 0.004, 1, 1.4142, 0, 0 }, glide = aim;
    double rate = 48000, pace = 0.01;
};
}
