#pragma once
#include "Limiter.h"
#include <atomic>

namespace openwork::limiter
{
struct Outcome { double gain = 0, loudness = -100, dynamics = -1, reduction = 0; };

Outcome forecast (const std::vector<float>& sound, double rate, Settings, double gain, const std::atomic<bool>& stop);
double gainFor (const std::vector<Outcome>& curve, double dynamics);
Outcome between (const std::vector<Outcome>& curve, double gain);
}
