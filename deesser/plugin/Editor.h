#pragma once
#include "Frame.h"
#include "Processor.h"
#include "Suggest.h"

class Display : public Stage, public juce::SettableTooltipClient
{
public:
    explicit Display (DeEsserProcessor&);
    ~Display() override { leave(); }
    void follow() { history.follow(); }
    float edge (int which) const { return in.toX (lower(), processor.value (which == 0 ? "low" : "high")); }
    juce::Rectangle<float> upper() const { return getLocalBounds().toFloat().withTrimmedBottom ((float) getHeight() * 0.42f); }
    juce::Rectangle<float> lower() const { return getLocalBounds().toFloat().withTrimmedTop ((float) getHeight() * 0.58f); }
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    void advance (double passed) override;
    void draw (juce::Graphics&, juce::Rectangle<float>, float) override;
    int grabAt (juce::Point<float>) const;
    void end();
    DeEsserProcessor& processor;
    History history;
    Analyser in { 1000 }, out { 1000 }, ear { 1000 };
    double shapedRate = 0;
    openwork::deesser::DeEsser shape;
    std::atomic<int> over { -1 };
    int held = -1;
    void drawShape (juce::Graphics&, juce::Rectangle<float>) const;
    std::array<float, openwork::deesser::Shaper::count> level {}, cut {};
    float even = 0;
    float from = 0, low = 0, high = 0;
};

class DeEsserEditor : public Frame
{
public:
    explicit DeEsserEditor (DeEsserProcessor&);
    ~DeEsserEditor() override { end(); }
    Display display;
    Suggest suggest;

private:
    void place (juce::Rectangle<int> area) override;
    void moved (double) override;
    void follow() override;
    juce::String note() override;
};
