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

    // A choice of speakers: all, all but the LFE, or one row

    static constexpr int groups = rows + 2;
    static juce::String groupName (int g) { return g == 0 ? "All" : g == 1 ? "All but LFE" : names[g - 2]; }
    static bool covers (int group, Row r) { return group == 0 || (group == 1 ? r != lfe : (int) r == group - 2); }
    struct Share { double middle = 0, sides = 0; };
    std::vector<Share> mix (int group) const;
    bool offers (int group) const { return group < 1 || (group == 1 ? has (lfe) : has ((Row) (group - 2))); }
    static bool supported (const juce::AudioChannelSet&);
    static Speakers of (const juce::AudioChannelSet&);
};
