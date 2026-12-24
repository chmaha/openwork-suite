#pragma once
#include "Peaks.h"
#include "Smooth.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>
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
    bool steady = false, automatic = false, truePeak = true, removed = false, unity = false;
    bool clip = false;
    int clipWhere = 0;
    double clipAt = 3, clipSoft = 0, clipEdge = 150;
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

class Limiter
{
public:
    static constexpr int channels = 2;
    static constexpr double below = 0.966, usualCrest = 6, leastCrest = 2, mostCrest = 24;
    void prepare (double rate, int factor = 1);
    void reset();
    void set (const Settings&);
    double cut (int c) { return -20 * std::log10 (std::exchange (lowest[(size_t) c], 1.0)); }
    double gain (int c) const { return channel[(size_t) c].gain; }
    int latency() const { return reach + Peaks::delay; }
    void process (double* const* audio, int count, int samples) { process (audio, nullptr, count, samples, [] (int, double) {}); }
    template <typename Watch> void process (double* const* audio, const double* const* key, int count, int samples, Watch&& watch)
    {
        for (int n = 0; n < samples; ++n) watch (n, tick (audio, key, count, n));
    }

private:
    struct Channel
    {
        Peaks peaks;
        Highest highest, recent;
        std::array<Box, 3> smooth;
        std::vector<double> line, needs, beside, earlier;
        double fast = 0, slow = 0, gain = 1;
    };

    void arrange();
    double tick (double* const* audio, const double* const* key, int count, int n);
    std::array<Channel, channels> channel;
    std::array<double, channels> lowest { 1, 1 };
    Settings settings;
    double rate = 48000, up = 0, down = 0, quick = 0, crest = 0, tallest = 0, average = 0, level = 1, target = 1, glide = 0, ceiling = 1, top = 1;
    int factor = 1, reach = 240, window = 0, span = 0, head = 0, spot = 0, repeat = 1, turn = 0;
};
}
