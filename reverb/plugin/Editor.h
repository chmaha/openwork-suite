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
    int chosen() const { return selected; }
    void choose (int band);
    void remove (int band);
    void removeGroup();
    void selectAll();
    void copy() const;
    void paste();
    bool inGroup (int band) const { return band >= 0 && group[(size_t) band]; }
    int graph() const { return mode; }
    int bandCount() const { int n = 0; for (int i = 0; i < P::bands; ++i) n += used (i); return n; }
    bool several() const { return std::count (group.begin(), group.end(), true) > 1; }
    float ghostAt() const { return ghost; }
    int add (juce::Point<float>);
    int addOnLine (float x);
    juce::Point<float> onLine (float x) const;
    void shapes (int band, juce::Component& under);
    void mouseMove (const juce::MouseEvent& e) override { look (e.position); }
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    std::function<void()> changed;

private:
    using Set = std::array<bool, P::bands>;
    struct Scene { openwork::reverb::Shape decay; std::array<openwork::eq::Design, 2 * P::bands> one; std::array<bool, 2 * P::bands> on; };
    struct Look { int mode = 0, selected = -1, dragged = -1, hovered = -1; float ghost = -1; Set group {}; juce::Rectangle<float> lasso; bool tail = true; };
    struct Layer { juce::Path line; double age = 0; };
    Scene scene (const openwork::reverb::Settings&) const;
    static double level (const openwork::eq::Design&, double hz, double rate);
    double total (const Scene&, int graph, double hz, int without = -1) const;
    double rate() const { return processor.getSampleRate() > 0 ? processor.getSampleRate() : 48000; }
    juce::Rectangle<float> area() const { return getLocalBounds().toFloat(); }
    float toX (double hz) const { return analyser.toX (area(), hz); }
    double toHz (float x) const { return analyser.toHz (area(), x); }
    float toY (int graph, double db) const;
    double toLevel (int graph, float y) const;
    juce::Point<float> handle (const Scene&, int graph, int band) const;
    bool used (int band) const { return processor.value (mode, band, P::on) > 0.5f; }
    bool hasGain (int band) const { return openwork::eq::hasGain (processor.band (mode, band).shape); }
    int bandAt (juce::Point<float>) const;
    int make (int shape, double hz, double gain);
    void setGain (int band, double db);
    void grab (int band);
    void look (juce::Point<float>);
    void menu (int band);
    void background();
    void share();
    void measure();
    void advance (double passed) override;
    void draw (juce::Graphics&, juce::Rectangle<float>, float scale) override;
    void drawBackdrop (float scale);
    void drawReadout (juce::Graphics&, juce::Point<float> at, int band) const;
    ReverbProcessor& processor;
    Analyser analyser { 20 };

    int mode = 0, selected = -1, hovered = -1, dragged = -1;
    float ghost = -1;
    bool tail = true;
    Set group {};
    std::array<float, P::bands> startX {}, startY {};
    std::array<double, P::bands> startGain {};
    juce::Point<float> origin;
    juce::Rectangle<float> lasso;

    std::mutex guard;
    Look shared, now;
    std::vector<Layer> layers;
    juce::Path live;
    double since = 0;
    openwork::reverb::Settings measured;
    double measuredRate = 0;
    std::array<std::vector<double>, 2> sums;
    std::array<std::vector<double>, 2 * P::bands> single;
    juce::Image backdrop;
    int backdropMode = -1;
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
    juce::String note() override { const int s = base.pick ("style"); return s == 0 ? "Dense and smooth. A good place to start." : s == 1 ? "Grainy, warm and drifting. Movement sets how much." : "Bright and dense at once. Good on voices and drums."; }
    void paint (juce::Graphics&) override;
    ReverbProcessor& processor;
    Tool decay { "Decay" }, tone { "Tone" }, remove { "Remove point" }, tail { "Show tail" }, shape { "Bell" }, slope { "12 dB/oct" };
    bool following = false;
    Tool clean { "Clean" }, vintage { "Vintage" }, plate { "Plate" }, levelPage { "Levels" }, lock { "Lock mix" };
    std::array<juce::Label, 4> names;
    Value hertz, amount, q;
    std::vector<int> dividers;
};
