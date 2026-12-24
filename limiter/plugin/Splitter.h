#pragma once
#include "Processor.h"
#include "Skin.h"

class Splitter : public juce::Component
{
public:
    Splitter (LimiterProcessor&, Skin&);
    ~Splitter() override;
    void advance();
    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override { if (! isVisible()) hear (-1); }
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void hear (int band);
    float across (double hertz) const;
    Tool close { "Close" };

private:
    static constexpr int count = openwork::limiter::Settings::bands;
    double hertz (float x) const;
    int near (float x) const;
    float edge (int i) const { return processor.value (LimiterProcessor::edgeNames[i]); }
    juce::Rectangle<float> graph() const { return getLocalBounds().toFloat().withTrimmedRight (216).withTrimmedTop (44).withTrimmedBottom (76).reduced (18, 0); }
    LimiterProcessor& processor;
    Dial amount;
    juce::AudioProcessorValueTreeState::SliderAttachment link;
    Tool ears[count] { { "Hear" }, { "Hear" }, { "Hear" }, { "Hear" } };
    std::array<float, count> cut {}, deep {};
    float last = 0;
    int held = -1;
};
