#pragma once
#include <array>
#include <cstddef>
#include <vector>

namespace openwork::reverb
{
inline constexpr int sections = 10, points = 128, guards = 24, weights = 2 * sections + 1;
using Curve = std::array<double, points>;
using Weights = std::array<double, weights>;

class Decay
{
public:
    void prepare (double rate, int longest);
    void aim (const Curve& seconds);
    bool work();
    bool busy() const { return stage >= 0; }
    void finish() { while (work()) {} }
    Weights at (double samples) const;
    double level (const Weights&, double hz) const;
    double hertz (int i) const { return grid[(size_t) i]; }

    std::array<float, sections> g {}, k {};

private:
    static constexpr int nodes = 20, passes = 5;
    using Row = std::array<double, 2 * weights>;
    Row basis (double hz) const;
    void fit (int node, int pass);
    double miss (const Weights&, double samples, double most) const;

    double rate = 48000, longest = 1;
    Curve grid {}, loss {}, phase {}, wanted {};
    double error = 0;
    std::array<Row, points> rows {};
    std::array<Row, guards> outside {};
    std::vector<double> turn;
    std::array<Weights, nodes> made {}, ready {};
    std::array<double, nodes> length {};
    int stage = -1;
};
}
