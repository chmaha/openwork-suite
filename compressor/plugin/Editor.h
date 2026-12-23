#pragma once
#include "Library.h"
#include "Processor.h"
#include "Stage.h"
#include "Title.h"

class Display : public Stage, public juce::SettableTooltipClient
{
public:
    explicit Display (CompressorProcessor&);
    ~Display() override { leave(); }
    void follow() { seconds = processor.seconds(); overlaid = processor.overlaid(); }
    juce::Point<float> knee() const;
    juce::Point<float> slope() const;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    static constexpr float bottom = -60, top = 0;
    void advance (double passed) override;
    void draw (juce::Graphics&, juce::Rectangle<float>, float) override;
    void drawCurve (juce::Graphics&, juce::Rectangle<float>);
    void drawHistory (juce::Graphics&, juce::Rectangle<float>);
    float split() const { return juce::jmin ((float) getHeight(), (float) getWidth() * 0.42f); }
    float past() const { return overlaid ? 0.0f : split(); }
    juce::Rectangle<float> square() const { return juce::Rectangle<float> (split(), (float) getHeight()); }
    float toX (double db) const { return (float) juce::jmap (db, (double) bottom, (double) top, 0.0, (double) split()); }
    float toY (double db) const { return (float) juce::jmap (db, (double) bottom, (double) top, (double) getHeight(), 0.0); }
    double after (const openwork::compressor::Settings&, double in) const;
    double offset() const;
    int grabAt (juce::Point<float>) const;
    void set (const char* id, float);
    CompressorProcessor& processor;
    std::vector<Moment> shown;
    float start = 0, wide = 2, strongest = 0, ball = -100, heard = 0;
    double hold = 0, clock = 0;
    int held = 0;
    std::atomic<int> seconds { 10 }, over { 0 };
    std::atomic<bool> overlaid { false };
};

class Levels : public juce::Component
{
public:
    explicit Levels (CompressorProcessor&);
    void refresh (double passed);
    void paint (juce::Graphics&) override;
    void resized() override { match.setBounds (getWidth() - 86, getHeight() - 44, 70, 28); }
    void mouseDown (const juce::MouseEvent&) override { processor.restartMeters(); }
    Tool match { "Match" };

private:
    CompressorProcessor& processor;
    std::array<float, 4> level { -80, -80, -80, -80 }, hold = level;
};

class CompressorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit CompressorEditor (CompressorProcessor&);
    ~CompressorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick (double passed = 0.025) { timerCallback(); frame (passed); }
    void turnTo (int page);
    Library library;
    Display display;

private:
    using Tree = juce::AudioProcessorValueTreeState;
    struct Knob { juce::Slider slider; juce::Label label; std::unique_ptr<Tree::SliderAttachment> link; int page = 0; const char* id = ""; };
    struct Box { juce::ComboBox box; std::unique_ptr<Tree::ComboBoxAttachment> link; int page = 0; };
    struct Flag { Tool button { "" }; std::unique_ptr<Tree::ButtonAttachment> link; int page = 0; };
    void timerCallback() override;
    void frame (double passed);
    juce::Slider& knob (const char* id);

    CompressorProcessor& processor;
    Skin skin;
    Title title { { "Compressor", JucePlugin_VersionString, "A compressor for tracks, buses and mastering" } };
    Levels levels;
    std::vector<std::unique_ptr<Knob>> knobs;
    std::array<Box, 6> boxes;
    std::array<Flag, 6> flags;
    std::array<Tool, 3> pages { Tool ("Compress"), Tool ("Sidechain"), Tool ("Colour and mix") };
    Tool undo { "Undo", Skin::Icon::undo }, redo { "Redo", Skin::Icon::redo }, bypass { "Bypass", Skin::Icon::power }, back { "Previous preset", Skin::Icon::back }, next { "Next preset", Skin::Icon::next };
    Tool span { "10 s" }, overlay { "Overlay" }, sideA { "A" }, sideB { "B" }, preset { "Default" };
    std::unique_ptr<Tree::ButtonAttachment> bypassLink;
    juce::TooltipWindow tips { nullptr, 600 };
    juce::Label purpose;
    juce::Rectangle<int> dock;
    int shownPage = -1;
    double before = 0;
    juce::VBlankAttachment screen { this, [this] (double now) { frame (before > 0 ? juce::jlimit (0.0, 0.25, now - before) : 0); before = now; } };
};
