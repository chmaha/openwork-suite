#pragma once
#include "Frame.h"
#include "Processor.h"

class Display : public Stage, public juce::SettableTooltipClient
{
public:
    explicit Display (GateProcessor&);
    ~Display() override { leave(); }
    void follow() { history.follow(); overlaid = processor.view ("overlay", 0) != 0; bottom = -(float) processor.view ("depth", 60); }
    juce::Point<float> edge() const;
    juce::Point<float> slope() const;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    static constexpr float reach = 20;
    std::atomic<float> bottom { -60 };
    void advance (double passed) override;
    void draw (juce::Graphics&, juce::Rectangle<float>, float) override;
    void drawCurve (juce::Graphics&, juce::Rectangle<float>);
    float split() const { return juce::jmin ((float) getHeight(), (float) getWidth() * 0.42f); }
    float past() const { return overlaid ? 0.0f : split(); }
    float toX (double db) const { return (float) juce::jmap (db, (double) bottom, 0.0, 0.0, (double) split()); }
    float toY (double db) const { return (float) juce::jmap (db, (double) bottom, 0.0, (double) getHeight(), 0.0); }
    double toLevel (float x) const { return juce::jmap ((double) x, 0.0, (double) split(), (double) bottom, 0.0); }
    int grabAt (juce::Point<float>) const;
    GateProcessor& processor;
    History history;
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

private:
    void place (juce::Rectangle<int> area) override;
    void follow() override;
    juce::String note() override;
    void moved (double) override;
    Tool overlay { "Overlay" };
};
