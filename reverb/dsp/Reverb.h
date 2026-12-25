#pragma once
#include "Drift.h"
#include "Early.h"
#include "Room.h"
#include "Engine.h"
#include "Sheet.h"
#include "Tank.h"
#include <array>
#include <cstddef>
#include <span>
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
    double trim = 1;
    bool gate = false, freeze = false, idle = false;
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
    void prepare (double rate, int place = 0);
    void reset();
    void set (const Settings&);
    void process (double* left, double* right, int count, float* tail = nullptr);
    double ducked() const { return duck; }
    static eq::Band shaped (eq::Band);

private:
    friend class Halls;
    int pace (int rest, const Room::Loud* all);
    void listen (const double* left, const double* right, int count, bool bands);
    void plan (bool now);
    void tones (bool now);
    void absorb (bool now);
    bool ready (Style) const;
    void rest();
    struct Extra { const double* left; const double* right; double own; };
    void block (double* left, double* right, int count, float* tail, const Extra* extra);
    std::array<double, chunk> level {}, heard {};
    bool leaving = false;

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

// One reverb for each pair of speakers around the listener. They run in step, hear some of each other and duck together

class Halls
{
public:
    struct Seat { Reverb* engine; double* left; double* right; float* tail; bool single, apart; };
    void prepare (double rate);
    void process (std::span<Seat>, int count, double share);

private:
    static constexpr size_t most = 16;
    double ease = 1, now = 0;
    bool fresh = true;
    std::array<std::array<std::array<double, chunk>, 2>, most> extra {};
};
}
