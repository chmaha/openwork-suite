#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace openwork
{
class Highest
{
public:
    void prepare (int most);
    void reset();
    double next (double x, int window);

private:
    std::vector<double> value;
    std::vector<long long> when;
    size_t mask = 0;
    long long first = 0, last = 0, now = 0;
};

class Box
{
public:
    void prepare (int most) { line.assign ((size_t) most + 1, 1); reset (1, 1); }
    void reset (int length, double value);
    double next (double x);

private:
    std::vector<double> line;
    int length = 1, head = 0;
    long long sum = 0;
};

inline void Highest::prepare (int most)
{
    size_t size = 1;
    while (size < (size_t) most + 2) size *= 2;
    value.assign (size, 0);
    when.assign (size, 0);
    mask = size - 1;
    reset();
}

inline void Highest::reset() { first = last = now = 0; }

inline double Highest::next (double x, int window)
{
    while (last > first && value[(size_t) (last - 1) & mask] <= x) --last;
    value[(size_t) last & mask] = x;
    when[(size_t) last++ & mask] = now;
    while (when[(size_t) first & mask] <= now - window) ++first;
    ++now;
    return value[(size_t) first & mask];
}

// Moving average

inline void Box::reset (int l, double value)
{
    length = l;
    head = 0;
    const double kept = std::floor (value * (double) (1LL << 40));
    std::fill (line.begin(), line.end(), kept / (double) (1LL << 40));
    sum = (long long) kept * length;
}

inline double Box::next (double x)
{
    constexpr double one = (double) (1LL << 40);
    const double kept = std::floor (x * one);
    sum += (long long) kept - (long long) (line[(size_t) head] * one);
    line[(size_t) head] = kept / one;
    head = head + 1 == length ? 0 : head + 1;
    return (double) sum / one / length;
}
}
