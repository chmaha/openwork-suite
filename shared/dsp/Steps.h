#pragma once
#include "Halfband.h"
#include <algorithm>

namespace openwork
{
struct Steps
{
    static constexpr std::array<int, 5> delay { 0, 3, 4, 5, 5 };

    void up (double x, int stages, double* v)
    {
        v[0] = x;
        const auto spread = [v] (auto& filter, int count)
        {
            double from[8];
            std::copy_n (v, count, from);
            for (int i = 0; i < count; ++i)
            {
                const auto two = filter.up (from[i]);
                v[2 * i] = two[0];
                v[2 * i + 1] = two[1];
            }
        };
        if (stages > 0) spread (a, 1);
        if (stages > 1) spread (c, 2);
        if (stages > 2) spread (e, 4);
        if (stages > 3) spread (g, 8);
    }

    double down (double* v, int stages)
    {
        const auto fold = [v] (auto& filter, int count) { for (int i = 0; i < count; ++i) v[i] = filter.down (v[2 * i], v[2 * i + 1]); };
        if (stages > 3) fold (h, 8);
        if (stages > 2) fold (f, 4);
        if (stages > 1) fold (d, 2);
        if (stages > 0) fold (b, 1);
        return v[0];
    }

private:
    Halfband<8> a { 0.05 }, b { 0.05 };
    Halfband<4> c { 0.15 }, d { 0.15 };
    Halfband<3> e { 0.2 }, f { 0.2 }, g { 0.22 }, h { 0.22 };
};
}
