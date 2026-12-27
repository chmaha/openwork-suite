#pragma once
#include "Frame.h"
#include "Processor.h"

inline void card (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (Skin::panel);
    g.fillRoundedRectangle (r, 10);
    g.setColour (Skin::rim.withAlpha (0.7f));
    g.drawRoundedRectangle (r.reduced (0.5f), 10, 1);
}

// The width of each frequency

class Graph : public Stage, public juce::SettableTooltipClient
{
public:
    explicit Graph (StereoProcessor&);
    ~Graph() override { leave(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    juce::Point<float> spot (int point) const;
    juce::Point<float> handle() const;
    void reset();

private:
    enum { none = -1, bass = 100 };
    void advance (double) override;
    void draw (juce::Graphics&, juce::Rectangle<float>, float) override;
    juce::Rectangle<float> area() const { return getLocalBounds().toFloat(); }
    float toX (double hz) const { return axis.toX (area(), hz); }
    float toY (double width) const { return juce::jmap ((float) juce::jlimit (0.0, 2.0, width), 0.0f, 2.0f, (float) getHeight() - 34, 58.0f); }
    double cut (double hz) const;
    double toWidth (float y, double hz) const;
    int at (juce::Point<float>) const;
    void remove (int point);
    StereoProcessor& processor;
    Analyser axis;
    openwork::Fft fft { 8192 };
    std::vector<openwork::Complex> work;
    std::vector<double> middle, sides;
    static constexpr int columns = 180;
    std::array<float, columns> wide {};
    std::array<float, 240> line {};
    struct Dot { float x, y; int point; double hz, width; };
    std::vector<Dot> dots;
    double low = 0;
    bool loud = false;
    std::atomic<int> hover { none }, held { none };
    juce::Point<float> grab;
};

class Scope : public Stage
{
public:
    explicit Scope (StereoProcessor& p) : processor (p) {}
    ~Scope() override { leave(); }
    std::atomic<bool> frozen { false };

private:
    void advance (double) override;
    void draw (juce::Graphics&, juce::Rectangle<float>, float) override;
    StereoProcessor& processor;
    static constexpr int trails = 7, dots = 240;
    std::array<std::array<juce::Point<float>, dots>, trails> trail {};
    int newest = 0;
    float zoom = 1, together = 0;
    double both = 0, power = 0;
    bool heard = false;
};

// Match, Mono check and Line up: they listen when asked, and change something once

class Helper : public juce::Component, private juce::Thread
{
public:
    enum Task { nothing = -1, match, check, line };
    Helper (StereoProcessor&, Skin&);
    ~Helper() override;
    void turnTo (Task);
    Task task() const { return now; }
    void advance();
    void listen (int which);
    int listening() const { return hears; }
    void apply();
    void open (const juce::File&);
    bool reading() const { return isThreadRunning(); }
    bool useful() const { return use.isEnabled(); }
    static bool readable (const juce::String& f) { return juce::File (f).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3"); }
    void paint (juce::Graphics&) override;
    void resized() override;
    std::function<void()> changed;

private:
    enum { idle = -1, track, recording };
    void run() override;
    void arrive();
    void refresh();
    void say (const juce::String& s) { if (std::exchange (words, s) != s) repaint(); }
    juce::String result() const;
    StereoProcessor& processor;
    Task now = nothing;
    int hears = idle, from = 0;
    openwork::Listen own, other;
    openwork::stereo::Timing timing;
    openwork::stereo::Curve drawnOver;
    openwork::stereo::Loss loss;
    openwork::stereo::Timing::Result found;
    float widthThen = 0;
    bool heardOwn = false, heardOther = false, heardLine = false, applied = false;
    juce::String name, words, trouble;
    juce::File file;
    std::mutex desk;
    struct Finished { bool any = false, good = false; juce::String name; openwork::Listen::Curve wide {}; } finished;
    openwork::Listen::Curve wanted {}, wide {};
    std::vector<float> a, b;
    Tool ear { "Listen" }, second { "Listen to it here" }, browse { "Open a recording..." }, use { "Draw the curve" }, close { "Close", Skin::Icon::close };
    std::unique_ptr<juce::FileChooser> chooser;
};

class StereoEditor : public Frame, public juce::FileDragAndDropTarget
{
public:
    explicit StereoEditor (StereoProcessor&);
    ~StereoEditor() override { end(); }
    Graph graph;
    Scope scope;
    Helper helper;
    std::array<Tool, 3> tasks { Tool { "Match" }, Tool { "Mono check" }, Tool { "Line up" } };
    Tool flat { "Reset curve" }, hold { "Freeze" }, mono { "Hear mono" }, apart { "Hear sides" };
    bool isInterestedInFileDrag (const juce::StringArray& f) override { return ! f.isEmpty() && Helper::readable (f[0]); }
    void filesDropped (const juce::StringArray&, int, int) override;
    void paint (juce::Graphics&) override;

private:
    void place (juce::Rectangle<int>) override {}
    bool arrange (juce::Rectangle<int>) override;
    void follow() override;
    void moved (double) override { helper.advance(); }
    StereoProcessor& processor;
    std::array<juce::Rectangle<int>, 4> cards;
    juce::Rectangle<int> scopeCard;
};
