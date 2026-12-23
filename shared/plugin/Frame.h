#pragma once
#include "Base.h"
#include "Library.h"
#include "Stage.h"
#include "Title.h"
#include <complex>

class Levels : public juce::Component
{
public:
    Levels (Base&, bool showsChange);
    void refresh (double passed);
    void paint (juce::Graphics&) override;
    void resized() override { match.setBounds (getWidth() - 86, getHeight() - 44, 70, 28); }
    void mouseDown (const juce::MouseEvent&) override { base.restartMeters(); }
    Tool match { "Match" };

private:
    Base& base;
    bool showsChange;
    std::array<float, 4> level { -80, -80, -80, -80 }, hold = level;
};

class History
{
public:
    explicit History (Base& b) : base (b) {}
    void follow() { seconds = base.view ("seconds", 10); }
    void advance (double passed, float width);
    void draw (juce::Graphics&, juce::Rectangle<float>, bool raises, juce::Colour in, juce::Colour out);
    static float toY (juce::Rectangle<float> area, double db) { return (float) juce::jmap (db, -60.0, 0.0, (double) area.getBottom(), (double) area.getY()); }
    std::vector<Moment> shown;
    float start = 0, wide = 2, strongest = 0;

private:
    Base& base;
    double hold = 0, clock = 0;
    std::atomic<int> seconds { 10 };
};

class Analyser
{
public:
    static constexpr int order = 12, length = 1 << order;
    explicit Analyser (double lowest = 20) : from (lowest) {}
    void advance (const Tap&, double passed);
    juce::Path path (juce::Rectangle<float>, double rate, bool closed, float low = -84, float high = 0) const;
    float toX (juce::Rectangle<float> a, double hz) const { return a.getX() + (float) (std::log (hz / from) / std::log (22000 / from) * a.getWidth()); }
    double toHz (juce::Rectangle<float> a, float x) const { return from * std::pow (22000 / from, (x - a.getX()) / a.getWidth()); }
    void grid (juce::Graphics&, juce::Rectangle<float>) const;

private:
    double from;
    std::vector<std::complex<double>> work = std::vector<std::complex<double>> ((size_t) length);
    std::vector<float> smooth = std::vector<float> ((size_t) length / 2, -120.0f);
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

class Frame : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    struct Item { const char* id; const char* name; const char* help; int tint, page; bool left = false; };
    Frame (Base&, juce::String purpose, std::vector<Preset>, juce::StringArray pages, std::vector<Item>, bool showsChange = true, bool showsTime = true);
    ~Frame() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick (double passed = 0.025) { timerCallback(); frame (passed); }
    void turnTo (int page);
    void bind (const juce::String& prefix);
    Library library;

protected:
    using Tree = juce::AudioProcessorValueTreeState;
    virtual void place (juce::Rectangle<int>) = 0;
    virtual void follow() {}
    virtual void moved (double) {}
    virtual juce::String note() { return {}; }
    virtual bool arrange (juce::Rectangle<int>) { return false; }
    void set (const juce::String& id, juce::Rectangle<int>);
    void show (const juce::String& id, bool);
    void begin (int width, int height, int leastWidth = 1040, int leastHeight = 580);
    void end() { stopTimer(); }
    void add (Stage& s) { stages.push_back (&s); addAndMakeVisible (s); }
    juce::Component& control (const juce::String& id);
    void enable (const juce::String& id, bool on) { control (id).setEnabled (on); }
    Base& base;
    Skin skin;
    Title title;
    Levels levels;
    juce::Rectangle<int> strip, dock;
    juce::Label notes;
    juce::OwnedArray<Tool> pages;

private:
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
    Tool span { "10 s" }, sideA { "A" }, sideB { "B" }, preset { "Default" };
    std::unique_ptr<Tree::ButtonAttachment> bypassLink;
    juce::TooltipWindow tips { nullptr, 600 };
    int shownPage = -1;
    bool showsTime;
    double seen = 0;
    juce::VBlankAttachment screen { this, [this] (double now) { frame (seen > 0 ? juce::jlimit (0.0, 0.25, now - seen) : 0); seen = now; } };
};
