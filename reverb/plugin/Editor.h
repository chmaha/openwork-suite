#pragma once
#include "Frame.h"
#include "Processor.h"
#include <mutex>

class Curves : public Stage
{
public:
    explicit Curves (ReverbProcessor&);
    ~Curves() override { leave(); }
    using P = ReverbProcessor;
    void follow();
    juce::Point<float> handle (int band) const;
    int graph() const { return mode; }
    int chosen() const { return selected; }
    void choose (int band) { selected = band; }
    void remove (int band);
    int add (juce::Point<float>);
    void shapes (int band, juce::Component& under);
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hovered = -1; }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    struct Scene { openwork::reverb::Shape decay; std::array<openwork::eq::Design, 12> one; std::array<bool, 12> on; };
    Scene scene() const;
    static double level (const openwork::eq::Design&, double hz, double rate);
    double total (const Scene&, int graph, double hz, int without = -1) const;
    double base (const Scene&, int graph, double hz) const;
    double rate() const { return processor.getSampleRate() > 0 ? processor.getSampleRate() : 48000; }
    juce::Rectangle<float> area() const { return getLocalBounds().toFloat(); }
    float toX (double hz) const { return analyser.toX (area(), hz); }
    double toHz (float x) const { return analyser.toHz (area(), x); }
    float toY (int graph, double db) const;
    double toLevel (int graph, float y) const;
    int bandAt (juce::Point<float>) const;
    void advance (double passed) override;
    void draw (juce::Graphics&, juce::Rectangle<float>, float) override;
    void grid (juce::Graphics&, juce::Rectangle<float>, int graph) const;
    ReverbProcessor& processor;
    Analyser analyser { 20 };
    std::vector<juce::Path> layers;
    double since = 0;
    std::atomic<int> mode { 0 }, selected { -1 }, hovered { -1 };
    std::atomic<bool> tail { true };
    int held = -1;
    juce::Point<float> grip;
};

class Value : public juce::Label
{
public:
    explicit Value (Base& b) : base (b) { setEditable (false, true); setJustificationType (juce::Justification::centredLeft); setFont (Skin::font (14, Skin::bold)); setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }
    void bind (const juce::String& parameter) { id = parameter; }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void textWasEdited() override;

private:
    Base& base;
    juce::String id;
    float from = 0;
    bool dragging = false;
};

class Slim : public juce::Component
{
public:
    void feed (Base&, double passed);
    void paint (juce::Graphics&) override;
    float shown() const { return level[0]; }

private:
    std::array<float, 2> level { -80, -80 };
};

class ReverbEditor : public Frame
{
public:
    explicit ReverbEditor (ReverbProcessor&);
    ~ReverbEditor() override { end(); }
    Curves curves;
    Slim slim;

private:
    void place (juce::Rectangle<int>) override {}
    bool arrange (juce::Rectangle<int>) override;
    void follow() override;
    void moved (double passed) override { slim.feed (base, passed); }
    juce::String note() override { return "Dense and smooth. A good place to start."; }
    void paint (juce::Graphics&) override;
    ReverbProcessor& processor;
    Tool decay { "Decay" }, tone { "Tone" }, remove { "Remove point" }, tail { "Show tail" }, shape { "Bell" }, slope { "12 dB/oct" };
    Tool clean { "Clean" }, vintage { "Vintage" }, plate { "Plate" }, levelPage { "Levels" }, lock { "Lock mix" };
    std::array<juce::Label, 4> names;
    Value hertz, amount, q;
    std::vector<int> dividers;
};
