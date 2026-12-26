// VU ballistics from jmeters and x42 meters.lv2, by way of the JSFX port Needle Meter
// Copyright (C) 2008-2012 Fons Adriaensen, 2013-2015 Robin Gareus, 2026 chmaha. GPL 2 or later, used here under GPL 3
#pragma once
#include <cmath>

namespace openwork::strip
{
class Needle
{
public:
    void prepare (double rate) { pace = 11.1 / rate; reset(); }
    void reset() { force = place = 0; }
    double add (double x)
    {
        force += pace * (std::abs (x) - place / 2 - force);
        place += pace * (force - place);
        return 1.5 * place;
    }
    double at() const { return 1.5 * place; }

private:
    double pace = 0.0002, force = 0, place = 0;
};
}
