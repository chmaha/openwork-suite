#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

namespace openwork
{
class Firm
{
public:
    void prepare (double rate) { step = std::max (1, (int) (rate / 100)); parts = {}; sum = whole = 0; count = at = 0; level = 0; }
    void add (double x)
    {
        sum += x * x;
        if (++count < step) return;
        parts[(size_t) at] = sum / step;
        at = (at + 1) % (int) parts.size();
        whole = 0;
        for (double p : parts) whole += p;
        level.store ((float) std::sqrt (whole / (double) parts.size()), std::memory_order_relaxed);
        sum = 0;
        count = 0;
    }
    float read() const { return level.load (std::memory_order_relaxed); }

private:
    std::array<double, 40> parts {};
    double sum = 0, whole = 0;
    int step = 480, count = 0, at = 0;
    std::atomic<float> level { 0 };
};
}
