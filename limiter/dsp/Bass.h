#pragma once
#include <array>
#include <vector>

namespace openwork::limiter
{
class Bass
{
public:
    void prepare (double rate);
    void reset();
    void set (double hertz) { wanted = lengthFor (hertz); }
    double next (double x);
    int latency() const { return 2 * (most - 1); }

private:
    static constexpr int passes = 4;
    static constexpr double fine = 1099511627776.0;
    struct Lane
    {
        std::array<std::vector<long long>, passes> line;
        std::array<long long, passes> sum {};
        std::vector<double> wait;
        int length = 1, head = 0;
        void start (int length);
        double next (double x);
    };
    int lengthFor (double hertz) const;
    std::array<Lane, 2> lanes;
    double rate = 48000;
    int most = 1, wanted = 1, now = 0, settle = 0, fade = 0, fades = 1;
};
}
