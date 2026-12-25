#pragma once
#include "Bond.h"
#include "Matched.h"
#include "Shaper.h"
#include "Shelf.h"
#include "Smooth.h"
#include "Tone.h"
#include <array>
#include <vector>

namespace openwork::deesser
{
enum class Cut { whole, highs, highsNow };

struct Settings
{
    double threshold = -36, range = 8, low = 5500, high = 14000, look = 10, link = 1, only = 0, side = 0;
    double contrast = 0, thumps = 0, thumpsBelow = 120, thumpsMargin = 0;
    bool relative = false;
    bool ahead = true, voice = true, removed = false, listen = false, caught = false;
    Cut cut = Cut::whole;
    double shaping = 0;
    Colour colour = Colour::balanced;
};

double depth (double level, double threshold, double range);
double balanced (double ahead, double level, double range);

class DeEsser
{
public:
    static constexpr double longest = 15;
    void prepare (double rate);
    void set (const Settings&);
    void reset();
    int latency() const { return late + wait(); }
    struct Seen { double down = 0, level = -100, ear = 0, thump = 0; };
    Seen next (double* io, const double* key, int channels);
    static Seen next (std::vector<DeEsser>&, double* const* io, const double* const* key, const int* channels, const Bond&);
    void play (Bond::Part p) { role = p; }
    double fell() const { return lately; }
    double evenly() const { return even; }
    double sticks (int band) const { return stuck[(size_t) band]; }
    double loud (int band) const { return shapes && band < shaper.bands() ? shaper.level (band) : -120; }
    double heard (double hz) const;

private:
    void sense (const double* io, const double* key, int channels, double pairing);
    Seen act (double* io, int channels);
    double goal[2] {}, ears[2] {}, thumpGoal = 0, lately = 0;
    bool thumps = false, shapes = false;
    Shaper shaper;
    Shaper::Set stuck {};
    double even = 0;
    Bond::Part role = Bond::Part::joins;
    struct Channel
    {
        std::array<Section, 5> filter;
        std::array<Section, 4> balance;
        Highest highest;
        std::array<Box, 2> smooth;
        MovingShelf shelf;
        SvfState bottom;
        EvenLows lows;
        std::vector<double> line, held;
        double top = 0, bright = 0, body = 0, sharp = 0, eased = 0;
    };
    double wanted (Channel&, double key, double& filtered);
    double thump (double key);
    std::array<Channel, 2> channel;
    std::array<Section, 4> thumpParts;
    std::array<Cook, 4> thumpFilters;
    std::vector<double> thumpHeld;
    double thumpLow = 0, thumpBody = 0, thumpNow = 0, shapedThumps = 0, thumpWarp = 0;
    int thumpWaits = 0;
    void shape();
    bool open() const { return now.high >= 19900; }
    std::array<Cook, 5> filters;
    std::array<Cook, 4> sides;
    Settings now;
    double rate = 48000, fall = 0, slow = 0, ease = 0, shapedLow = 0, shapedHigh = 0, stand = 0.9;
    int wait() const { return now.cut == Cut::highs ? reach : 0; }
    int late = 0, early = 0, reach = 0, window = 1, head = 0;
    std::array<int, 2> spans { 1, 1 };
};
}
