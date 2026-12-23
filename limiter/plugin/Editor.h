#pragma once
#include "Frame.h"
#include "Processor.h"

class Display : public Stage, public juce::SettableTooltipClient
{
public:
    explicit Display (LimiterProcessor&);
    ~Display() override { leave(); }
    void follow();
    double position() const { return clock; }
    int marked() const { return pinned; }
    float across (int moment) const;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    float place (float db) const { return juce::jmap (juce::jlimit (bottom, 3.0f, db), bottom, 3.0f, (float) getHeight(), 0.0f); }
    static constexpr float bottom = -36;

private:
    void advance (double passed) override;
    void draw (juce::Graphics&, juce::Rectangle<float>, float) override;
    bool near (float y) const { return std::abs (y - place (processor.value ("ceiling"))) < 9; }
    LimiterProcessor& processor;
    std::vector<Moment> shown;
    float strongest = 0, start = 0, wide = 2;
    std::atomic<double> clock { 0 };
    double hold = 0;
    std::atomic<bool> held { false };
    std::atomic<int> seconds { 10 }, pinned { -1 };
    std::atomic<float> aim { -14 };
    int total() const { return juce::jmin (seconds * Trace::perSecond, Trace::size - 2048); }
};

class Meters : public juce::Component
{
public:
    explicit Meters (LimiterProcessor&);
    void refresh (double passed);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    LimiterProcessor& processor;
    std::array<float, 2> level { -80, -80 }, hold { -80, -80 };
    float peak = -100, down = 0;
};

class Target : public juce::Component
{
public:
    explicit Target (LimiterProcessor&);
    void refresh();
    void resized() override;
    void ask();

private:
    void menu();
    LimiterProcessor& processor;
    Tool choice { "Target" }, match { "Match" };
    std::unique_ptr<juce::AlertWindow> box;
};

class LimiterEditor : public Frame
{
public:
    explicit LimiterEditor (LimiterProcessor&);
    ~LimiterEditor() override { end(); }
    Display display;

private:
    void place (juce::Rectangle<int>) override {}
    bool arrange (juce::Rectangle<int>) override;
    void moved (double passed) override;
    void follow() override;
    juce::String note() override;
    LimiterProcessor& processor;
    Meters meters;
    Target target;
};
