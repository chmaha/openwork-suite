#pragma once
#include "Around.h"
#include "Base.h"
#include "Browser.h"
#include "Library.h"
#include "Stage.h"
#include "Title.h"
#include "Trial.h"
#include <complex>

class Levels : public juce::Component, public juce::SettableTooltipClient
{
public:
    Levels (Base&, bool showsChange);
    void refresh (double passed);
    void paint (juce::Graphics&) override;
    void resized() override { match.setBounds (getWidth() - 86, flat() ? (getHeight() - 28) / 2 : getHeight() - 44, 70, 28); }
    void mouseDown (const juce::MouseEvent&) override;
    bool flat() const { return getWidth() > 3 * getHeight(); }
    static void scales (juce::PopupMenu&, Base&);
    Tool match { "Match" };

private:
    struct Row { const char* name; juce::String text; const char* unit; bool alarm; };
    std::vector<Row> rows() const;
    void lay (juce::Graphics&);
    Base& base;
    bool showsChange;
    float change = 0;
    void bars (juce::Graphics&, const std::function<juce::Rectangle<float> (size_t bar)>& place, const std::function<float (float db)>& at, bool across) const;
    std::array<float, 2 * Speakers::most> level = quiet(), hold = level;
    static std::array<float, 2 * Speakers::most> quiet() { std::array<float, 2 * Speakers::most> a; a.fill (-80); return a; }
    size_t many = 2;
};

class History
{
public:
    explicit History (Base& b) : base (b) {}
    void follow() { seconds = base.view ("seconds", 10); }
    void advance (double passed, float width);
    void draw (juce::Graphics&, juce::Rectangle<float>, bool raises, juce::Colour in, juce::Colour out, float depth = 60, bool lit = false);
    static float toY (juce::Rectangle<float> area, double db, double depth = 60) { return (float) juce::jmap (db, -depth, 0.0, (double) area.getBottom(), (double) area.getY()); }
    std::vector<Moment> shown;
    float start = 0, wide = 2, strongest = 0;

private:
    Base& base;
    std::vector<Moment> kept;
    double hold = 0, clock = 0;
    std::atomic<int> seconds { 10 };
};

class Analyser
{
public:
    explicit Analyser (double lowest = 20) : from (lowest) {}
    void view (double lowest, double highest) { from = lowest; to = highest; }
    void set (int newOrder, float newTilt, float newSpeed) { order = juce::jlimit (11, 14, newOrder); tilt = newTilt; speed = newSpeed; }
    void advance (const Tap&, double passed, bool keep = false);
    juce::Path path (juce::Rectangle<float>, double rate, bool closed, float low = -84, float high = 0) const;
    float toX (juce::Rectangle<float> a, double hz) const { return a.getX() + (float) (std::log (hz / from) / std::log (to / from) * a.getWidth()); }
    double toHz (juce::Rectangle<float> a, float x) const { return from * std::pow (to / from, (x - a.getX()) / a.getWidth()); }
    void grid (juce::Graphics&, juce::Rectangle<float>) const;

private:
    std::atomic<double> from, to { 22000 };
    std::atomic<int> order { 12 };
    std::atomic<float> tilt { 4.5f }, speed { 1 };
    std::vector<std::complex<double>> work;
    std::vector<float> smooth;
};

class Value : public juce::Label
{
public:
    explicit Value (Base& b) : base (b) { setEditable (false, true); setJustificationType (juce::Justification::centredLeft); setFont (Skin::font (14, Skin::bold)); setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }
    void bind (const juce::String& parameter) { id = parameter; getProperties().set ("parameter", id); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void textWasEdited() override;
    void editorShown (juce::TextEditor*) override;
    std::function<void (bool back)> next;

private:
    struct Tab : juce::KeyListener
    {
        explicit Tab (Value& v) : value (v) {}
        bool keyPressed (const juce::KeyPress&, juce::Component*) override;
        Value& value;
    };
    Tab tab { *this };
    Base& base;
    juce::String id;
    float from = 0;
    Grip grip;
    bool dragging = false;
};

class Slim : public juce::Component, public juce::SettableTooltipClient
{
public:
    void feed (Base&, double passed);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void hide (bool on) { if (base != nullptr) base->show ("slimhidden", on ? 1 : 0); }
    float shown() const { return level[0]; }
    static constexpr int head = 18, wide = 42;

private:
    std::array<float, Speakers::most> level = [] { std::array<float, Speakers::most> a; a.fill (-80); return a; }();
    size_t many = 2;
    float peak = -100, depth = 60;
    bool hidden = false;
    Base* base = nullptr;
};

class Frame;

class Shell;

class Learner : public juce::Component
{
public:
    explicit Learner (Frame& f) : frame (f) { addAndMakeVisible (done); }
    void paint (juce::Graphics&) override;
    void resized() override { done.setBounds (banner().removeFromRight (76).withSizeKeepingCentre (64, 28)); }
    bool hitTest (int x, int y) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    Tool done { "Done" };

private:
    juce::Rectangle<int> banner() const { return getLocalBounds().withTrimmedTop (62).withHeight (44).withSizeKeepingCentre (620, 44); }
    Frame& frame;
};

class Frame : public juce::AudioProcessorEditor, protected juce::Timer
{
public:
    struct Item { const char* id; const char* name; const char* help; int tint, page; enum Spot { usual, left, row, steps } spot = usual; };
    struct Brief : juce::MouseListener { void mouseUp (const juce::MouseEvent&) override; } brief;
    Frame (Base&, juce::String purpose, juce::StringArray pages, std::vector<Item>, bool showsChange = true, bool showsTime = true);
    ~Frame() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick (double passed = 0.025) { timerCallback(); frame (passed); }
    void turnTo (int page);
    void bind (const juce::String& prefix);
    void learn (bool);
    bool learning() const { return learner.isVisible(); }
    using Spots = std::vector<std::pair<juce::String, juce::Rectangle<int>>>;
    Spots spots() const;
    juce::String oneBand (const juce::String& id) const { return id.startsWithChar ('*') ? prefix + id.substring (1) : id; }
    void gather (const juce::Component& from, Spots& into) const;
    void browse();
    void enlarge();
    bool compact() const { return slim.x > 0 && owner == nullptr && base.view ("compact", 0) != 0; }
    void setCompact (bool);
    void shrink();
    Frame* large() const { return big.get(); }
    void rescale (double);
    double scaling() const { return own; }
    juce::Point<int> shape() const { return compact() ? slim : usual; }
    bool isLoose() const { return loose; }
    static double startScale (juce::Rectangle<int> area, int width, int height);
    bool keyPressed (const juce::KeyPress&) override;
    void midiMenu();
    void presetMenu();
    void bypassMenu();
    void sizeMenu();
    Around* speakers() const { return around.get(); }
    Trial* blind() const { return trial.get(); }
    Base& base;
    Browser browser;
    Library& library;
    Title title;

protected:
    using Tree = juce::AudioProcessorValueTreeState;
    virtual void place (juce::Rectangle<int>) = 0;
    virtual void follow() {}
    virtual void moved (double) {}
    virtual juce::String note() { return {}; }
    virtual bool arrange (juce::Rectangle<int>) { return false; }
    virtual void header (juce::Rectangle<int>&) {}
    virtual void take (Frame&) {}
    void set (const juce::String& id, juce::Rectangle<int>);
    void show (const juce::String& id, bool);
    void begin (int width, int height, int leastWidth = 1040, int leastHeight = 580);
    void end();
    void add (Stage& s) { stages.push_back (&s); addAndMakeVisible (s); }
    juce::Component& control (const juce::String& id);
    void trade (const juce::String& first, const juce::String& second);
    void briefly (std::initializer_list<const char*> ids);
    bool alone() const { return base.getMainBusNumOutputChannels() < 2; }
    void enable (const juce::String& id, bool on) { control (id).setEnabled (on); }
    void ring (const juce::String& id, float value, const char* kind = "level");
    virtual bool touched (int) const { return false; }
    Skin skin;
    Levels levels;
    juce::Rectangle<int> strip, dock;
    juce::Label notes;
    juce::OwnedArray<Tool> pages;
    Tool span { "10 s" };
    bool showsAll = false, bare = false, loose = false;
    juce::Point<int> slim;


private:
    struct Trade { juce::String a, b; float from = 0, other = 0; };
    std::vector<std::unique_ptr<Trade>> trades;
    struct Control
    {
        Item item;
        std::unique_ptr<juce::Component> body;
        juce::Label label;
        std::unique_ptr<Tree::SliderAttachment> slider;
        std::unique_ptr<Tree::ComboBoxAttachment> box;
        std::unique_ptr<Tree::ButtonAttachment> button;
    };
    void link (Control&);
    void timerCallback() override;
    void frame (double passed);
    juce::String prefix;
    std::vector<std::unique_ptr<Control>> controls;
    std::vector<Stage*> stages;
    Tool undo { "Undo", Skin::Icon::undo }, redo { "Redo", Skin::Icon::redo }, bypass { "Bypass", Skin::Icon::power }, back { "Previous preset", Skin::Icon::back }, next { "Next preset", Skin::Icon::next };
    Tool sideA { "A" }, sideB { "B" }, copy { "Copy A to B", Skin::Icon::next }, preset { "Default" }, midi { "MIDI" }, size { "Window size", Skin::Icon::size }, away { "Full screen is on. Click here to come back" };
    struct Screen : juce::Component { void paint (juce::Graphics& g) override { g.fillAll (Skin::night); } };
    juce::String scaleKey() const;
    double screenScale() const;
    juce::Rectangle<int> screenArea() const;
    void fill();
    juce::Rectangle<int> room() const;
    std::unique_ptr<Around> around;
    std::unique_ptr<Trial> trial;
    void surround();
    Learner learner { *this };
    std::unique_ptr<Screen> screenWindow;
    std::unique_ptr<Frame> big;
    juce::Component::SafePointer<Frame> owner;
    Shell* shell = nullptr;
    friend class Shell;
    juce::String zoomKey() const;
    void remember();
    store::Settings everywhere { "Suite" };
    juce::Point<int> usual, least;
    double own = 1;
    bool begun = false;
    std::unique_ptr<Tree::ButtonAttachment> bypassLink;
    juce::TooltipWindow tips { nullptr, 600 };
    int shownPage = -1, shownSpeakers = 0;
    bool showsTime;
    double seen = 0;
    juce::VBlankAttachment screen { this, [this] (double now) { frame (seen > 0 ? juce::jlimit (0.0, 0.25, now - seen) : 0); seen = now; } };
};

class Shell : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Shell (Base&);
    ~Shell() override;
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (Skin::night); }
    void refit();
    void settle();
    Frame& inside() const { return *frame; }

private:
    struct Limits : juce::ComponentBoundsConstrainer
    {
        void resizeStart() override { setFixedAspectRatio (ratio); }
        void resizeEnd() override { setFixedAspectRatio (0); }
        double ratio = 0;
    } limits;
    void timerCallback() override { settle(); }
    void lay();
    std::unique_ptr<Frame> frame;
    juce::Point<int> rested, refused;
    bool busy = false;
};
