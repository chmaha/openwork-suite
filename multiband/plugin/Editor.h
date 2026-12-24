#pragma once
#include "Frame.h"
#include "Processor.h"
#include <mutex>

class Graph : public Stage
{
public:
    using P = MultibandProcessor;
    enum class Grip { none, node, range, low, high, both, either, body };
    struct Hit { Grip grip = Grip::none; int band = -1, left = -1, right = -1; };

    explicit Graph (P&);
    ~Graph() override { leave(); }
    void follow();
    int chosen() const { return selected; }
    void choose (int band);
    int add (double hz);
    void split (int band);
    void remove (int band);
    void slopes (juce::Component& under, P::Field);
    bool room() const;
    Hit hitAt (juce::Point<float>) const;
    float toX (double hz) const { return hz <= 20.4 ? 0.0f : hz >= 19900 ? (float) getWidth() : analyser.toX (getLocalBounds().toFloat(), hz); }
    double toHz (float x) const { return analyser.toHz (getLocalBounds().toFloat(), x); }
    float toY (double db) const { return (float) getHeight() * (float) (0.42 - db * per()); }
    double per() const { return 0.412 / reach; }
    void scales (juce::PopupMenu&);
    juce::Point<float> node (int band) const;
    juce::Point<float> rangeGrip (int band) const;

    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    std::function<void()> changed;

private:
    struct Look { int selected = -1; Hit over, held; };
    struct Sight { openwork::multiband::Settings settings; std::array<double, P::bands> moved {}, gain {}; };
    double rate() const { return processor.getSampleRate() > 0 ? processor.getSampleRate() : 48000; }
    bool used (int band) const { return processor.is (band, P::used); }
    bool joined (int left, int right) const;
    int neighbour (int band, bool above) const;
    void share();
    void grab (Hit, juce::Point<float>);
    void menu (int band);
    void mark (bool begin);
    void advance (double passed) override;
    void draw (juce::Graphics&, juce::Rectangle<float>, float scale) override;
    void drawBackdrop (float scale);
    void drawBand (juce::Graphics&, int band);
    void drawGrips (juce::Graphics&);
    void drawNodes (juce::Graphics&);
    void drawReadout (juce::Graphics&, juce::Point<float> at, int band) const;
    juce::Path line (const std::function<double (double)>&) const;
    P& processor;
    Analyser before { 20 }, analyser { 20 }, aside { 20 };
    int selected = -1;
    std::atomic<int> reach { 20 }, shows { 3 };
    std::atomic<bool> keeps { false };
    juce::uint32 wheeled = 0;
    Hit over, held;
    std::vector<P::Field> dragged;
    std::vector<int> draggedBands;
    juce::Point<float> origin;
    double startLow = 0, startHigh = 0, startLevel = 0, startRange = 0, floor = 20, ceiling = 20000;
    std::mutex guard;
    Look shared, now;
    Sight sight;
    juce::Path input, result, outside;
    juce::Image backdrop;
    int drawn = 0;
};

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

private:
    void place (juce::Rectangle<int>) override {}
    bool arrange (juce::Rectangle<int>) override;
    void follow() override;
    void moved (double passed) override;
    void take (Frame& f) override { graph.choose (static_cast<MultibandEditor&> (f).graph.chosen()); }
    void paint (juce::Graphics&) override;
    MultibandProcessor& processor;
    Tool split { "Split band" }, remove { "Remove band" }, compress { "Compress" }, expand { "Expand" }, lowSlope { "24" }, highSlope { "24" };
    std::array<juce::Label, 7> names;
    std::array<Value, 5> values;
    juce::Label hint;
    Ring ring;
    std::vector<int> dividers;
    int shown = -1;
    bool following = false;
};
