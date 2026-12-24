#pragma once
#include "Drift.h"
#include "Early.h"
#include "Room.h"
#include "Engine.h"
#include "Sheet.h"
#include "Tank.h"
#include <array>
#include <cstddef>
#include <vector>

namespace openwork::reverb
{
inline constexpr int bands = 6;
inline constexpr double shortest = 0.05, longestDecay = 60;

enum class Style { clean, vintage, plate };
inline constexpr size_t styles = 3;

struct Settings
{
    Style style = Style::clean;
    double decay = 2.5, distance = 0.5, build = 0, predelay = 0, brightness = 0, body = 0, movement = 0.3, width = 0.7;
    double ducking = 0, hold = 250, mix = 0.3, wet = 0, dry = 0, feed = 0, lean = 0, centre = 0, pace = 1, focus = 0;
    bool gate = false, freeze = false;
    std::array<eq::Band, bands> times, tones;
    bool operator== (const Settings&) const = default;
};

class Shape
{
public:
    void set (const Settings&, double rate);
    double seconds (double hz) const;
    int narrow (std::array<Narrow, sharpest>&) const;

private:
    Style style = Style::clean;
    double decay = 2.5, bright = 0, rate = 48000;
    int count = 0;
    std::array<eq::Design, bands> designs;
    std::array<Narrow, bands> points;
};

class Reverb
{
public:
    void prepare (double rate);
    void reset();
    void set (const Settings&);
    void process (double* left, double* right, int count, float* tail = nullptr);
    double ducked() const { return duck; }
    static eq::Band shaped (eq::Band);

private:
    void plan (bool now);
    void tones (bool now);
    void absorb (bool now);
    bool ready (Style) const;
    void rest();
    void block (double* left, double* right, int count, float* tail);

    Settings settings, active;
    double rate = 48000, middle = 2.5;
    bool stale = false, fresh = true;
    Shape shape;
    Decay decay;
    std::array<Tank, 2> tanks;
    Drift drift;
    Sheet sheet;
    struct Part { double feed = 0, gain = 0; bool running = false; size_t wiped = (size_t) lines; };
    std::array<Part, styles> parts;
    Style playing = Style::clean;
    Early early;
    eq::Engine tone;
    std::array<std::vector<double>, 2> line;
    int mask = 0, at = 0, countdown = 0, delay = 0, nextDelay = 0;
    double fade = 1, held = -120, brief = 0, duck = 0, shut = 0, open = 0;
    std::array<double, 2> power {};
    double dryNow = 1, wetNow = 0, sideNow = 1, matchNow = 1, matchGoal = 1, bodyNow = 0, centred = 0, centreNow = 100;
    std::array<double, 2> feedNow { 1, 1 };
    std::array<SvfState, 2> bass;
    Room room;
    double feed (int side) const;
};
}
