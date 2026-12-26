#pragma once
#include "Rooms.h"
#include "Section.h"

namespace openwork::monitor
{
enum System { studio, lab, classroom, hall, crossfeed, cube, phone, laptop, television, kitchen, car, club, mono, sides, bass, fast, quiet, systems };

struct Kit
{
    enum class Group { room, head, speaker, check } group;
    std::vector<Spot> spots, faulty;
    bool one = false;
    double monoBelow = 0, clips = 0, feed = 0, hz = 700, width = 1, echo = 0, change = 0;
    static const Kit& of (int system);
    static bool isRoom (int system) { return system <= hall; }
    static bool isSpeaker (int system) { return system >= cube && system <= club; }
    static bool isCheck (int system) { return system >= mono; }
};

struct Dials
{
    double room = 1, cut = 700, feed = 4.5, delay = 0.25, loud = 80, faults = 0.5;
};

// Crossfeed after bs2b by Boris Mikhaylov, with a delay in the crossed way

class Cross
{
public:
    void prepare (double rate);
    void set (double hz, double decibels, double milliseconds);
    void clear();
    void next (double& left, double& right);
    double decibels (double hz) const;

private:
    double rate = 48000, lowKeep = 0, low = 0, highKeep = 0, highNow = 0, highPast = 0, gain = 1, wait = 0;
    std::array<double, 2> slow {}, kept {}, past {};
    std::vector<std::array<double, 2>> line;
    size_t at = 0;
};

// One way of listening. It is built once and only cleared when it is chosen

class Voice
{
public:
    struct Key { int system = -1, place = 0; bool phones = true; bool operator== (const Key&) const = default; };
    void prepare (double rate, std::shared_ptr<const Rooms>);
    void start (Key);
    const Key& key() const { return now; }
    int warm() const;
    void set (const Dials&);
    void next (double& left, double& right);
    double decibels (double hz) const;

private:
    void shape();
    double bend (double x, int channel);
    double rate = 48000;
    std::shared_ptr<const Rooms> rooms;
    const Seat* seat = nullptr;
    const Kit* kit = nullptr;
    Key now;
    Dials dials, shaped;
    Convolver direct, rest;
    Row row, faults;
    Cross cross;
    std::array<Section, 2> split;
    double drive = 1, amount = 1, dirt = 0.5;
    std::array<double, 2> last {}, lastSum {}, behind {};
    std::vector<std::array<double, 2>> cabin;
    size_t spot = 0;
};
}
