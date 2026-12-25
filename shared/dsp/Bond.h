#pragma once
#include <algorithm>
#include <cstddef>

namespace openwork
{
// How the speakers of a surround layout work together: 0 each alone, 0.5 pairs, 1 all

struct Bond
{
    enum class Part { joins, alone, idle };
    double link = 0.5;
    double pairs() const { return std::clamp (2 * link, 0.0, 1.0); }
    double all() const { return std::clamp (2 * link - 1, 0.0, 1.0); }
};
}
