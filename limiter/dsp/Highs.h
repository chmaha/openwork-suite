#pragma once
#include "Limiter.h"

namespace openwork::limiter
{
class Highs
{
public:
    static constexpr int channels = Limiter::channels;
    void prepare (double rate);
    void reset();
    void set (const Settings::Highs&);
    int latency() const { return reach; }
    static void tick (Highs* const* all, const Crew&, double (*sound)[channels]);
    double down() const { return deepest; }

private:
    void measure (double* sound, int count);
    void act (double* sound, int count);
    std::array<double, channels> away {};
    bool turned = false;
    struct Side
    {
        std::vector<double> line, held;
        Highest highest;
        double state = 0, all = 0, top = 0, away = 0;
    };
    double wanted (const Side&, double peak) const;
    std::array<Side, channels> sides;
    std::vector<double> kernel;
    Settings::Highs settings;
    double rate = 48000, pole = 0, steep = 1, upper = 1, threshold = 1, pace = 0, mix = 1, deepest = 0;
    int reach = 48, head = 0, at = 0;
};
}
