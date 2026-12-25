#pragma once
#include "Keys.h"
#include "Processor.h"
#include "Skin.h"
#include "Stage.h"
#include <mutex>
#include <juce_dsp/juce_dsp.h>

struct Overlay
{
    struct Mark { double hz = 0; float level = 0; int state = 0; bool note = false; };
    bool on = false, heardAny = false, band = false;
    std::array<float, 169> heard {}, level {}, spread {};
    double low = 0, high = 0, lowCut = 0, highCut = 0;
    bool lowOn = false, highOn = false;
    std::vector<Mark> marks;
    int pick = -1;
};

class Graph : public Stage, private juce::AudioProcessorParameter::Listener
{
public:
    using Group = std::array<bool, openwork::eq::maxBands>;
    enum class Part { none, frame, power, solo, kind, hz, level, width, kill, more };
    struct Layout { juce::Rectangle<float> box; std::vector<std::pair<Part, juce::Rectangle<float>>> parts; };
    explicit Graph (EqProcessor&);
    ~Graph() override { close(); watch (-1); leave(); }
    void follow();
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void choose (int band);
    void remove (int band);
    void removeGroup();
    void copy() const;
    void paste();
    void selectAll();
    void step (int by);
    void apply (EqProcessor::Field, float);
    void makeMoving (bool narrow);
    void makeStill();
    bool canSplit() const;
    void split (openwork::eq::Place, openwork::eq::Place);
    void focusLost (FocusChangeType) override;
    juce::Point<float> marker (int band) const;
    Layout layout (int band, juce::Point<float> at) const;
    int typing() const { return entry.part == Part::none ? -1 : (int) entry.part; }
    bool inGroup (int band) const { return band >= 0 && group[(size_t) band]; }
    bool frozen = false, sketching = false;
    bool rests() const { return resting; }
    static std::vector<float> smoothed (const std::vector<float>& stroke);
    juce::String noteName (double hz) const;
    double lowEdge() const { return from; }
    double highEdge() const { return to; }
    double toHertz (float x) const { return toHz (x); }
    int peaksFound() { const std::lock_guard lock (guard); return (int) peaks.size(); }
    juce::Point<float> peakSpot (int i) { const std::lock_guard lock (guard); return { toX (peaks[(size_t) i].hz), toLevel (peaks[(size_t) i].level) }; }
    juce::Point<float> handle (int band) const;
    juce::Point<float> onLine (float x) const;
    int chosen() const { return selected; }
    bool quiet() const { return drag == Drag::none; }
    bool restChosen() const { return restPicked; }
    void chooseRest (bool);
    juce::Point<float> restSpot() const;
    juce::String restCovers() const;
    std::function<void()> changed;
    void overlay (Overlay o) { smart = std::move (o); show(); }
    juce::Point<float> markSpot (int i) const { return { toX (smart.marks[(size_t) i].hz), toHeard (smart.marks[(size_t) i].level) - 18 }; }
    juce::Point<float> boundSpot (bool low) const { return { toX (low ? smart.low : smart.high), (float) getHeight() * 0.86f }; }
    std::function<void (bool, double)> boundMoved;
    std::function<void (int)> marked;
    std::vector<int> adopt (const std::vector<openwork::eq::Band>&);

private:
    using Spectrum = std::vector<float>;
    struct Peak { double hz = 0, q = 1; float level = 0; };
    static constexpr double lowest = 10, highest = 30000;

    float toX (double hz) const { return (float) (std::log (hz / from) / std::log (to / from) * getWidth()); }
    double toHz (float x) const { return from * std::pow (to / from, x / getWidth()); }
    float toY (double db) const { return (float) (getHeight() * (0.5 - db / (2 * span))); }
    double toDb (float y) const { return (0.5 - y / getHeight()) * 2 * span; }
    double rate() const { return processor.getSampleRate() > 0 ? processor.getSampleRate() : 48000; }
    int bandAt (juce::Point<float>) const;
    enum class Drag { none, bound, pending, dots, q, range, edge, value, solo, lasso, scale, sketch };
    struct Entry { Part part = Part::none; juce::String text; bool fresh = true; };
    static float along (EqProcessor::Field, float from, float to, float own);
    int vacant (int from = 0) const;
    int add (openwork::eq::Shape, double hz, double gain);
    int addMoving (openwork::eq::Shape, double hz, double range, bool narrow);
    int create (juce::Point<float>, bool moving, bool narrow);
    void chooseGroup (int lead, const Group&);
    void selectRun (int to);
    void keep();
    void open (int lead, std::vector<EqProcessor::Field>, bool alone = false, bool fresh = true);
    void pull (EqProcessor::Field, float);
    void close();
    void watch (int band);
    void parameterValueChanged (int index, float) override;
    void parameterGestureChanged (int index, bool starting) override;
    void choices (juce::PopupMenu&, EqProcessor::Field);
    void pop (juce::PopupMenu&);
    void nextShape();
    void nextSlope (int by, bool round);
    int markerAt (juce::Point<float>) const;
    int areaAt (juce::Point<float>) const;
    Part partAt (juce::Point<float>) const;
    EqProcessor::Field fieldOf (Part) const;
    double liftOf (int band, double hz) const;
    void startDots (int band);
    void press (Part, const juce::MouseEvent&);
    void type (Part);
    void finish (bool use);
    bool write (const juce::KeyPress&);
    bool used (int band) const { return processor.value (band, EqProcessor::on) > 0.5f; }
    void background();
    void set (int band, EqProcessor::Field, float);
    void menu();
    void look (juce::Point<float>);
    void show();
    void advance (double passed) override;
    void draw (juce::Graphics&, juce::Rectangle<float>, float scale) override;
    void measure();
    void drawRest (juce::Graphics&) const;
    void pullRest (float y);
    void analyse (const Tap&, const Tap*, Spectrum&, double passed);
    void resolve (int order);
    double levelAt (const Spectrum&, double hz) const;
    float toLevel (double db) const;
    juce::Path trace (const Spectrum&) const;
    void findPeaks();
    int peakAt (juce::Point<float>) const;
    void drawKeys (juce::Graphics&, bool base) const;
    void drawPeaks (juce::Graphics&) const;
    void drawPreview (juce::Graphics&) const;
    float foot() const { return (float) getHeight() - 26; }
    double nearestNote (double hz) const;
    void zoom (double lower, double upper);
    void sketchTo (juce::Point<float> from, juce::Point<float> to);
    void settle();
    void flow (double passed);
    void drawInk (juce::Graphics&) const;
    float melted() const { const float t = 1 - melt; return 1 - t * t * t; }
    void scaleMenu();
    bool keys() const { return processor.view ("keys", 0) != 0; }
    std::vector<std::pair<openwork::eq::Place, float>> linesAt (float x) const;
    static openwork::eq::Shape shapeAt (double hz);
    static openwork::eq::Shape shapeOnLine (double hz);
    void drawBackdrop (float scale);
    int edgeAt (juce::Point<float>) const;
    void drawRange (juce::Graphics&) const;
    void drawSmart (juce::Graphics&, bool behind) const;
    float toHeard (double db) const { return (float) (getHeight() * (0.5 - db / 56)); }
    bool grabSmart (juce::Point<float>);
    void drawPanel (juce::Graphics&) const;

    EqProcessor& processor;
    std::pair<juce::Point<float>, juce::uint32> madeAt { { -100, -100 }, 0 };
    double soloFrom = 0;
    struct Scene
    {
        int selected = -1, dragged = -1, hovered = -1;
        float ghost = -1;
        Group group {};
        juce::Rectangle<float> lasso;
        int panel = -1;
        juce::Point<float> panelAt;
        Part part = Part::none;
        Entry entry;
        int listen = -1;
        bool frozen = false, before = true, after = true;
        int speed = 1, range = 90, tilt = 45, span = 0, order = 13;
        bool outside = false, keys = false, grabs = true, previews = true, sketching = false, holding = false;
        juce::Point<float> pointer { -1, -1 };
        int peak = -1;
        openwork::eq::Place line = openwork::eq::Place::stereo;
        std::vector<float> stroke;
        Group born {};
        Overlay smart {};
    };
    Overlay smart;
    mutable std::mutex guard;
    Scene shared, scene;
    int selected = -1, dragged = -1, hovered = -1, edge = -1;
    float ghost = -1;
    Group group {}, held {}, spread {}, before {};
    std::array<std::array<float, EqProcessor::fields>, openwork::eq::maxBands> start {};
    std::vector<EqProcessor::Field> opened, turning;
    Drag drag = Drag::none;
    Part part = Part::none;
    Entry entry;
    juce::Point<float> panelAt;
    int panel = -1, leader = 0, target = -1, lock = 0, watched = -1, sharing = EqProcessor::fields, soloed = -1, turned = -1;
    juce::uint32 pressed = 0, wheeled = 0;
    float notches = 0;
    juce::Rectangle<float> lasso;
    std::atomic<double> span { 14.4 };
    double backdropSpan = 0, wantedSpan = 14.4;
    std::atomic<double> from { lowest }, to { highest };
    double backdropFrom = 0, backdropTo = 0;
    int backdropLook = -1, length = 0;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> hann, one, two;
    std::vector<juce::dsp::Complex<float>> work, bins;
    Spectrum pre, post, rest, side;
    double sincePeaks = 0;
    double rested = 0;
    std::atomic<bool> resting { false };
    juce::Point<float> restAt;
    void rests (double passed);
    void startSketch (juce::Point<float>);
    std::vector<Peak> peaks;
    std::vector<double> total, restLine;
    std::array<openwork::eq::Band, openwork::eq::maxBands> restBands;
    std::array<std::vector<float>, 5> restWeight;
    double restRate = 0;
    std::atomic<bool> restPicked { false }, restOver { false };
    bool restHeld = false;
    std::array<std::vector<double>, 4> placed;
    std::array<std::atomic<bool>, 4> places {};
    juce::Point<float> pointer { -1, -1 }, last, wheeledAt;
    float slid = 0;
    double lifted = 0, scaleFrom = lowest, scaleTo = highest;
    int peak = -1;
    openwork::eq::Place line = openwork::eq::Place::stereo;
    std::vector<float> stroke;
    int strokeWay = 0, strokeStart = 0;
    Grip grip;
    Group born {};
    std::vector<float> ink;
    int inkStart = 0;
    float wet = 0, melt = 1;
    bool sticky = false;
    Part turnedOver = Part::none;
    std::vector<std::vector<double>> single;
    juce::Image backdrop;
};
