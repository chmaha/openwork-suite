#pragma once
#include "Base.h"
#include "Skin.h"
#include "Stage.h"

// How the speakers of a surround layout work together

class Around : public juce::Component
{
public:
    Around (Base&, Skin&);
    ~Around() override { setLookAndFeel (nullptr); }
    void turn (bool on);
    void advance (double passed);
    bool useful() const { return base.speakers().surround(); }
    juce::Rectangle<float> box (int pair, bool second) const;
    void paint (juce::Graphics&) override;
    void resized() override;
    Tool door { "Speakers" };
    std::function<void()> changed;

private:
    static constexpr int side = 318;
    static juce::Colour tint (Speakers::Row);
    juce::Rectangle<float> canvas() const { return getLocalBounds().toFloat().withTrimmedRight ((float) side); }
    juce::String words() const;
    Base& base;
    juce::Slider link;
    Tool centre { "Centre joins in" }, lfe { "LFE on its own" }, done { "Close" };
    juce::AudioProcessorValueTreeState::SliderAttachment linked;
    std::array<float, Speakers::most> level {}, down {};
};
