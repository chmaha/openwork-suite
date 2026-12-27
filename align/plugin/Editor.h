#pragma once
#include "Frame.h"
#include "Processor.h"

// How much sound reaches the main pair after this microphone, and what each passage said

class Hills : public Stage, public juce::SettableTooltipClient
{
public:
    explicit Hills (AlignProcessor& p) : processor (p) { setTooltip ("Drag the line to choose the delay yourself. Double-click to go back to what was found"); }
    ~Hills() override { leave(); }
    void mouseDown (const juce::MouseEvent& e) override { mouseDrag (e); }
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    float toX (double ms) const { return edge + (float) ((ms - first) / (last() - first)) * ((float) getWidth() - 2 * edge); }

private:
    static constexpr float edge = 22;
    static constexpr double first = -22;
    double last() const { return end; }
    void advance (double) override;
    void draw (juce::Graphics&, juce::Rectangle<float>, float) override;
    AlignProcessor& processor;
    std::shared_ptr<const AlignProcessor::View> view;
    double mark = 0, later = 0;
    std::atomic<double> end { 60 };
    bool taking = false, deaf = false;
};

class Board : public juce::Component
{
public:
    explicit Board (AlignProcessor& p) : processor (p) {}
    void refresh();
    void paint (juce::Graphics&) override;
    juce::String words() const { return text; }
    int bottom() const { return 190; }

private:
    AlignProcessor& processor;
    juce::String text, number, far, head;
    int tint = -1;
};

class AlignEditor : public Frame
{
public:
    explicit AlignEditor (AlignProcessor&);
    ~AlignEditor() override { end(); }
    Hills hills;
    Board board;
    Tool ear { "Listen" }, apply { "Use this delay" }, forget { "Forget" };
    std::array<Tool, 4> others { Tool { "1" }, Tool { "2" }, Tool { "3" }, Tool { "4" } };
    void paint (juce::Graphics&) override;

private:
    void place (juce::Rectangle<int>) override {}
    bool arrange (juce::Rectangle<int>) override;
    void follow() override;
    AlignProcessor& processor;
    std::array<double, 4> places {};
    juce::Rectangle<int> side, line, tape, mic;
    juce::Label about, level;
};
