#pragma once
#include "Heads.h"
#include "Split.h"

namespace openwork::space
{
enum Kind { fronts, centres, wides, side, rears, topFront, topSide, topRear, bass, kinds };
Kind kind (const Place&);
const char* kindName (int);

struct Pose
{
    double turn = 0, open = 30, height = 0, size = 0, distance = 1, level = 0, delay = 0;
    bool operator== (const Pose&) const = default;
};

// Where a kind of channel sits if nobody moves it

Pose home (int kind);

struct Settings
{
    Settings() { for (int k = 0; k < kinds; ++k) poses[(size_t) k] = home (k); }
    int input = stereo, target = fiveOne, hear = 0;
    std::array<Pose, kinds> poses;
    double centre = 0.5, around = 0.6, above = 0.5, wideness = 0.4, soft = 0.4, late = 12, lowest = -200;
    double room = 1;
    double output = 0;
    Fold fold;
    bool even = false;
    bool operator== (const Settings&) const = default;
};

enum Hear { aloud, phones, asStereo, asMono, asFive, hears };

class Space
{
public:
    void prepare (double rate, const void* heads, size_t size);
    void clear();
    void set (const Settings&);
    int latency() const { return latencyOf (wanted); }
    int longest() const { return splitter.latency() + 2; }
    int heard() const { return outputs (current); }
    static int outputs (const Settings&);
    void process (const double* const* in, int ins, double* const* out, int outs, int samples, double* const* check = nullptr);
    void process (double* const* all, int count, int samples) { process (all, count, all, count, samples); }
    const std::array<float, most>& levels() const { return shown; }
    int input() const { return current.input; }
    int target() const { return current.target; }
    double evened() const { return evenGain; }

private:
    struct Extra { int to = 0; bool right = false; double gain = 0; Scatter scatter; double low = 0, lower = 0, high = 0, dull = 1, thin = 0; };
    struct Voice { Gains now {}, goal {}; double level = 1, dull = 1, state = 0, delay = 0, wants = 0; std::vector<double> line; };
    static bool splits (const Settings&);
    int latencyOf (const Settings& s) const { return splits (s) ? splitter.latency() : 0; }
    void aim();
    void change();
    double rate = 48000;
    Settings current, wanted;
    bool fresh = true;
    double veil = 1;
    int hold = 0;
    Split splitter;
    Phones ears;
    std::array<Voice, most + 1> voices;
    std::vector<Extra> extras;
    std::array<std::vector<double>, 2> airs;
    std::array<std::vector<double>, most> waits;
    size_t spot = 0;
    std::array<Gains, most> folds {}, plainIn {}, plainOut {};
    double outNow = 1, outGoal = 1;
    double centreNow = 0, roomNow = 1, bassNow = 0, bassGoal = 0;
    std::array<double, 4> bassState {};
    double bassPole = 0, glide = 0, slow = 0;
    std::array<float, most> shown {};
    double before = 0, after = 0, evenGain = 1;
    struct Weigh { double a = 0, b = 0; };
    std::array<Weigh, most> weighIn, weighOut;
    double loud (double x, Weigh&);
    double cutLow = 0, cutHigh = 0;
};
}
