#pragma once
#include "Matched.h"
#include "Shelf.h"
#include "Smooth.h"
#include "Tone.h"
#include <array>
#include <vector>

namespace openwork::deesser
{
enum class Target { stereo, mid, side };

struct Settings
{
    double threshold = -36, range = 8, low = 5500, high = 14000, look = 10, link = 1, side = 0;
    double contrast = 0;
    bool relative = false;
    bool voice = true, band = false, removed = false, listen = false, caught = false;
    Target target = Target::stereo;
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
    int latency() const { return late; }
    struct Seen { double down = 0, level = -100, ear = 0; };
    Seen next (double* io, const double* key, int channels);
    double heard (double hz) const;

private:
    struct Channel
    {
        std::array<Section, 5> filter;
        std::array<Section, 4> balance;
        Highest highest;
        std::array<Box, 2> smooth;
        MovingShelf shelf;
        std::vector<double> line, listen;
        double top = 0, bright = 0, body = 0, sharp = 0, eased = 0;
    };
    double wanted (Channel&, double key, double& filtered);
    std::array<Channel, 2> channel;
    void shape();
    bool open() const { return now.high >= 19900; }
    std::array<Cook, 5> filters;
    std::array<Cook, 4> sides;
    Settings now;
    double rate = 48000, fall = 0, slow = 0, ease = 0, shapedLow = 0, shapedHigh = 0, stand = 0.9;
    int late = 0, window = 1, head = 0;
    std::array<int, 2> spans { 1, 1 };
};
}
