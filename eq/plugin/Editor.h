#pragma once
#include "Graph.h"
#include "Presets.h"
#include "Title.h"

class Meter : public juce::Component
{
public:
    void feed (float left, float right);
    void paint (juce::Graphics&) override;

private:
    std::array<float, 2> level { -80, -80 }, hold { -80, -80 };
};

class EqEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit EqEditor (EqProcessor&);
    ~EqEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick() { timerCallback(); }
    Graph graph;
    Title title { { "EQ", JucePlugin_VersionString, "A dynamic and spectral equaliser" } };

private:
    using Tree = juce::AudioProcessorValueTreeState;
    struct Knob { juce::Slider slider; juce::Label label; std::unique_ptr<Tree::SliderAttachment> link; };

    void timerCallback() override;
    void follow();
    void setUp (Knob&, const juce::String& name);
    void presetMenu();
    void analyserMenu();
    void spanMenu();
    void sideMenu();

    EqProcessor& processor;
    Presets presets;
    Skin skin;
    std::array<Knob, 8> knobs;
    Knob output, scale;
    juce::ComboBox shape, slope, place, phase, resolution, character;
    std::array<std::unique_ptr<Tree::ComboBoxAttachment>, 3> choices;
    std::unique_ptr<Tree::ComboBoxAttachment> phaseLink, resolutionLink, characterLink;
    Tool undo { "Undo", Skin::Icon::undo }, redo { "Redo", Skin::Icon::redo }, bypass { "Bypass", Skin::Icon::power }, back { "Previous preset", Skin::Icon::back }, next { "Next preset", Skin::Icon::next };
    Tool sideA { "A" }, sideB { "B" }, preset { "Default" }, autoGain { "Auto gain" }, invert { juce::String::fromUTF8 ("\xc3\x98") };
    Tool power { "Band on or off", Skin::Icon::power }, analyser { "Analyser" }, span { "Auto" };
    Tool spectral { "Spectral" }, sloped { "Tilt" }, external { "Sidechain" }, listen { "Listen", Skin::Icon::listen }, remove { "Remove band", Skin::Icon::remove };
    std::unique_ptr<Tree::ButtonAttachment> bypassLink, invertLink, autoLink, spectralLink, slopedLink, powerLink;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TooltipWindow tips { this, 600 };
    juce::Label hint;
    Meter meter;
    juce::Rectangle<int> dock, badge;
    std::array<int, 2> dividers {};
};
