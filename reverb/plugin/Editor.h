#pragma once
#include "Frame.h"
#include "Hall.h"
#include "Keys.h"
#include "Match.h"
#include "Processor.h"
#include "Acoustics.h"
#include "Suggest.h"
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
    void flip();
    void nextShape();
    void nextSlope();
    void selectRun (int band);
    juce::Point<float> beside (int band) const { return handle (scene (processor.settings()), 1 - mode, band); }
    juce::Point<float> onLine (float x) const;
    void options (P::Field, juce::Component& under);
    void options (juce::PopupMenu&, P::Field);
    void putAll (P::Field, float);
    void mouseMove (const juce::MouseEvent& e) override { look (e.position); }
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    std::function<void()> changed, typed, asked;

private:
    using Set = std::array<bool, P::bands>;
    struct Scene { openwork::reverb::Shape decay; std::array<openwork::eq::Design, 2 * P::bands> one; std::array<bool, 2 * P::bands> on, there; };
    struct Look { int mode = 0, selected = -1, dragged = -1, hovered = -1; float ghost = -1; Set group {}; juce::Rectangle<float> lasso; int tail = 1; bool keys = false; int tuning = 440, far = -1; float farGhost = -1; int music = 0; };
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
    int bandAt (juce::Point<float>, int graph) const;
    int areaAt (juce::Point<float>) const;
    float lineAt (juce::Point<float>, int graph) const;
    float foot() const { return (float) getHeight() - 26; }
    bool snaps() const { return processor.view ("keys", 0) != 0; }
    double tuning() const { return processor.view ("tuning", 440); }
    void begin (int band);
    void scaleMenu();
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
    Analyser first, last;
    juce::Path firstLine, lastLine;

    int mode = 0, selected = -1, hovered = -1, dragged = -1;
    float ghost = -1, farGhost = -1;
    int far = -1, pending = -1, lock = 0;
    int tail = 1;
    bool turning = false;
    Set group {}, before {};
    std::array<float, P::bands> startX {}, startY {};
    std::array<double, P::bands> startGain {}, startQ {};
    juce::Point<float> origin;
    juce::Rectangle<float> lasso;

    std::atomic<int> span { 24 };
    juce::uint32 wheeled = 0;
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
    int backdropMode = -1, backdropSpan = 0, backdropKeys = 0;
};

class ReverbEditor : public Frame, public juce::FileDragAndDropTarget
{
public:
    explicit ReverbEditor (ReverbProcessor&);
    ~ReverbEditor() override { quit = true; pool.removeAllJobs (true, 10000); end(); }
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void match (const juce::File&);
    bool matching() const { return working; }
    juce::String told() const { return message; }
    Curves curves;
    Slim slim;
    Suggest suggest;
    Acoustics acoustics;
    Tool room { "Room" };
    Hall hall;

private:
    void place (juce::Rectangle<int>) override {}
    bool arrange (juce::Rectangle<int>) override;
    void follow() override;
    void moved (double passed) override { slim.feed (base, passed); suggest.advance(); acoustics.advance(); }
    juce::String note() override { if (working) return "Listening to " + matched + "   " + juce::String (juce::jlimit (0, 100, percent.load())) + " %"; if (message.isNotEmpty()) return message; if (const double r = base.value ("rate"); std::abs (r - 100) > 0.5) return "Lasts " + base.tree.getParameter ("rate")->getCurrentValueAsText() + " of Decay: " + juce::String (base.value ("decay") * r / 100, 2) + " s"; const int s = base.pick ("style"); return s == 0 ? "Dense and smooth. A good place to start." : s == 1 ? "Grainy, warm and drifting. Movement sets how much." : "Bright and dense at once. Good on voices and drums."; }
    void paint (juce::Graphics&) override;
    ReverbProcessor& processor;
    Tool decay { "Decay" }, tone { "Tone" }, remove { "Remove" }, tail { "Analyser" }, keys { "Keys" }, shape { "Bell" }, slope { "12 dB/oct" }, where { "Stereo" };
    bool following = false;
    void hold (bool down);
    struct Hold : juce::MouseListener
    {
        explicit Hold (ReverbEditor& e) : editor (e) {}
        void mouseDown (const juce::MouseEvent&) override { editor.hold (true); }
        void mouseUp (const juce::MouseEvent&) override { editor.hold (false); }
        ReverbEditor& editor;
    } holder { *this };
    juce::uint32 pressed = 0;
    bool wasFrozen = false;
    Tool clean { "Clean" }, vintage { "Vintage" }, plate { "Plate" }, levelPage { "More" }, lock { "Lock mix" }, fit { "Match" };
    void askToMatch();
    void collect();
    juce::ThreadPool pool { juce::ThreadPoolOptions().withNumberOfThreads (1) };
    std::atomic<bool> quit { false }, ready { false };
    std::atomic<int> percent { 0 };
    openwork::reverb::Matched found;
    bool working = false;
    juce::String matched, message;
    juce::uint32 told_ = 0;
    std::unique_ptr<juce::FileChooser> chooser;
    std::array<juce::Label, 4> names;
    Value hertz, amount, q;
    std::vector<int> dividers;
};
