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
    int front = -1, centre = -1;
    double pairs() const { return std::clamp (2 * link, 0.0, 1.0); }
    double all() const { return std::clamp (2 * link - 1, 0.0, 1.0); }

    // Two rings share a level: the centre with the front pair, then all that join in

    double amount (int ring) const { return ring == 1 ? all() : front >= 0 && centre >= 0 ? pairs() : 0; }
    bool member (int ring, size_t g, bool joins) const { return ring == 1 ? joins : (int) g == front || (int) g == centre; }
};

struct Crew
{
    static constexpr size_t most = 16;
    size_t size = 1;
    std::array<int, most> channels { 1 };
    std::array<bool, most> joins { true };
    double pairs = 1, all = 0, calmPairs = 1, calmAll = 0;
    int front = -1, centre = -1;
    bool ties() const { return all > 0 || (front >= 0 && centre >= 0 && pairs > 0); }
    template <typename Get> void share (Get&& get) const { share (get, all, pairs); }
    template <typename Get> void share (Get&& get, double all, double pairs) const
    {
        if (front >= 0 && centre >= 0 && pairs > 0)
        {
            double &a = get ((size_t) front), &b = get ((size_t) centre);
            const double top = std::max (a, b);
            a += pairs * (top - a);
            b += pairs * (top - b);
        }
        if (all <= 0) return;
        double top = 0;
        for (size_t g = 0; g < size; ++g) if (joins[g]) top = std::max (top, get (g));
        for (size_t g = 0; g < size; ++g) if (joins[g]) get (g) += all * (top - get (g));
    }
};
}
