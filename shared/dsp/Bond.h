#pragma once
#include <algorithm>
#include <array>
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

struct Crew
{
    static constexpr size_t most = 16;
    size_t size = 1;
    std::array<int, most> channels { 1 };
    std::array<bool, most> joins { true };
    double pairs = 1, all = 0, calmPairs = 1, calmAll = 0;
    template <typename Get> void share (Get&& get) const { share (get, all); }
    template <typename Get> void share (Get&& get, double all) const
    {
        if (all <= 0) return;
        double top = 0;
        for (size_t g = 0; g < size; ++g) if (joins[g]) top = std::max (top, get (g));
        for (size_t g = 0; g < size; ++g) if (joins[g]) get (g) += all * (top - get (g));
    }
};
}
