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
    double attack = 1, release = 1, share = 1;
    bool held = false;
    double extra = 0, extraAttack = 1, extraRelease = 1, fall = 0, hold = 0;
};

struct Settings
{
    double gain = 0, ceiling = 0, look = 0.2, attack = 36, release = 227;
    double linkFast = 0.75, linkSlow = 1;
    bool steady = false, automatic = false, truePeak = true, removed = false, unity = false;
    bool clip = false;
    int clipWhere = 0;
    double clipAt = 3, clipSoft = 0, clipEdge = 150;
    Style style {};
};

struct NamedStyle { const char* name; const char* purpose; Style style; };

inline constexpr std::array<NamedStyle, 7> styles {{
    { "Clear", "Lets go at once after each peak. Good on most music", {} },
    { "Punch", "Keeps drums forward, with a quick and a slow recovery", { 5.75, 3.39, 1, true, 0.76, 6.4, 15.8 } },
    { "Lively", "Reacts and recovers fast, for loud and rhythmic music", { 0.286, 0.507 } },
    { "Even", "Takes over a little later and recovers steadily", { 1.61, 1.665, 1, true } },
    { "Smooth", "Low distortion with a gentle recovery", { 1, 1, 1, false, 0, 1, 1, 20, 5 } },
    { "Glue", "Moves with the music and ties a mix together", { 1, 1, 1, false, 0, 1, 1, 60, 10 } },
    { "Gentle", "The cleanest and the quietest", { 1, 1, 1, false, 0, 1, 1, 150, 20 } } }};

class Limiter
{
public:
    static constexpr int channels = 2;
    static constexpr double bell = 4.1, usualCrest = 6, leastCrest = 2, mostCrest = 24;
    static void shape (std::vector<double>& to, int length, int repeats);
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
        Highest highest, whole, recent;
        std::vector<double> line, needs, raw, beside, earlier, held;
        double fast = 0, slow = 0, extra = 0, gain = 1;
        int quiet = 0;
    };

    void arrange();
    double smoothed (const Channel&) const;
    double tick (double* const* audio, const double* const* key, int count, int n);
    std::array<Channel, channels> channel;
    std::array<double, channels> lowest { 1, 1 };
    std::vector<double> kernel;
    Settings settings;
    double rate = 48000, up = 0, down = 0, quick = 0, extraUp = 0, extraDown = 0, crest = 0, tallest = 0, average = 0, level = 1, target = 1, glide = 0, ceiling = 1;
    int factor = 1, reach = 240, window = 0, taps = 0, hold = 0, wait = 0, head = 0, spot = 0, at = 0, repeat = 1, turn = 0;
};
}
