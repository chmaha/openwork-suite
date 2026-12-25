#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace openwork
{
struct Counts
{
    static constexpr int bins = 181;
    std::array<double, bins> count {};
    double all = 0;

    static double level (int i) { return -90 + 0.5 * i; }
    static int index (double db) { return std::clamp ((int) std::lround ((db + 90) * 2), 0, bins - 1); }
    void add (double db, double weight = 1) { count[(size_t) index (db)] += weight; all += weight; }

    double above (double db, double from = -90, double to = 0) const
    {
        double part = 0, whole = 0;
        for (int i = index (from); i <= index (to); ++i)
        {
            whole += count[(size_t) i];
            if (level (i) >= db) part += count[(size_t) i];
        }
        return whole > 0 ? part / whole : 0;
    }

    double loudest (double share) const
    {
        double sum = 0;
        for (int i = bins; --i >= 0;)
            if ((sum += count[(size_t) i]) >= share * all && sum > 0) return level (i);
        return -90;
    }

    std::array<double, bins> smooth (double width) const
    {
        std::array<double, bins> out {};
        const int reach = (int) std::ceil (width * 6);
        for (int i = 0; i < bins; ++i)
            for (int d = -reach; d <= reach; ++d) out[(size_t) std::clamp (i + d, 0, bins - 1)] += count[(size_t) i] * std::exp (-0.5 * std::pow (0.5 * d / width, 2));
        return out;
    }
};
}
