#pragma once
#include "Record.h"

namespace openwork::rider
{
// A fader move for the whole piece, planned from what was heard. One point for each tenth of a second

constexpr int stride = Recorder::each / 10;

struct Edit { int slot = 0; double by = 0; };

struct Ride
{
    double amount = 0.4, down = 8, up = 4, fall = 0.2, rise = 0.08, floor = -45, peak = 2;
    std::vector<Edit> edits;
    std::vector<int> spared;
};

constexpr double whileBuilding = 0.1;
constexpr double editReach = 15, spareReach = 1;
std::vector<float> path (const Record&, const Ride&);
Fit ride (const Record&, Aim, double target, double ceiling, const Ride&);
Record ridden (const Record&, const std::vector<float>& curve, const std::vector<float>& quick = {});
Reading measure (const Record&, const std::vector<float>& curve, const std::vector<float>& quick = {});
double at (const std::vector<float>& curve, double step);

// Quick dips for single peaks: one value for each hundredth of a second, rounded between their middles

double dip (const std::vector<float>& quick, double slot);

// Without hearing it first: looks back only

struct Pace { double target = -23, time = 60, down = 10, up = 6, fall = 0.25, rise = 0.12, hold = -45; };

class Leveller
{
public:
    static constexpr int longest = 3000;
    void reset();
    double step (double power, const Pace&);
    double gain() const { return now; }

private:
    std::vector<double> kept = std::vector<double> ((size_t) longest, 0.0);
    std::array<double, 30> lately {};
    int written = 0, seen = 0, wide = 0;
    double sum = 0, before = 0, now = 0;
};

Fit follow (const Record&, const Pace&);
}
