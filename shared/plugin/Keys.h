#pragma once
#include "Skin.h"
#include <cmath>
#include <functional>

namespace keys
{
inline double nearest (double hz, double a) { return a * std::exp2 (std::round (12 * std::log2 (hz / a)) / 12); }

inline juce::String name (double hz, double a)
{
    static const char* const names[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const double at = 69 + 12 * std::log2 (hz / a);
    const int n = juce::roundToInt (at), cents = juce::roundToInt ((at - n) * 100);
    return juce::String (names[((n % 12) + 12) % 12]) + juce::String ((int) std::floor (n / 12.0) - 1) + (cents == 0 ? juce::String() : (cents > 0 ? " +" : " ") + juce::String (cents));
}

inline void draw (juce::Graphics& g, float top, float width, double from, double to, double a, const std::function<float (double)>& toX)
{
    const auto edge = [&] (double note) { return toX (a * std::exp2 ((note - 69) / 12)); };
    g.setColour (Skin::night);
    g.fillRect (0.0f, top, width, 26.0f);
    g.setFont (Skin::font (10.5f));
    for (int n = (int) std::floor (69 + 12 * std::log2 (from / a)); n <= (int) std::ceil (69 + 12 * std::log2 (to / a)); ++n)
    {
        const float x = edge (n - 0.5), end = edge (n + 0.5);
        const int step = ((n % 12) + 12) % 12;
        const bool black = step == 1 || step == 3 || step == 6 || step == 8 || step == 10;
        g.setColour (black ? juce::Colour (0xff1c1e30) : juce::Colour (0xff9a9fc4).withAlpha (step == 0 ? 0.75f : 0.5f));
        g.fillRoundedRectangle (juce::Rectangle<float> (x + 0.5f, top + 2, std::max (1.0f, end - x - 1), black ? 8.0f : 12.0f), 1.5f);
        if (step != 0 || edge (n + 12) - edge (n) < 40) continue;
        g.setColour (Skin::ivory);
        g.drawText ("C" + juce::String (n / 12 - 1), juce::Rectangle<float> (24, 11).withCentre ({ (x + end) / 2, top + 20 }), juce::Justification::centred, false);
    }
}
}
