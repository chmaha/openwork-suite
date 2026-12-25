#pragma once
#include "Bands.h"
#include "Listen.h"
#include "Styles.h"
#include <vector>

namespace openwork::eq
{
struct Target
{
    Listen::Curve level {}, spread {}, width {};
    bool wide = false;
};

struct Wish
{
    double amount = 1, low = 40, high = 16000;
    int most = 4;
    bool gentle = true, moving = false;
};

struct Ring
{
    double hz = 0, q = 10, over = 0;
    bool note = false;
};

struct Ends
{
    double low = 0, high = 0;
};

Target line (double slope);
Target like (const Style&);
Target average (const std::vector<Listen::Curve>&);
double offset (const Listen::Curve& heard, const Target&, double low, double high);
std::vector<Band> match (const Listen::Curve& heard, const Target&, const Wish&, const std::vector<Band>& present, double rate);
bool hasSides (const Listen::Curve& width);
std::vector<Band> widen (const Listen::Curve& width, const Listen::Curve& heard, const Target&, double amount, const std::vector<Band>& present, double rate);
std::vector<Ring> rings (const Listen&, int most = 8);
Band still (const Ring&, bool onlyWhileRinging);
Ends ends (const Listen::Curve& heard);
Band edge (bool low, double hz);
}
