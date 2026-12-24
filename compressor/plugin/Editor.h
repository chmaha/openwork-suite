#pragma once
#include "Ear.h"
#include "Frame.h"
#include "Processor.h"

class Display : public Stage, public juce::SettableTooltipClient
{
public:
    explicit Display (CompressorProcessor&);
    ~Display() override { leave(); }
    void follow() { seconds = processor.view ("seconds", 10); overlaid = processor.overlaid(); }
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

class CompressorEditor : public Frame
{
public:
    explicit CompressorEditor (CompressorProcessor&);
    ~CompressorEditor() override { end(); }
    Display display;
    Ear ear;

private:
    void place (juce::Rectangle<int>) override;
    void follow() override;
    juce::String note() override;
    void take (Frame& f) override { ear.choose (static_cast<CompressorEditor&> (f).ear.chosen()); }
    CompressorProcessor& processor;
    Tool overlay { "Overlay" }, shape { "Bell" }, slope { "12 dB/oct" }, remove { "Remove" };
    std::array<Value, 3> values;
    juce::Label title, hint;
    int shown = -1;
    bool following = false;
};
