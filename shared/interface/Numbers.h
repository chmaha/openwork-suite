#pragma once
#include <juce_core/juce_core.h>

inline juce::String fixed (double v, int places)
{
    const double step = std::pow (10.0, places), near = std::round (v * step) / step;
    return places > 0 ? juce::String (near == 0 ? 0.0 : near, places) : juce::String ((juce::int64) near);
}
