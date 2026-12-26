#pragma once
#include "Section.h"
#include <string>

namespace openwork::monitor
{

// A headphone correction read from a text file with one filter in each line

struct Profile
{
    static constexpr size_t most = 40;
    std::vector<Spot> spots;
    double before = 0;
    static Profile read (const std::string& text);
    bool any() const { return ! spots.empty(); }
};
}
