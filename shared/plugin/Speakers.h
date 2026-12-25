#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>

struct Speakers
{
    enum Row { front, centre, wide, sides, rear, tops, lfe, rows };
    static constexpr int most = 16;
    static constexpr const char* names[rows] { "Front", "Centre", "Wide", "Sides", "Rear", "Tops", "LFE" };

    struct Pair
    {
        int a = 0, b = -1;
        double azimuth = 0, elevation = 0;
        Row row = front;
        bool single() const { return b < 0; }
        int count() const { return b < 0 ? 1 : 2; }
    };

    std::vector<Pair> pairs;
    std::vector<double> weights;
    juce::StringArray labels;
    int count = 2;

    bool surround() const { return count > 2; }
    bool has (Row) const;

    // A choice of speakers: all, all but the LFE, one row, or a few that belong together

    enum Group { everyone, notLfe, rowsFrom, frontal = rowsFrom + rows, surrounds, topsFront, topsMiddle, topsRear, groups };
    static juce::String groupName (int);
    static bool covers (int group, const Pair&);
    bool reaches (int group) const;
    bool offers (int group) const;
    const Pair& lead (int group) const;
    struct Share { double middle = 0, sides = 0; };
    std::vector<Share> mix (int group) const;
    static bool supported (const juce::AudioChannelSet&);
    static Speakers of (const juce::AudioChannelSet&);
};
