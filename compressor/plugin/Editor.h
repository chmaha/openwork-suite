#pragma once
#include "Ear.h"
#include "Frame.h"
#include "Processor.h"
#include "Smart.h"
#include "Where.h"

class Display : public Stage, public juce::SettableTooltipClient
{
public:
    explicit Display (CompressorProcessor&);
    ~Display() override { leave(); }
    void follow();
    float lowest() const { return bottom; }
    int moments() const { return (int) shown.size(); }
    juce::Point<float> knee() const;
    juce::Point<float> slope() const;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    static constexpr float top = 0;
    void menu();
    int step() const { return bottom < -50 ? 12 : bottom < -20 ? 6 : 3; }
    std::atomic<float> bottom { -60 };
    void advance (double passed) override;
    void draw (juce::Graphics&, juce::Rectangle<float>, float) override;
    void drawCurve (juce::Graphics&, juce::Rectangle<float>);
    void drawHistory (juce::Graphics&, juce::Rectangle<float>);
    float split() const { return juce::jmin ((float) getHeight(), (float) getWidth() * 0.42f); }
    float past() const { return curve == CompressorProcessor::beside ? split() : 0.0f; }
    juce::Rectangle<float> square() const { return juce::Rectangle<float> (split(), (float) getHeight()); }
    float toX (double db) const { return (float) juce::jmap (db, (double) bottom, (double) top, 0.0, (double) split()); }
    float toY (double db) const { return (float) juce::jmap (db, (double) bottom, (double) top, (double) getHeight(), 0.0); }
    double after (const openwork::compressor::Settings&, double in) const;
    double offset() const;
    int grabAt (juce::Point<float>) const;
    void set (const char* id, float);
    CompressorProcessor& processor;
    std::vector<Moment> shown, kept;
    float start = 0, wide = 2, strongest = 0, ball = -100, heard = 0;
    double hold = 0, clock = 0;
    int held = 0;
    std::atomic<int> seconds { 10 }, over { 0 };
    std::atomic<int> curve { 0 };
};

class CompressorEditor : public Frame, public juce::FileDragAndDropTarget
{
public:
    explicit CompressorEditor (CompressorProcessor&);
    ~CompressorEditor() override { end(); }
    Display display;
    Ear ear;
    Where where;
    Smart& helper() { return *smart; }
    bool helping() const { return wise.getToggleState(); }
    void help (bool);
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    void place (juce::Rectangle<int>) override;
    void follow() override;
    juce::String note() override;
    void moved (double) override;
    bool touched (int page) const override;
    void take (Frame& f) override { ear.choose (static_cast<CompressorEditor&> (f).ear.chosen()); }
    CompressorProcessor& processor;
    std::unique_ptr<Smart> smart;
    Tool wise { "Smart" }, overlay { "Overlay" }, shape { "Bell" }, slope { "12 dB/oct" }, remove { "Remove" };
    std::array<Value, 3> values;
    juce::Label title, hint;
    int shown = -1;
    bool following = false;
};
