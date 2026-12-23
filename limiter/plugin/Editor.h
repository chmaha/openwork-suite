#pragma once
#include "Library.h"
#include "Processor.h"
#include "Title.h"

class Display : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Display (LimiterProcessor&);
    void refresh (double passed);
    double position() const { return clock; }
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    float place (float db) const { return juce::jmap (juce::jlimit (bottom, 3.0f, db), bottom, 3.0f, (float) getHeight(), 0.0f); }
    static constexpr float bottom = -36;

private:
    bool near (float y) const { return std::abs (y - place (processor.value ("ceiling"))) < 9; }
    LimiterProcessor& processor;
    std::vector<Moment> shown;
    float strongest = 0, start = 0, wide = 2;
    double clock = 0, hold = 0;
    bool held = false;
};

class Levels : public juce::Component
{
public:
    explicit Levels (LimiterProcessor&);
    void refresh (double passed);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    LimiterProcessor& processor;
    std::array<float, 2> level { -80, -80 }, hold { -80, -80 };
    float peak = -100, down = 0;
};

class LimiterEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit LimiterEditor (LimiterProcessor&);
    ~LimiterEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick (double passed = 0.025) { timerCallback(); frame (passed); }
    Library library;
    Display display;

private:
    using Tree = juce::AudioProcessorValueTreeState;
    struct Knob { juce::Slider slider; juce::Label label; std::unique_ptr<Tree::SliderAttachment> link; };
    void timerCallback() override;
    void frame (double passed);

    LimiterProcessor& processor;
    Skin skin;
    Title title { { "Limiter", JucePlugin_VersionString, "A true peak limiter for mixing and mastering" } };
    Levels levels;
    std::array<Knob, 7> knobs;
    juce::ComboBox style, bits;
    std::unique_ptr<Tree::ComboBoxAttachment> styleLink, bitsLink;
    Tool undo { "Undo", Skin::Icon::undo }, redo { "Redo", Skin::Icon::redo }, bypass { "Bypass", Skin::Icon::power }, back { "Previous preset", Skin::Icon::back }, next { "Next preset", Skin::Icon::next };
    Tool span { "10 s" }, sideA { "A" }, sideB { "B" }, preset { "Default" };
    Tool truePeak { "True peak" }, unity { "Unity gain" }, removed { "Removed" }, offset { "DC filter" }, shaped { "Shaped" };
    std::vector<std::unique_ptr<Tree::ButtonAttachment>> links;
    juce::TooltipWindow tips { this, 600 };
    juce::Label purpose;
    juce::Rectangle<int> dock;
    double before = 0;
    juce::VBlankAttachment screen { this, [this] (double now) { frame (before > 0 ? juce::jlimit (0.0, 0.25, now - before) : 0); before = now; } };
};
