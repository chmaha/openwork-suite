#pragma once
#include "Processor.h"
#include "Skin.h"

class Picker : public juce::Component, public juce::SettableTooltipClient
{
public:
    Picker (GateProcessor&, Skin&);
    ~Picker() override;
    void turn (bool on);
    void advance();
    bool open() const { return isVisible(); }
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    struct Dot { openwork::gate::Print print; float age = 0; };
    const std::vector<Dot>& hits() const { return dots; }
    juce::Point<float> place (const openwork::gate::Print&) const;
    Tool door { "Opens for" };
    std::function<void()> changed;

private:
    struct Found { int dot = -1, example = -1; };
    Found find (juce::Point<float>) const;
    juce::Rectangle<float> canvas() const { return getLocalBounds().toFloat().withTrimmedRight ((float) side); }
    static constexpr int side = 318;
    static constexpr size_t most = 300;
    static constexpr float deepest = -60;
    GateProcessor& processor;
    openwork::gate::Examples examples;
    std::vector<Dot> dots;
    Found over;
    float reach = 3;
    Tool power { "Open only for these" }, clear { "Clear hits" }, forget { "Forget examples" };
    juce::Slider slider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> powers;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> slides;
};
