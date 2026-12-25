#pragma once
#include "Limiter.h"
#include <functional>

namespace openwork::limiter
{
struct Outcome { double gain = 0, loudness = -100, dynamics = -1, reduction = 0; };

using Stop = std::function<bool()>;

Outcome forecast (const std::vector<float>& sound, double rate, Settings, double gain, const Stop& stop);
double gainFor (const std::vector<Outcome>& curve, double dynamics);
Outcome between (const std::vector<Outcome>& curve, double gain);

// How far the sharpest attacks rise above the sound just before them

struct Attacks
{
    static constexpr double fast = 0.01, slow = 0.2, step = 0.005, least = 3;
    static constexpr int fewest = 20;
    std::vector<int> moments;
    double rise = 0;
    static std::vector<double> rises (const std::vector<float>& sound, double rate);
    static Attacks of (const std::vector<float>& sound, double rate);
    double kept (const std::vector<float>& after, double rate) const;
};

struct Trial { double gain = 0, loudness = -100, punch = -1; bool reached = false; };

Trial matched (const std::vector<float>& sound, double rate, const Settings&, double loudness, double start, const Attacks&, const Stop& stop);
}
