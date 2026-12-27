#pragma once
#include "../../monitor/dsp/Convolver.h"

namespace openwork::stereo
{
using monitor::Kernel;
using monitor::Convolver;

struct Point
{
    double hz = 1000, width = 1;
    bool operator== (const Point&) const = default;
};

struct Curve
{
    std::vector<Point> points;
    double low = 0;
    bool operator== (const Curve&) const = default;
    double drawn (double hz) const;
    double at (double hz) const;
    bool flat() const;
};

std::shared_ptr<const Kernel> shaped (const Curve&, double rate);
}
