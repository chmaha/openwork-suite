#pragma once
#include "Halfband.h"
#include <algorithm>

namespace openwork
{
struct Steps
{
    static constexpr std::array<int, 6> delay { 0, 3, 4, 5, 5, 5 };

    void up (double x, int stages, double* v)
    {
        v[0] = x;
        const auto spread = [v] (auto& filter, int count)
        {
            double from[16];
            std::copy_n (v, count, from);
            for (int n = 0; n < count; ++n)
            {
                const auto two = filter.up (from[n]);
                v[2 * n] = two[0];
                v[2 * n + 1] = two[1];
            }
        };
        if (stages > 0) spread (a, 1);
        if (stages > 1) spread (c, 2);
        if (stages > 2) spread (e, 4);
        if (stages > 3) spread (g, 8);
        if (stages > 4) spread (i, 16);
    }

    double down (double* v, int stages)
    {
        const auto fold = [v] (auto& filter, int count) { for (int n = 0; n < count; ++n) v[n] = filter.down (v[2 * n], v[2 * n + 1]); };
        if (stages > 4) fold (j, 16);
        if (stages > 3) fold (h, 8);
        if (stages > 2) fold (f, 4);
        if (stages > 1) fold (d, 2);
        if (stages > 0) fold (b, 1);
        return v[0];
    }

private:
    Halfband<8> a { 0.05 }, b { 0.05 };
    Halfband<4> c { 0.15 }, d { 0.15 };
    Halfband<3> e { 0.2 }, f { 0.2 }, g { 0.22 }, h { 0.22 }, i { 0.23 }, j { 0.23 };
};
}
