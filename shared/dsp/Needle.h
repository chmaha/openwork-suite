// Needle movements from jmeters and x42 meters.lv2, by way of the JSFX ports Needle Meter and K-Meter
// Copyright (C) 2008-2012 Fons Adriaensen, 2013-2015 Robin Gareus, 2026 chmaha. GPL 2 or later, used here under GPL 3
#pragma once
#include <cmath>

namespace openwork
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
    double add (double x, double rise, double fall)
    {
        const double p = pace * (force > place ? rise : fall);
        force += p * (std::abs (x) - place / 2 - force);
        place += p * (force - place);
        return 1.5 * place;
    }
    double at() const { return 1.5 * place; }

private:
    double pace = 0.0002, force = 0, place = 0;
};

// Peak programme meters of IEC 60268-10. Type I is DIN and Nordic, type II is BBC and EBU

class Programme
{
public:
    void prepare (double rate, bool second)
    {
        slow = (second ? 200 : 450) / rate;
        fast = (second ? 860 : 1300) / rate;
        fall = std::pow (1 - (second ? 4 : 5.4) / rate, 0.25);
        scale = second ? 0.5141 : 0.5108;
        reset();
    }
    void reset() { a = b = 0; }
    double add (double x)
    {
        x = std::abs (x);
        a *= fall;
        b *= fall;
        if (x > a) a += slow * (x - a);
        if (x > b) b += fast * (x - b);
        return scale * (a + b);
    }

private:
    double slow = 0, fast = 0, fall = 1, scale = 1, a = 0, b = 0;
};

// The average of a K-meter: a square law with two equal filters, 99 % after 600 ms

class Average
{
public:
    void prepare (double rate) { pace = 9.72 / rate; reset(); }
    void reset() { a = b = 0; }
    double add (double x)
    {
        a += pace * (x * x - a);
        b += pace * (a - b);
        return b;
    }

private:
    double pace = 0.0002, a = 0, b = 0;
};
}
