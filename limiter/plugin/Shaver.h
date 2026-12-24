#pragma once
#include "Processor.h"
#include "Skin.h"

class Shaver : public juce::Component
{
public:
    Shaver (LimiterProcessor&, Skin&);
    ~Shaver() override { setLookAndFeel (nullptr); }
    void advance();
    void paint (juce::Graphics&) override;
    void resized() override;
    void choose (int where);
    Tool close { "Close" }, power { "On" };

private:
    juce::Rectangle<float> graph() const { return getLocalBounds().toFloat().withTrimmedRight (280).withTrimmedLeft (52).withTrimmedRight (22).withTrimmedTop (48).withTrimmedBottom (44); }
    LimiterProcessor& processor;
    Dial at, soft, edge;
    juce::AudioProcessorValueTreeState::SliderAttachment linkAt, linkSoft, linkEdge;
    juce::AudioProcessorValueTreeState::ButtonAttachment linkPower;
    Tool ways[3] { { "Whole sound" }, { "Bass and highs apart" }, { "Bass only" } };
    float now = 0, held = 0;
    int age = 0;
};
