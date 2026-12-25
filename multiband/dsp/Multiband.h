#pragma once
#include "Blend.h"
#include "Bond.h"
#include "Shape.h"
#include "Slices.h"
#include <array>
#include <cstddef>
#include <vector>

namespace openwork::multiband
{
inline constexpr int bands = 6;
inline constexpr double lowest = 20, highest = 20000;
enum class Phase { dynamic, minimum, linear };
enum class Place { stereo, mid, side, apart };
inline constexpr double deepest = 90;

struct Band
{
    bool used = false, on = true, solo = false, mute = false;
    double low = 200, high = 2000;
    int lowSlope = 4, highSlope = 4;
    double level = 0, threshold = -24, range = -9, ratio = 3, knee = 12, attack = 12, release = 120, look = 0, link = 1, balance = 0, only = 1;
    bool expand = false, external = false, ranged = false, hear = false;
    double sideLow = 200, sideHigh = 2000;
    Place place = Place::stereo;

    bool active() const { return used && on; }
    bool fromBottom() const { return low <= lowest * 1.02; }
    bool toTop() const { return high >= highest * 0.995; }
    bool operator== (const Band&) const = default;
};

struct Settings
{
    std::array<Band, bands> band;
    Phase phase = Phase::dynamic;
    double mix = 1;
};

bool below (const Band&);
double amount (const Band&, double level);
double change (const Band&, double level);
std::complex<double> weight (const Band&, double hz, double rate, Phase);
double shape (const Band&, double db, double hz, double rate, Phase);
double response (const Settings&, const std::array<double, bands>& gain, double hz, double rate);

class Follower
{
public:
    void reset() { peak = value = 0; }

    double next (double wanted, bool below, double hold, double attack, double release)
    {
        peak = (below ? wanted < peak : wanted > peak) ? wanted : wanted + (peak - wanted) * hold;
        return value = peak + (value - peak) * ((below ? peak < value : peak > value) ? attack : release);
    }

private:
    double peak = 0, value = 0;
};

struct Ease
{
    double first = 0, value = 0;
    void jump (double v) { first = value = v; }
    double next (double goal, double step)
    {
        first += step * (goal - first);
        return value += step * (first - value);
    }
};

class Multiband
{
public:
    struct Seen { std::array<double, bands> level {}, moved {}; };
    static constexpr std::array<double, 4> rooms { 0, 1, 5, 20 };
    void prepare (double rate);
    void set (const Settings&);
    void reset();
    int latency() const { return delays[(size_t) spot] + (now.phase == Phase::linear ? slices.latency() : 0); }
    void next (double* io, const double* side, int channels, Seen&);
    static void next (std::vector<Multiband>&, double* const* io, const double* const* side, const int* channels, const Bond&, Seen&);
    void play (Bond::Part p) { role = p; }
    double fell() const { return -lately; }

private:
    using Pair = std::array<double, 2>;
    struct Layout
    {
        Phase phase = Phase::dynamic;
        std::array<int, bands> kind {};
        std::array<int, 2 * bands> twin {};
        bool operator== (const Layout&) const = default;
    };
    struct Path
    {
        Layout layout;
        std::array<Shaper, bands> shapers;
        std::array<Blend, bands> blends;
        std::array<std::array<Cell, 32>, bands> split;
        std::array<int, bands> splits {};
        std::array<Cell, 32> main;
        int mains = 0;
    };
    void sense (const double* io, const double* side, int channels, Seen&, double pairing);
    void act (double* io, int channels, Seen&);
    std::array<Pair, bands> wishes {};
    std::array<double, bands> aways {};
    bool step = false, anySolo = false, anyHear = false;
    double lately = 0;
    Bond::Part role = Bond::Part::joins;
    static constexpr int busy = 256, placing = 512;
    static int kindOf (const Band&);
    static bool blended (int kind);
    Layout layoutOf (const Settings&) const;
    double corner (double hz) const;
    void build (Path&, bool clear);
    void keyFilters (bool clear);
    Pair run (Path&, const Pair& in, const std::array<Pair, bands>& gain, bool aim, std::array<Pair, bands>& parts);
    void soloFilters();

    Settings now;
    double rate = 48000;
    std::array<int, 4> delays {};
    int spot = 0, before = 0, head = 0, mask = 0, count = 0, waiting = 0;
    double taps = 1, tapStep = 0, blend = 1, blendStep = 0, glideStep = 0, levelStep = 0, quick = 0, hold = 0, holdBelow = 0;
    Ease mix, solo, hear;
    int heard = 0;
    bool gliding = false;
    std::array<double, 2 * bands> glide {}, sideGlide {};
    std::array<Pair, bands> gain {};
    std::array<bool, bands> awake {};
    std::array<Ease, bands> level, open, soloed, lean, aside;
    std::array<double, bands> attack {}, release {};
    std::array<std::array<Follower, 2>, bands> followers;
    std::array<Path, 2> paths;
    int current = 0;
    Slices slices;
    std::array<std::vector<Pair>, bands> keys;
    std::vector<Pair> line;
    std::array<std::array<Cell, 8>, bands> keyCells, soloCells;
    std::array<int, bands> keyCount {}, soloCount {}, keyKind {}, keyLate {};
};
}
