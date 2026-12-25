#pragma once
#include "Graph.h"
#include "Suggest.h"

class Transfer : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Transfer (MultibandProcessor& p) : processor (p) { setTitle ("Threshold and ratio curve"); setTooltip ("Drag the handle to set the threshold. Drag anywhere else, up or down, to set the ratio. The dot shows the sound"); }
    void show (int band) { index = band; }
    juce::Point<float> knee() const;
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    float toX (double db) const { return (float) ((db / openwork::multiband::deepest + 1) * getWidth()); }
    float toY (double db) const { return (float) (-db / openwork::multiband::deepest * getHeight()); }
    MultibandProcessor& processor;
    int index = -1, held = 0;
    float from = 0;
};

class Ring : public juce::Component
{
public:
    Ring() { setInterceptsMouseClicks (false, false); }
    void feed (float db) { if (std::abs (db - level) > 0.05f) { level = db; repaint(); } }
    void paint (juce::Graphics&) override;

private:
    float level = -(float) openwork::multiband::deepest;
};

class MultibandEditor : public Frame
{
public:
    explicit MultibandEditor (MultibandProcessor&);
    ~MultibandEditor() override { end(); }
    Graph graph;
    Transfer transfer;
    Slim slim;
    Suggest suggest;
    struct Brief : juce::MouseListener { void mouseUp (const juce::MouseEvent&) override; } brief;
    juce::Button& listener() { return static_cast<juce::Button&> (control ("*hear")); }

private:
    void place (juce::Rectangle<int>) override {}
    bool arrange (juce::Rectangle<int>) override;
    void header (juce::Rectangle<int>&) override;
    void follow() override;
    void moved (double passed) override;
    void take (Frame& f) override { graph.choose (static_cast<MultibandEditor&> (f).graph.chosen()); }
    void paint (juce::Graphics&) override;
    MultibandProcessor& processor;
    Tool split { "Split band" }, remove { "Remove band" }, compress { "Compress" }, expand { "Expand" }, lean { "Balance" }, lowSlope { "24" }, highSlope { "24" };
    std::array<juce::Label, 7> names;
    std::array<Value, 5> values;
    juce::Label hint;
    Ring ring;
    std::vector<int> dividers;
    int shown = -1;
    bool following = false;
};
