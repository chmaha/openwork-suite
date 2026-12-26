#pragma once
#include "Bond.h"
#include "Matched.h"
#include "Smooth.h"
#include "Steps.h"
#include <array>
#include <vector>

namespace openwork::gate
{
enum class Kind { gate, raise, duck };
enum class Target { stereo, mid, side, apart };

struct Style
{
    Kind kind = Kind::gate;
    bool linear = false, bright = false, average = false, careful = false, store = false;
    double lead = 0, gap = 0, start = 100, steeper = 85, held = 0.5, brief = 1, deeper = 0;
    double peak = 0.0019, fall = 0.002, wait = 0;
    double attack = 0.4343, base = 0.0155, release = 0.436, drag = 0.0425;
    double swell = 0.0005, swellMore = 3.2, swellBend = 1, lag = 0.23, lagLess = 0.001, mean = 0.026, past = 0.01, charge = 0.1, chargeMore = 0.57;
};

struct NamedStyle { const char* name; const char* purpose; Style style; };

inline constexpr std::array<NamedStyle, 6> styles { {
    { "Classic", "Opens at once and closes firmly. A good place to start.", { .lead = 7.9, .gap = 7, .fall = 0.001 } },
    { "Clean", "Fades out slowly and evenly, so tails stay natural.", { .linear = true, .lead = 4.1, .gap = 10, .start = 1.1, .steeper = 1e9, .held = 1, .brief = 0.4, .deeper = 0.3, .fall = 0.0029, .wait = 0.008, .attack = 0.62, .base = 0.142, .release = 0.13, .drag = 0.02 } },
    { "Vocal", "Hears breaths and consonants early, and opens without clicks.", { .linear = true, .bright = true, .careful = true, .lead = 0.4, .gap = 7, .held = 0, .wait = 0.028, .base = 0.015, .release = 0.26, .drag = 0.043 } },
    { "Guitar", "Stays open longer after loud notes, so they can ring out.", { .average = true, .peak = 0.0011, .attack = 0.277, .base = 0.0043, .release = 0.454, .drag = 0, .swell = 0.0002, .swellMore = 5.42, .swellBend = 1.185, .lag = 0.256, .lagLess = 0.0595, .mean = 0.026, .past = 0.0072 } },
    { "Upward", "Makes what is above the threshold louder, for more punch.", { .kind = Kind::raise, .linear = true, .store = true, .held = 1, .brief = 0.214, .peak = 0.00008, .attack = 0.724, .base = 0.207, .release = 1.677, .drag = 0, .charge = 0.0866, .chargeMore = 0.585 } },
    { "Ducking", "Turns down what is above the threshold. Made for a sidechain.", { .kind = Kind::duck, .fall = 0.007, .base = 0, .release = 0.26, .drag = 0.0287 } } } };

struct Settings
{
    double threshold = -30, ratio = 8, range = 100, knee = 0;
    double attack = 0.1, hold = 20, release = 150, look = 0;
    double lowCut = 10, highCut = 22000, side = 0, dry = -60, wet = 0;
    double second = 0, firstHears = 0, secondHears = 0, wetBalance = 0, dryBalance = 0;
    double lowShare = 1, highShare = 1, lowEdge = 200, highEdge = 4000;
    int oversample = 0;
    bool ahead = false, listen = false, removed = false, picks = false;
    Target target = Target::stereo;
    int style = 0;
};

double curve (const Settings&, double level, bool open);

class Gate
{
public:
    static constexpr double room = 10, pause = 12, longestHold = 500;
    void prepare (double rate);
    void set (const Settings&);
    void reset();
    int latency() const { return late / factor + Steps::delay[(size_t) stages]; }
    int latency (int oversample) const { const int n = std::clamp (oversample, 0, finest); return (behind (outer * (1 << n)) >> n) + Steps::delay[(size_t) n]; }
    static constexpr int finest = 2;
    struct Seen { double down = 0, level = -100, ear = 0; bool open = false; };
    Seen next (double* io, const double* key, int channels, bool forced = false);
    static Seen next (std::vector<Gate>&, double* const* io, const double* const* key, const int* channels, const Bond&, bool forced);
    void play (Bond::Part p) { role = p; }
    void judge (bool wanted);
    double fell() const { return lately; }

private:
    static constexpr double none = 1000;
    struct Channel
    {
        std::array<SvfState, 10> filter;
        std::array<SvfState, 2> part;
        Highest highest;
        std::vector<double> line, keys;
        double top = 0, power = 0, body = 0, mild = 0, trail = -140, slope = 0, crisp = 0, plain = 0, last = 0, long1 = 0, long2 = 0, first = 1, second = 1, kept = 1, loud = -140, roof = none;
        int waiting = 0;
        bool open = false;
    };
    void shape();
    int behind (double hz) const { return (int) std::round (((now.ahead ? room : 0) + (now.picks ? pause : 0)) * hz / 1000); }
    struct Heard { double level = -140, raw = -140, slope = 0, crisp = 0; };
    Heard level (Channel&, double key, bool forced);
    double change (Channel&, const Heard&);
    Seen step (double* io, const double* key, int channels, bool forced);
    void sense (const double* io, const double* key, int channels, bool forced, double pairing);
    Seen act (double* io, int channels);
    void split (const double* io, const double* key, int channels);
    static void take (Seen& all, const Seen& one);
    struct Hearing { std::array<double, 2> was {}, sound {}; std::array<Heard, 2> db; } hearing;
    double many[4][4] {}, lately = 0;
    Bond::Part role = Bond::Part::joins;
    void arrange();
    std::array<Channel, 2> channel;
    std::array<SvfCoefficients, 10> filters;
    std::array<SvfCoefficients, 2> parts;
    std::array<Steps, 4> steps;
    std::array<double, 2> share { 1, 1 };
    Settings now;
    double outer = 48000, rate = 48000, shapedFirst = 0, shapedLast = 0, shapedLow = 0, shapedHigh = 0;
    double fall = 0, rise = 0, mean = 0, up = 0, down = 0, drag = 0, ring = 0, quick = 0, grow = 0, charge = 0, swell = 0, lag = 0;
    std::array<double, 2> dry {}, wet { 1, 1 };
    double part (double level, double balance, int channel) const;
    bool lows = false, highs = false, held = false;
    int stages = 0, factor = 1, late = 0, early = 0, head = 0, window = 1, stay = 0, shown = -1;
};
}
