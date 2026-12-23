#pragma once
#include "Bands.h"
#include <vector>

namespace openwork::eq
{
struct Goal
{
    std::vector<double> hz, db, weight;
    double floor = -60, rate = 48000, close = 0.3;
    int most = 8;
};

std::vector<Band> fit (const Goal&);
std::vector<double> levels (const std::vector<Band>&, const std::vector<double>& hz, double rate);
}
