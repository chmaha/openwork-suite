#pragma once
#include "Lines.h"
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
    double extra = 0, extraAttack = 1, extraRelease = 1;
    enum class Draw { none, linear, decibels } draw = Draw::none;
    bool rounded = false;
    double hold = 0, wait = 0, soft = 0, ahead = 0, quick = 0, quickBack = 0, limit = 0;
};

struct Settings
{
    double gain = 0, drive = 0, ceiling = 0, look = 0.2, attack = 36, release = 227;
    double linkFast = 0.75, linkSlow = 1;
    bool steady = false, automatic = false, truePeak = true, removed = false, unity = false;
    bool clip = false;
    int clipWhere = 0;
    double clipAt = 3, clipSoft = 0, clipEdge = 150;
    Style style {};
};

struct NamedStyle { const char* name; const char* purpose; Style style; };

inline constexpr std::array<NamedStyle, 8> styles {{
    { "Clear", "Lets go at once after each peak. Good on most music", {} },
    { "Punch", "Keeps drums forward, with a quick and a slow recovery", { 2.299, 3.18, 0.6502, true, 0.5526, 4.74, 18.04 } },
    { "Lively", "Reacts and recovers fast, for loud and rhythmic music", { 0.286, 0.507 } },
    { "Even", "Takes over a little later and recovers steadily", { 1.61, 1.665, 1, true } },
    { "Bold", "Loud and forward, for rock and electronic music", { 1.61, 0.419, 1, false, 1.344, 264.2, 353.8, Style::Draw::linear, false, 0, 0, 0, 0, 0, 0, 5.0 / 6 } },
    { "Full", "Loud with little change of tone. Good on most music", { 1.109, 1.806, 1, false, 0.8541, 160.9, 428.7, Style::Draw::decibels, false, 0, 6.83 } },
    { "Glue", "Ties a drum group or a mix together", { 0.6101, 0.4553, 1, false, 0.8156, 80.75, 182.6, Style::Draw::decibels, true, 1.9, 0, 14.3, 9.37 } },
    { "Gentle", "The cleanest, for sound that must not seem limited", { 4.348, 3.264, 1, false, 0, 1, 1, Style::Draw::linear, true, 36.73, 0, 0.6287, 40.31, 8.157, 15.39 } } }};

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
    int longest() const { return far + Peaks::delay; }
    void process (double* const* audio, int count, int samples) { process (audio, nullptr, count, samples, [] (int, double) {}); }
    template <typename Watch> void process (double* const* audio, const double* const* key, int count, int samples, Watch&& watch)
    {
        for (int n = 0; n < samples; ++n) watch (n, tick (audio, key, count, n));
    }

private:
    struct Channel
    {
        Peaks peaks;
        Highest highest, whole, recent, rests, sudden;
        Lines lines;
        Bell bell, ring;
        std::vector<double> line, needs, raw, beside, earlier, held;
        double fast = 0, slow = 0, extra = 0, brisk = 0, gain = 1;
        int quiet = 0;
    };

    void arrange();
    double smoothed (const Channel&) const;
    double drawn (Channel&, double recover);
    double tick (double* const* audio, const double* const* key, int count, int n);
    std::array<Channel, channels> channel;
    std::array<double, channels> lowest { 1, 1 };
    std::vector<double> kernel;
    Settings settings;
    double rate = 48000, up = 0, down = 0, brisk = 0, limit = 1, extraUp = 0, extraDown = 0, crest = 0, tallest = 0, average = 0, level = 1, target = 1, glide = 0, ceiling = 1;
    int factor = 1, reach = 240, brief = 240, far = 240, late = 0, sharp = 0, window = 0, taps = 0, hold = 0, wait = 0, head = 0, spot = 0, at = 0, repeat = 1, turn = 0;
};
}
