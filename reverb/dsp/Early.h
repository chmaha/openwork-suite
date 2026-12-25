#pragma once
#include <array>
#include <cstddef>
#include <vector>

namespace openwork::reverb
{
class Early
{
public:
    static constexpr int groups = 8;
    using Gains = std::array<std::array<double, groups>, 2>;
    void prepare (double rate, int place = 0);
    void reset();
    void aim (const Gains&, double air, bool now);
    void process (const float* left, const float* right, float* outLeft, float* outRight, int count);
    double middle (int group) const { return times[(size_t) group]; }

private:
    struct Echo { int delay; float gain; };
    using Paths = std::array<std::array<std::array<std::vector<Echo>, groups>, 2>, 2>;
    double rate = 48000;
    Paths paths;
    std::array<double, groups> times {};
    std::array<std::vector<float>, 2> past;
    std::array<std::array<float, groups>, 2> now {}, goal {};
    std::array<std::array<float, groups>, 2> dull {};
    std::array<float, groups> pole {};
    std::array<float, 2> low {};
    float air = 1, airGoal = 1, slow = 0.6f;
    int mask = 0, at = 0;
};
}
