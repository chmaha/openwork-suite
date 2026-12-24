#pragma once
#include <array>
#include <cstddef>
#include <vector>

namespace openwork::reverb
{
inline constexpr int broad = 10, sharpest = 3, sections = broad + 2 * sharpest, points = 128, near = 15, most = points + sharpest * near, guards = 24, weights = 2 * sections + 1;
using Weights = std::array<double, weights>;

struct Narrow { double hertz = 1000, q = 1, gain = 0; };

class Decay
{
public:
    void prepare (double rate, int longest);
    void lay (const Narrow*, int count);
    template <typename Seconds> void aim (const Seconds& seconds, const Narrow* narrow = nullptr, int count = 0)
    {
        lay (narrow, count);
        for (int i = 0; i < size; ++i) wanted[(size_t) i] = seconds (grid[(size_t) i]);
        stage = 0;
    }
    bool work();
    bool busy() const { return stage >= 0; }
    void finish() { while (work()) {} }
    Weights at (double samples) const;
    double level (const Weights&, double hz) const;
    bool sharp() const { return extra > 0; }

    std::array<float, sections> g {}, k {};

private:
    static constexpr int nodes = 20, passes = 5, width = 2 * (broad + sharpest) + 1, share = 8;
    using Curve = std::array<double, most>;
    using Row = std::array<double, 2 * width>;
    using Fit = std::array<double, width>;
    void section (Row&, int column, double angle, double g, double k) const;
    void reach (Row&, double hz) const;
    void turn (int from, int to);
    void fit (int node, int pass);
    double miss (const Fit&, double samples, double deepest) const;
    Weights spread (const Fit&) const;

    double rate = 48000, longest = 1, high = 24000;
    int size = points, extra = 0, count = 2 * broad + 1, bank = 0;
    std::array<double, sharpest> ownG {}, ownK {};
    std::array<double, points> base {};
    std::array<Row, points> baseRows {};
    Curve grid {}, loss {}, phase {}, wanted {};
    double error = 0;
    std::array<Row, most> rows {};
    std::array<double, guards> beyond {};
    std::array<Row, guards> outside {};
    std::array<Fit, nodes> made {};
    std::array<Weights, nodes> ready {};
    std::array<double, nodes> length {};
    int stage = -1;
};
}
