#pragma once
#include <juce_core/juce_core.h>

inline juce::String fixed (double v, int places)
{
    const double step = std::pow (10.0, places), near = std::round (v * step) / step;
    return places > 0 ? juce::String (near == 0 ? 0.0 : near, places) : juce::String ((juce::int64) near);
}

inline float typed (const juce::String& text, const juce::String& unit)
{
    const float v = text.trimStart().getFloatValue();
    const auto rest = text.trimCharactersAtStart (" +-.,0123456789").toLowerCase();
    if (unit == "Hz" && rest.startsWith ("k")) return v * 1000;
    if (unit == "ms" && rest.startsWith ("s")) return v * 1000;
    if (unit == "s" && rest.startsWith ("ms")) return v / 1000;
    return v;
}
