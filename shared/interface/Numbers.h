#pragma once
#include <juce_audio_basics/juce_audio_basics.h>

inline juce::String fixed (double v, int places)
{
    const double step = std::pow (10.0, places), near = std::round (v * step) / step;
    return places > 0 ? juce::String (near == 0 ? 0.0 : near, places) : juce::String ((juce::int64) near);
}

inline float typed (juce::String text, const juce::String& unit, const juce::NormalisableRange<float>& range)
{
    text = text.trim().toLowerCase().replaceCharacter (',', '.');
    const float v = text.getFloatValue();
    if (unit != "%" && text.endsWithChar ('%')) return range.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, v / 100));
    if (unit == "dB" && text.endsWithChar ('x')) return juce::Decibels::gainToDecibels (v, -100.0f);
    if (unit == "Hz")
    {
        constexpr int steps[] { 9, 11, 0, 2, 4, 5, 7 };
        const auto sharp = text.substring (1, 2);
        const auto rest = text.substring (sharp == "#" || sharp == "b" ? 2 : 1);
        if (text.isNotEmpty() && text[0] >= 'a' && text[0] <= 'g' && rest.isNotEmpty() && juce::CharacterFunctions::isDigit (rest[0]))
        {
            const int note = steps[text[0] - 'a'] + (sharp == "#" ? 1 : sharp == "b" ? -1 : 0) + 12 * (rest.getIntValue() + 1);
            const float cents = rest.trimCharactersAtStart ("0123456789 ").removeCharacters (" ").getFloatValue();
            return 440 * std::pow (2.0f, ((float) (note - 69) + cents / 100) / 12);
        }
    }
    const auto rest = text.trimCharactersAtStart (" +-.0123456789");
    if (unit == "Hz" && rest.startsWith ("k")) return v * 1000;
    if (unit == "ms" && rest.startsWith ("s")) return v * 1000;
    if (unit == "s" && rest.startsWith ("ms")) return v / 1000;
    return v;
}
