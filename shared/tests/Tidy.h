#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <cstdio>

inline bool tidy (juce::AudioProcessor& p)
{
    for (auto* q : p.getParameters())
        for (int i = 0; i <= 200; ++i)
        {
            const auto text = q->getText (juce::jmin (1.0f, 0.00503f * (float) i), 64);
            if (text.fromFirstOccurrenceOf (".", false, false).initialSectionContainingOnly ("0123456789").length() > 2)
            {
                std::printf ("     %s shows %s\n", q->getName (64).toRawUTF8(), text.toRawUTF8());
                return false;
            }
        }
    return true;
}
