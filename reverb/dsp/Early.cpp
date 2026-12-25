#include "Early.h"
#include "Random.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace openwork::reverb
{
namespace
{
constexpr double pi = std::numbers::pi, soundSpeed = 343, spanMs = 92;
using Point = std::array<double, 3>;
constexpr Point room { 13.3, 22.1, 9.2 };
constexpr std::array<Point, 2> sources { { { 4.7, 4.2, 1.7 }, { 8.9, 4.4, 1.75 } } }, ears { { { 6.1, 13.6, 1.8 }, { 7.6, 13.8, 1.75 } } };
constexpr int kept = 30, reach = 128;

struct Image { double metres; int bounces; };

double mirrored (double length, double x, int n) { return n * length + (n % 2 == 0 ? x : length - x); }

std::vector<Image> images (size_t from, size_t to, const Point& scale)
{
    std::vector<Image> all;
    double direct = 0;
    for (size_t a = 0; a < 3; ++a) direct += std::pow (scale[a] * (sources[from][a] - ears[to][a]), 2);
    direct = std::sqrt (direct);
    for (int x = -4; x <= 4; ++x)
        for (int y = -3; y <= 3; ++y)
            for (int z = -5; z <= 5; ++z)
            {
                const int bounces = std::abs (x) + std::abs (y) + std::abs (z);
                if (bounces == 0) continue;
                const double far = std::hypot (scale[0] * (mirrored (room[0], sources[from][0], x) - ears[to][0]), scale[1] * (mirrored (room[1], sources[from][1], y) - ears[to][1]), scale[2] * (mirrored (room[2], sources[from][2], z) - ears[to][2])) - direct;
                if (far / soundSpeed * 1000 < spanMs - 12) all.push_back ({ far, bounces });
            }
    std::sort (all.begin(), all.end(), [] (const Image& a, const Image& b) { return a.metres < b.metres; });
    if ((int) all.size() > kept)
    {
        std::vector<Image> some;
        for (int i = 0; i < kept; ++i) some.push_back (all[(size_t) (std::pow (i / (kept - 1.0), 1.4) * (double) (all.size() - 1))]);
        all = some;
    }
    return all;
}
}

void Early::prepare (double r, int place)
{
    rate = r;
    Point scale { 1, 1, 1 };
    if (Random random { (uint64_t) place * 7919 }; place > 0) for (auto& v : scale) v = 0.92 + 0.16 * random.uniform();
    slow = (float) (1 - std::exp (-2 * pi * 8000 / rate));
    for (size_t t = 0; t < groups; ++t)
    {
        times[t] = spanMs * (t + 0.5) / groups / 1000;
        pole[t] = (float) std::exp (-2 * pi * std::min (16000 * std::pow (0.8, (double) t), 0.45 * rate) / rate);
    }
    constexpr int tones = 40, tries = 400;
    for (size_t from = 0; from < 2; ++from)
        for (size_t to = 0; to < 2; ++to)
        {
            Random random { 9176 + 2 * from + to + 100003 * (uint64_t) place };
            auto& path = paths[from][to];
            for (auto& g : path) g.clear();
            struct Part { double seconds, gain; };
            std::vector<std::vector<Part>> bursts;
            const auto list = images (from, to, scale);
            for (const auto& image : list)
            {
                const int count = std::max (4 + 3 * std::min (image.bounces, 3), 26 - 2 * (int) bursts.size());
                const double wide = 0.007 + 0.002 * std::min (image.bounces, 4), level = 22 / (22 + image.metres) * std::pow (0.93, image.bounces);
                std::vector<Part> burst;
                double energy = 0;
                for (int e = 0; e < count; ++e)
                {
                    const double u = (e + random.uniform()) / count, gain = (1 - std::exp (-14 * u)) * std::exp (-2.2 * u) * (0.75 + 0.5 * random.uniform());
                    burst.push_back ({ image.metres / soundSpeed + wide * u, gain * random.sign() });
                    energy += gain * gain;
                }
                for (auto& p : burst) p.gain *= level / std::sqrt (energy);
                bursts.push_back (burst);
            }
            std::vector<std::array<std::complex<double>, tones>> heard (bursts.size());
            for (size_t b = 0; b < bursts.size(); ++b)
                for (int t = 0; t < tones; ++t)
                    for (const auto& p : bursts[b]) heard[b][(size_t) t] += p.gain * std::polar (1.0, -2 * pi * 60 * std::pow (2, 6.0 * t / (tones - 1)) * p.seconds);
            std::vector<float> best, signs (bursts.size());
            double least = 1e30;
            for (int k = 0; k < tries; ++k)
            {
                std::array<std::complex<double>, tones> sum {};
                for (size_t b = 0; b < bursts.size(); ++b)
                {
                    signs[b] = random.sign();
                    for (size_t t = 0; t < tones; ++t) sum[t] += (double) signs[b] * heard[b][t];
                }
                double cost = 0, mean = 0;
                std::array<double, tones - 3> band;
                for (size_t t = 0; t + 3 < tones; ++t)
                {
                    band[t] = 10 * std::log10 ((std::norm (sum[t]) + std::norm (sum[t + 1]) + std::norm (sum[t + 2]) + std::norm (sum[t + 3])) / 4 + 1e-9);
                    mean += band[t] / (double) band.size();
                }
                for (double v : band) cost += (v - mean) * (v - mean);
                if (cost < least) { least = cost; best = signs; }
            }
            double energy = 0;
            for (const auto& b : bursts)
                for (const auto& p : b) energy += p.gain * p.gain;
            for (size_t b = 0; b < bursts.size(); ++b)
                for (const auto& p : bursts[b])
                    path[(size_t) std::clamp ((int) (p.seconds * 1000 / spanMs * groups), 0, groups - 1)].push_back ({ (int) std::lround (p.seconds * rate), (float) (p.gain * best[b] / std::sqrt (energy)) });
        }
    int size = 256;
    while (size < (int) (0.12 * rate) + 2 * reach) size *= 2;
    mask = size - 1;
    for (auto& p : past) p.assign ((size_t) (size + reach), 0);
    reset();
}

void Early::reset()
{
    for (auto& p : past) std::fill (p.begin(), p.end(), 0.0f);
    dull = {};
    low = {};
    at = 0;
}

void Early::aim (const Gains& g, double bright, bool jump)
{
    airGoal = (float) bright;
    if (jump) air = airGoal;
    for (size_t s = 0; s < 2; ++s)
        for (size_t t = 0; t < groups; ++t)
        {
            goal[s][t] = (float) g[s][t];
            if (jump) now[s][t] = goal[s][t];
        }
}

OPENWORK_WIDE void Early::process (const float* left, const float* right, float* outLeft, float* outRight, int count)
{
    const std::array<const float*, 2> in { left, right };
    const std::array<float*, 2> dest { outLeft, outRight };
    for (size_t c = 0; c < 2; ++c)
        for (int n = 0; n < count; ++n)
        {
            const int k = (at + n) & mask;
            past[c][(size_t) k] = in[c][n];
            if (k < reach) past[c][(size_t) (k + mask + 1)] = in[c][n];
        }
    std::array<std::array<float, groups>, 2> move;
    for (size_t s = 0; s < 2; ++s)
        for (size_t t = 0; t < groups; ++t) move[s][t] = (goal[s][t] - now[s][t]) * 0.12f / 32;
    for (size_t to = 0; to < 2; ++to)
    {
        std::fill_n (dest[to], count, 0.0f);
        for (size_t t = 0; t < groups; ++t)
        {
            alignas (32) std::array<float, 32> total {};
            for (size_t from = 0; from < 2; ++from)
            {
                const size_t side = from == to ? 0 : 1;
                if (now[side][t] == 0 && goal[side][t] == 0) continue;
                alignas (32) std::array<float, 32> sum;
                const auto& path = paths[from][to][t];
                for (size_t part = 0; part < 32; part += 16)
                {
                    std::array<float, 16> s {};
                    for (const auto& e : path)
                    {
                        const float* x = past[from].data() + ((at - e.delay) & mask) + part;
                        for (size_t n = 0; n < 16; ++n) s[n] += e.gain * x[n];
                    }
                    std::copy_n (s.data(), 16, sum.data() + part);
                }
                for (int n = 0; n < count; ++n) total[(size_t) n] += (now[side][t] + move[side][t] * (float) (n + 1)) * sum[(size_t) n];
            }
            float y = dull[to][t];
            const float p = pole[t];
            for (int n = 0; n < count; ++n)
            {
                y = total[(size_t) n] + p * (y - total[(size_t) n]);
                dest[to][n] += y;
            }
            dull[to][t] = y;
        }
        float hold = low[to];
        const float open = (airGoal - air) * 0.12f / 32;
        for (int n = 0; n < count; ++n)
        {
            hold += slow * (dest[to][n] - hold);
            dest[to][n] = hold + (air + open * (float) (n + 1)) * (dest[to][n] - hold);
        }
        low[to] = hold;
    }
    air += (airGoal - air) * 0.12f / 32 * (float) count;
    for (size_t s = 0; s < 2; ++s)
        for (size_t t = 0; t < groups; ++t) now[s][t] += move[s][t] * (float) count;
    at = (at + count) & mask;
}
}
