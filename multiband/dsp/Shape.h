#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace openwork::multiband
{
struct Cell
{
    double g = 1, k = 2, a = 0.25;
    std::array<double, 2> m0 { 1, 1 }, m1 {}, m2 {}, s1 {}, s2 {};

    void tune (double corner, double damping)
    {
        g = corner;
        k = damping;
        a = 1 / (1 + g * (g + k));
    }

    void shape (double top, double middle, double bottom)
    {
        m0.fill (top);
        m1.fill (middle - k * top);
        m2.fill (bottom - top);
    }

    void tick (std::array<double, 2>& x)
    {
        for (size_t c = 0; c < 2; ++c)
        {
            const double v3 = x[c] - s2[c], v1 = a * (s1[c] + g * v3), v2 = s2[c] + g * v1;
            s1[c] = 2 * v1 - s1[c];
            s2[c] = 2 * v2 - s2[c];
            x[c] = m0[c] * x[c] + m1[c] * v1 + m2[c] * v2;
        }
    }
};

inline double angle (int n, int i) { return std::numbers::pi * (0.5 + (2 * i + 1) / (2.0 * n)); }
inline double damping (int n, int i) { return -2 * std::cos (angle (n, i)); }

struct Edges
{
    bool fromBottom = false, toTop = false;
    int n = 2;
    double low = 0.01, high = 0.1;

    bool whole() const { return fromBottom && toTop; }
    double weight (double w) const { return (fromBottom ? 1 : 1 / (1 + std::pow (low / w, 2 * n))) * (toTop ? 1 : 1 / (1 + std::pow (w / high, 2 * n))); }
};

class Shaper
{
public:
    static constexpr int steps = 4;
    void reset();
    void place (const Edges&);
    void aim (double left, double right, bool now = false);

    void tick (std::array<double, 2>& x)
    {
        for (size_t c = 0; c < 2; ++c) x[c] *= flat[c] += flatStep[c];
        for (int pass = 0; pass < 2; ++pass)
            for (int i = 0; i < count; ++i)
            {
                auto& s = cells[(size_t) pass][(size_t) i];
                const auto& d = change[(size_t) i];
                for (size_t c = 0; c < 2; ++c)
                {
                    s.m0[c] += d[0][c];
                    s.m1[c] += d[1][c];
                    s.m2[c] += d[2][c];
                }
                s.tick (x);
            }
    }

private:
    using Mix = std::array<std::array<double, 3>, 4>;
    Mix solve (double gain) const;
    Edges edges;
    int count = 0;
    bool moved = true;
    double ratio = 1;
    std::array<double, 2> aimed { -1, -1 }, flat { 1, 1 }, flatStep {};
    std::array<std::array<Cell, 4>, 2> cells;
    std::array<std::array<std::array<double, 2>, 3>, 4> change {};
};

int lowPass (Cell* cells, int n, double corner);
int highPass (Cell* cells, int n, double corner);
int allPass (Cell* cells, int n, double corner);
}
