#pragma once
#include "Frame.h"
#include "Picker.h"
#include "Processor.h"
#include "Suggest.h"

class Display : public Stage, public juce::SettableTooltipClient
{
public:
    explicit Display (GateProcessor&);
    ~Display() override { leave(); }
    void follow() { history.follow(); const int page = processor.view ("page", 0); picture = page == 1 ? 1 : page == 3 ? 2 : 0; overlaid = processor.view ("overlay", 0) != 0; bottom = -(float) processor.view ("depth", 60); }
    juce::Point<float> edge() const;
    juce::Point<float> slope() const;
    juce::Point<float> grip (int which) const;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void type (int which);
    std::unique_ptr<juce::TextEditor> entry;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    static constexpr float reach = 20;
    std::atomic<float> bottom { -60 };
    void advance (double passed) override;
    void draw (juce::Graphics&, juce::Rectangle<float>, float) override;
    void drawCurve (juce::Graphics&, juce::Rectangle<float>);
    float tall() const { return (float) getHeight() * (picture > 0 ? 0.58f : 1.0f); }
    juce::Rectangle<float> lower() const { return getLocalBounds().toFloat().withTrimmedTop (tall()); }
    const char* bound (int which) const { return picture == 2 ? (which == 0 ? "lowedge" : "highedge") : which == 0 ? "lowcut" : "highcut"; }
    const char* named (int grab) const { return grab == 1 ? processor.threshold() : grab == 2 ? processor.ratio() : bound (grab - 3); }
    void drawPicture (juce::Graphics&, juce::Rectangle<float>);
    void gesture (bool begins);
    float split() const { return juce::jmin (tall(), (float) getWidth() * 0.42f); }
    float past() const { return overlaid ? 0.0f : split(); }
    float toX (double db) const { return (float) juce::jmap (db, (double) bottom, 0.0, 0.0, (double) split()); }
    float toY (double db) const { return (float) juce::jmap (db, (double) bottom, 0.0, (double) tall(), 0.0); }
    double toLevel (float x) const { return juce::jmap ((double) x, 0.0, (double) split(), (double) bottom, 0.0); }
    int grabAt (juce::Point<float>) const;
    GateProcessor& processor;
    History history;
    Analyser in, ear;
    juce::Point<float> from;
    float low = 0, high = 0, shares[2] {};
    std::atomic<int> picture { 0 };
    float ball = -100, moved = 0;
    int held = 0;
    juce::uint32 wheeled = 0;
    std::atomic<int> over { 0 };
    std::atomic<bool> overlaid { false };
};

class GateEditor : public Frame
{
public:
    explicit GateEditor (GateProcessor&);
    ~GateEditor() override { end(); }
    Display display;
    Suggest suggest;
    Picker picker;

private:
    void place (juce::Rectangle<int> area) override;
    void follow() override;
    juce::String note() override;
    void moved (double) override;
    Tool overlay { "Overlay" };
    int told = 0;
};
