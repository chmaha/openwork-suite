#pragma once
#include "Bond.h"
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
struct Curve
{
    bool operator== (const Curve&) const = default;
    double base = 0, part = 0, power = 1, most = 1e9;
    double at (double x) const { return std::min (most, base + part * std::pow (x, power)); }
};

struct Style
{
    bool operator== (const Style&) const = default;
    double attack = 1, release = 1, share = 1;
    bool held = false;
    double extra = 0, extraAttack = 1, extraRelease = 1;
    enum class Draw { none, linear, decibels } draw = Draw::none;
    enum class Round { none, lines, beside } round = Round::none;
    double hold = 0, wait = 0, soft = 0;
    Curve ahead;
    double quick = 0, quickBack = 0, limit = 0;
    bool early = false;
    Curve up, down, extraUp, extraDown;
};

enum class Kind { compressor, limiter, high, clipper };

struct Settings
{
    bool operator== (const Settings&) const = default;
    double gain = 0, drive = 0, ceiling = 0, look = 0.2, attack = 36, release = 227;
    double linkFast = 0.75, linkSlow = 1;
    bool steady = false, automatic = false, truePeak = true, removed = false, unity = false;
    bool clip = false;
    int clipWhere = 0;
    double clipAt = 3, clipSoft = 0, clipEdge = 150, clipDrive = 0, clipMix = 1;
    bool clipApart = false;
    std::array<Kind, 4> order { Kind::compressor, Kind::limiter, Kind::high, Kind::clipper };
    bool limit = true;
    static constexpr int ranges = 5;
    double share = 0, focus = 0;
    bool apart = false;
    std::array<double, ranges - 1> edges { 120, 600, 2500, 8000 };
    int hear = -1;
    struct Body { bool operator== (const Body&) const = default; bool on = false, apart = false; int way = 0; double drive = 0, threshold = -12, ratio = 2, attack = 30, release = 200, mix = 1; } body;
    struct Highs { bool operator== (const Highs&) const = default; bool on = false, apart = false, relative = false; double threshold = -18, range = 6, hertz = 8000, mix = 1; } highs;
    Style style {};
};

struct NamedStyle { const char* name; const char* purpose; Style style; };

inline constexpr std::array<NamedStyle, 8> styles {{
    { "Clear", "Lets go at once after each peak. Good on most music", {} },
    { "Punch", "Keeps drums forward, with a quick and a slow recovery", { 2.299, 3.18, 0.6502, true, 0.5526, 4.74, 18.04 } },
    { "Lively", "Reacts and recovers fast, for loud and rhythmic music", { 0.286, 0.507 } },
    { "Even", "Takes over a little later and recovers steadily", { 1.61, 1.665, 1, true } },
    { "Bold", "Loud and forward, for rock and electronic music", { 1, 1, 1, false, 1.344, 1, 1, Style::Draw::linear, Style::Round::beside, 0, 0, 0, {}, 0, 0, 5.0 / 6, false, { 10, 0.18 }, { 95 }, { 40, 0.87 }, { 0, 6.5, 0.74, 460 } } },
    { "Full", "Loud with little change of tone. Good on most music", { 1, 1, 1, false, 1.45, 1, 1, Style::Draw::decibels, Style::Round::none, 0, 6.83, 0, {}, 0, 0, 0, true, { 0, 1.7, 0.57 }, { 225, 0.85 }, { 0, 10, 0.5, 160 }, { 100, 1.35 } } },
    { "Glue", "Ties a drum group or a mix together", { 1, 1, 1, false, 0.68, 1, 1, Style::Draw::decibels, Style::Round::lines, 1.9, 0, 14.3, { 0, 0.038, 1, 43 }, 0, 0, 0, false, { 3.5, 0.085 }, { 0, 0.105, 1.27 }, { 0, 8.7, 0.4, 80 }, { 13, 0.8 } } },
    { "Gentle", "The cleanest, for sound that must not seem limited", { 1, 1, 1, false, 0, 1, 1, Style::Draw::linear, Style::Round::none, 36.73, 0, 0.6287, { 40.31 }, 8.157, 15.39, 0, false, { 156.5 }, { 240, 2.15 } } } }};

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
    int latency (const Style& s) const { return (s.draw != Style::Draw::none ? far : brief) + Peaks::delay; }
    int longest() const { return far + Peaks::delay; }
    void process (double* const* audio, int count, int samples) { process (audio, nullptr, count, samples, [] (int, double) {}); }
    template <typename Watch> void process (double* const* audio, const double* const* key, int count, int samples, Watch&& watch)
    {
        for (int n = 0; n < samples; ++n) watch (n, tick (audio, key, count, n));
    }

    // Several limiters that share what they hear: measure each, share, then act

    void measure (const double* const* audio, const double* const* key, int count, int n);
    double act (double* const* audio, int count, int n, double pairing, double calmPairing);
    template <typename Get> static void share (const Crew& crew, Get&& get)
    {
        crew.share ([&] (size_t g) -> double& { return get (g).most; });
        crew.share ([&] (size_t g) -> double& { return get (g).calm; }, crew.calmAll, crew.calmPairs);
        crew.share ([&] (size_t g) -> double& { return get (g).power; }, crew.calmAll, crew.calmPairs);
    }

    // In silence only the slow averages go on

    bool settled (int count) const;
    void idle (int samples);

private:
    double tick (double* const* audio, const double* const* key, int count, int n)
    {
        measure (audio, key, count, n);
        return act (audio, count, n, 1, 1);
    }

    struct Channel
    {
        Peaks peaks;
        Highest highest, whole, recent, rests, sudden;
        Lines lines;
        Bell bell, ring;
        std::array<double, 32> last {};
        std::vector<double> line, needs, raw, beside, earlier, held;
        double fast = 0, slow = 0, extra = 0, brisk = 0, gain = 1;
        int quiet = 0;
    };

    void arrange();
    void drift()
    {
        average += (power - average) * crest;
        tallest = std::max (power, tallest + (power - tallest) * crest);
    }
    double smoothed (const Channel&) const;
    double drawn (Channel&, double recover, int from, int length);
    std::array<Channel, channels> channel;
    std::array<double, channels> peak {};
    double most = 0, calm = 0, power = 0;
    std::array<double, channels> lowest { 1, 1 };
    std::vector<double> kernel;
    Settings settings;
    double rate = 48000, up = 0, down = 0, brisk = 0, limit = 1, extraUp = 0, extraDown = 0, crest = 0, back = 227, tallest = 0, average = 0, level = 1, target = 1, glide = 0, ceiling = 1;
    int factor = 1, reach = 240, brief = 240, far = 240, late = 0, sharp = 0, flat = 0, still = 1, stretch = 1, lead = 0, sustain = 1, eased = 1, window = 0, taps = 0, hold = 0, wait = 0, head = 0, spot = 0, at = 0, repeat = 1, turn = 0;
};
}
