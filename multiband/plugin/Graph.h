#pragma once
#include "Frame.h"
#include "Processor.h"
#include <mutex>

class Graph : public Stage, private juce::AudioProcessorParameter::Listener
{
public:
    using P = MultibandProcessor;
    enum class Grip { none, node, range, low, high, both, either, body, solo, mute, plus, fresh, line, between, part, hearLow, hearHigh, hearBody, scale, box };
    struct Hit { Grip grip = Grip::none; int band = -1, left = -1, right = -1; };
    using Group = std::array<bool, P::bands>;

    explicit Graph (P&);
    ~Graph() override { watch (-1); leave(); }
    void follow();
    std::function<void()> changed;

    int chosen() const { return selected; }
    bool inGroup (int band) const { return group[(size_t) band]; }
    int picked() const { return (int) std::count (group.begin(), group.end(), true); }
    void choose (int band, bool rest = false);
    void chooseGroup (int lead, Group);
    void chooseRun (int to);
    void chooseAll();

    int add (double hz);
    int between (int left, int right);
    void unsnap (int left, int right);
    void split (int band);
    void remove (int band);
    void removeGroup();
    void apply (P::Field, float);
    void listenTogether();
    void spread();
    bool room() const { return vacant() >= 0; }
    void slopes (juce::Component& under, P::Field);

    void saveBand (const juce::String& name);
    void loadBand (const juce::File&);
    static juce::File shelf() { return store::root().getChildFile ("Bands"); }
    static juce::File usual() { return store::root().getChildFile ("Defaults/Multiband band.xml"); }
    void saveUsual();

    enum class Typed { none, level, centre, range, low, high, name };
    void type (Typed, int band);
    bool typing() const { return entry.what != Typed::none; }
    void finish (bool keep);

    Hit hitAt (juce::Point<float>) const;
    float toX (double hz) const;
    double toHz (float x) const { return analyser.toHz (getLocalBounds().toFloat(), x); }
    float toY (double db) const { return (float) getHeight() * (float) (0.42 - db * per()); }
    double per() const { return 0.412 / reach; }
    void zoom (double lowest, double highest);
    std::pair<double, double> shown() const { return { lowest, highest }; }
    void scales (juce::PopupMenu&);
    juce::Point<float> node (int band) const;
    juce::Point<float> rangeGrip (int band) const;

    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    static constexpr float narrowest = 1.12f, ruler = 26, buttons = 36;
    struct Entry { Typed what = Typed::none; int band = -1; juce::String text; bool fresh = true; };
    struct Look { int selected = -1; Group group {}; Hit over, held; juce::Point<float> mouse; juce::Rectangle<float> box; Entry entry; };
    struct Sight { openwork::multiband::Settings settings; std::array<double, P::bands> moved {}, gain {}; };
    using Values = std::array<std::array<float, P::fields>, P::bands>;

    double rate() const { return processor.getSampleRate() > 0 ? processor.getSampleRate() : 48000; }
    bool used (int band) const { return processor.is (band, P::used); }
    int vacant() const;
    bool joined (int left, int right) const;
    int neighbour (int band, bool above) const;
    std::vector<int> inOrder() const;
    bool gap (double hz, double& low, double& high) const;
    void prepare (int slot, double low, double high);
    void put (int band, const juce::XmlElement&);
    std::unique_ptr<juce::XmlElement> written (int band) const;
    void share();

    void keep();
    void move (int band, P::Field, double value);
    void release();
    void grab (Hit, juce::Point<float>);
    void shift (double times, bool snaps);
    void widen (double times);
    void fit (double db);
    static float along (P::Field, float from, float to, float own);
    void watch (int band);
    void parameterValueChanged (int index, float) override;
    void parameterGestureChanged (int index, bool starting) override;

    void menu (int band);
    void background();
    void advance (double passed) override;
    void draw (juce::Graphics&, juce::Rectangle<float>, float scale) override;
    void drawBackdrop (float scale);
    void drawBand (juce::Graphics&, int band);
    void drawGrips (juce::Graphics&);
    void drawNodes (juce::Graphics&);
    void drawButtons (juce::Graphics&);
    void drawHearing (juce::Graphics&);
    void drawReadout (juce::Graphics&, juce::Point<float> at, int band) const;
    void drawEntry (juce::Graphics&) const;
    juce::Path line (const std::function<double (double)>&) const;

    P& processor;
    Analyser before { 20 }, analyser { 20 }, aside { 20 };
    std::atomic<double> lowest { 20 }, highest { 22000 };
    std::atomic<int> reach { 20 }, shows { 3 };
    std::atomic<bool> keeps { false };
    int selected = -1, watched = -1, sharing = P::fields;
    bool idle = false;
    Group group {}, spreading {};
    Values start {};
    std::vector<std::pair<int, P::Field>> touched;
    juce::uint32 wheeled = 0, pressed = 0;
    Hit over, held;
    juce::Point<float> origin, mouse;
    juce::Rectangle<float> box;
    int axis = 0, later = 0;
    double floor = 20, ceiling = 20000, startPer = 0.02, startLowest = 20, startHighest = 22000;
    Entry entry;
    std::mutex guard;
    Look shared, now;
    Sight sight;
    juce::Path input, result, outside;
    juce::Image backdrop;
    std::array<double, 3> drawn {};
};
