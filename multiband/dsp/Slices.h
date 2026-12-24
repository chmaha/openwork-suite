#pragma once
#include "Fft.h"
#include <array>
#include <cstddef>
#include <vector>

namespace openwork::multiband
{
struct Slice
{
    bool on = false;
    double low = 20, high = 20000;
    int below = 4, above = 4;
    bool operator== (const Slice&) const = default;
    double weight (double hz) const;
};

class Slices
{
public:
    static constexpr int bands = 6;
    using Pair = std::array<double, 2>;
    void prepare (double rate);
    void reset();
    void set (const std::array<Slice, bands>& s) { wanted = s; }
    int latency() const { return reach + 2 * hop; }
    void next (const Pair& in, Pair& dry, std::array<Pair, bands>& out);

private:
    enum class Job { sample, window, keep, multiply, turn, take };
    struct Unit { Job job; int a, b; size_t due; };
    void begin();
    void add (Job, int a, int b, size_t price);
    void transform (int buffer);
    void work (size_t until);
    void run (const Unit&);
    size_t wrap (int i) const { return (size_t) ((i + size) % size); }

    double rate = 48000;
    int size = 4096, hop = 512, reach = 1792, filled = 0, head = 0;
    Fft fft { 2 };
    std::vector<Unit> plan;
    size_t done = 0, cost = 0;
    bool fresh = true;
    std::array<Slice, bands> wanted, used;
    std::array<bool, bands> moving {}, live {};
    std::array<std::vector<double>, bands> now, old;
    std::array<std::vector<double>, 2> line;
    std::vector<Pair> past;
    std::vector<Complex> spectrum, buffer, kernel;
    std::array<std::vector<Complex>, bands> output, coming;
};
}
