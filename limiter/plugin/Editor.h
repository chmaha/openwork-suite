#pragma once
#include "Frame.h"
#include "Processor.h"

class Display : public Stage, public juce::SettableTooltipClient
{
public:
    explicit Display (LimiterProcessor&);
    ~Display() override { leave(); }
    void follow();
    double position() const { return clock; }
    int marked() const { return pinned; }
    float across (int moment) const;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    float place (float db) const { return juce::jmap (juce::jlimit (bottom.load(), 3.0f, db), bottom.load(), 3.0f, (float) getHeight(), 0.0f); }
    std::atomic<float> bottom { -36 };
    int labels() const { return named; }

private:
    void advance (double passed) override;
    void draw (juce::Graphics&, juce::Rectangle<float>, float) override;
    bool near (float y) const { return std::abs (y - place (processor.value ("ceiling"))) < 9; }
    LimiterProcessor& processor;
    void menu();
    void mark (int width);
    Moment read (int moment) const;
    int moments() const { return (int) shown.size() * each; }
    std::vector<Moment> shown, kept;
    struct Peak { int at; float down; };
    std::vector<Peak> marks;
    int each = 1, first = 0;
    bool whole = false;
    std::atomic<int> zero { 0 }, named { 0 };
    std::atomic<bool> marking { true };
    float strongest = 0, start = 0, wide = 2;
    std::atomic<double> clock { 0 };
    double hold = 0;
    std::atomic<bool> held { false };
    std::atomic<int> seconds { 10 }, pinned { -1 };
    std::atomic<float> aim { -14 };
    int total() const { return juce::jmin (seconds * Trace::perSecond, Trace::size - 2048); }
};

class Meters : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Meters (LimiterProcessor&);
    void refresh (double passed);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    juce::Rectangle<int> row (int i) const { return rows[(size_t) i]; }
    std::pair<float, float> scale() const;
    static float height (int kind, float db);
    static std::vector<std::pair<float, juce::String>> ticks (int kind);
    float shownPeak (int channel) const { return level[(size_t) channel]; }
    float shownFirm (int channel) const { return firm[(size_t) channel]; }

private:
    void menu();
    float reading (int row) const;
    LimiterProcessor& processor;
    Tool restart { "Restart" }, pause { "Pause" };
    std::array<juce::Rectangle<int>, 6> rows;
    juce::Rectangle<int> bars;
    std::array<float, Speakers::most> level = quiet(), hold = level, firm = level, cut {}, deep {};
    static std::array<float, Speakers::most> quiet() { std::array<float, Speakers::most> a; a.fill (-80); return a; }
    size_t many = 2;
    float peak = -100, down = 0;
};

class Target : public juce::Component
{
public:
    explicit Target (LimiterProcessor&);
    void refresh();
    void resized() override;
    void ask();

private:
    void menu();
    LimiterProcessor& processor;
    Tool choice { "Target" }, match { "Match" };
    std::unique_ptr<juce::AlertWindow> box;
};

class Advisor;
class Row;
class Panel;

class LimiterEditor : public Frame, public juce::FileDragAndDropTarget
{
public:
    explicit LimiterEditor (LimiterProcessor&);
    ~LimiterEditor() override;
    Display display;
    void advise (bool);
    bool advising() const { return smart.getToggleState(); }
    Advisor& helper() { return *advisor; }
    void openStage (int kind);
    int stage() const { return opened; }
    Panel& settings() { return *panel; }
    Row& chain() { return *row; }
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    void place (juce::Rectangle<int>) override {}
    bool arrange (juce::Rectangle<int>) override;
    void moved (double passed) override;
    void follow() override;
    juce::String note() override;
    LimiterProcessor& processor;

public:
    Meters meters;

private:
    Target target;
    Tool smart { "Smart" };
    int opened = -1;
    std::unique_ptr<Advisor> advisor;
    std::unique_ptr<Row> row;
    std::unique_ptr<Panel> panel;
};
