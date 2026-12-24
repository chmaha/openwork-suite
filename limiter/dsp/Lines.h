#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace openwork::limiter
{
class Lines
{
public:
    static constexpr double longest = 0.05;
    void prepare (double rate, int room);
    void reset();
    int delay() const { return cap + 2; }
    void next (double level, double need, bool decibels);
    double at (int late) const { return line[(size_t) ((head - 1 - late + 2 * room) % room)]; }

private:
    void raise (int late, double value) { auto& v = line[(size_t) ((head - late + 2 * room) % room)]; v = std::max (v, value); }
    void draw (int count, double start, double end, bool decibels);
    std::vector<double> line;
    double last = 0, before = 0, need = 0, crest = 0;
    int cap = 2400, room = 1, head = 0, since = 0;
};

class Bell
{
public:
    void prepare (int most) { for (auto* b : { &one, &two }) b->line.assign ((size_t) most + 1, 0); }
    void reset() { one.clear(); two.clear(); }
    void set (int length);
    int length() const { return one.length + two.length; }
    double next (double x) { return length() < 3 ? x : two.next (one.next (x)); }

private:
    struct Mean
    {
        static constexpr double fine = 1099511627776.0;
        void clear() { std::fill (line.begin(), line.end(), 0); sum = 0; head = 0; }
        double next (double x)
        {
            const auto v = (long long) (x * fine);
            sum += v - line[(size_t) head];
            line[(size_t) head] = v;
            if (++head >= length) head = 0;
            return (double) sum / fine / length;
        }
        std::vector<long long> line;
        long long sum = 0;
        int length = 1, head = 0;
    };
    Mean one, two;
};
}
