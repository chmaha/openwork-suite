#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

namespace openwork::limiter
{
struct Style
{
    double fall, share, hold;
};

struct Settings
{
    double gain = 0, ceiling = 0, look = 0.2, attack = 275, release = 400;
    double linkFast = 0.75, linkSlow = 1;
    bool truePeak = true, removed = false, unity = false;
    Style style { 2, 1, 0 };
};

struct NamedStyle { const char* name; const char* purpose; Style style; };

inline constexpr std::array<NamedStyle, 6> styles {{
    { "Clear", "Lets go at once after each peak. Good on most music", { 0.3, 0.8, 0 } },
    { "Loud", "The loudest and the most distorted", { 0, 0.1, 0 } },
    { "Punch", "Keeps drums forward and leaves little pumping", { 1, 0.3, 0 } },
    { "Smooth", "Low distortion with a gentle recovery", { 20, 1, 5 } },
    { "Glue", "Moves with the music and ties a mix together", { 60, 1, 10 } },
    { "Gentle", "The cleanest and the quietest", { 150, 1, 20 } } }};

class Peaks
{
public:
    static constexpr int phases = 8, taps = 96, delay = taps / 2;
    Peaks();
    void reset() { past.fill (0); head = 0; last = {}; }
    double next (double x);

private:
    std::array<std::array<float, phases>, taps> filter {};
    std::array<float, 2 * taps> past {};
    std::array<double, 2> last {};
    int head = 0;
};

class Highest
{
public:
    void prepare (int most);
    void reset();
    double next (double x, int window);

private:
    std::vector<double> value;
    std::vector<long long> when;
    size_t mask = 0;
    long long first = 0, last = 0, now = 0;
};

class Box
{
public:
    void prepare (int most) { line.assign ((size_t) most + 1, 1); reset (1, 1); }
    void reset (int length, double value);
    double next (double x);

private:
    std::vector<double> line;
    int length = 1, head = 0;
    long long sum = 0;
};

class Limiter
{
public:
    static constexpr int channels = 2;
    void prepare (double rate);
    void reset();
    void set (const Settings&);
    int latency() const { return reach + Peaks::delay; }
    void process (double* const* audio, int count, int samples) { process (audio, count, samples, [] (int, double) {}); }
    template <typename Watch> void process (double* const* audio, int count, int samples, Watch&& watch)
    {
        for (int n = 0; n < samples; ++n) watch (n, tick (audio, count, n));
    }

private:
    struct Channel
    {
        Peaks peaks;
        Highest highest;
        std::array<Box, 3> smooth;
        std::vector<double> line, needs;
        double fast = 0, slow = 0, gain = 1;
    };

    void arrange();
    double tick (double* const* audio, int count, int n);
    std::array<Channel, channels> channel;
    Settings settings;
    double rate = 48000, up = 0, down = 0, quick = 0, level = 1, target = 1, glide = 0, ceiling = 1, top = 1;
    int reach = 240, window = 0, span = 0, head = 0, spot = 0;
};
}
