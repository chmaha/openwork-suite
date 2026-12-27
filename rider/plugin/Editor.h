#pragma once
#include "Frame.h"
#include "Processor.h"

// The whole piece: loudness before and after, and the change of volume

class Map : public Stage
{
public:
    explicit Map (RiderProcessor& p) : processor (p) {}
    ~Map() override { leave(); }
    void mouseMove (const juce::MouseEvent& e) override { hover = e.position.x; }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { held = false; pressed = false; }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    juce::Point<float> spot (double seconds) const;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; }

private:
    void advance (double) override;
    void draw (juce::Graphics&, juce::Rectangle<float>, float) override;
    struct Place { juce::Rectangle<float> area, lane; };
    static Place places (juce::Rectangle<float>);
    static double reach (const RiderProcessor::View&);
    void drawLive (juce::Graphics&, juce::Rectangle<float>);
    int slotAt (float x, const RiderProcessor::View&) const;
    RiderProcessor& processor;
    RiderProcessor::Marks marks;
    std::vector<RiderProcessor::Past> past;
    int mode = 0;
    bool pressed = false, held = false;
    int slot = 0;
    double from = 0, scale = 6;
    float start = 0;
    std::shared_ptr<const RiderProcessor::View> view;
    int aim = 0;
    double target = 0, ceiling = 0, at = 0, older = -1;
    bool taking = false, reading = false;
    std::atomic<float> hover { -1 };
};

// The four readings. A click on one makes it the aim

static constexpr int slots = openwork::rider::Recorder::each;

class Board : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Board (RiderProcessor& p) : processor (p) {}
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    juce::Rectangle<int> row (int i) const { return rows[(size_t) i]; }
    juce::String verdict() const { return words; }
    bool reached() const { return good; }

private:
    int at (juce::Point<int>) const;
    RiderProcessor& processor;
    std::array<juce::Rectangle<int>, openwork::rider::aims> rows;
    juce::Rectangle<int> box, spread;
    std::shared_ptr<const RiderProcessor::View> view;
    juce::String words;
    bool good = false, known = false;
    int hover = -1;
};

// The single peaks above the ceiling. A click leaves one alone

class Hits : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Hits (RiderProcessor& p) : processor (p) { setTooltip ("Click a peak to leave it alone, and again to turn it down"); }
    void refresh();
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    juce::Rectangle<int> chip (int i) const;

private:
    RiderProcessor& processor;
    std::shared_ptr<const RiderProcessor::View> view;
};

class RiderEditor : public Frame, public juce::FileDragAndDropTarget
{
public:
    explicit RiderEditor (RiderProcessor&);
    ~RiderEditor() override { end(); }
    Map map;
    Board board;
    Hits hits;
    std::array<Tool, 3> modes { Tool { "One volume" }, Tool { "Ride" }, Tool { "Live" } };
    Tool here { "Starts here" }, ear { "Listen" }, browse { "Open the file" }, forget { "Forget" }, drop { "Remove the older end" };
    juce::String story() const { return tale.getText(); }
    juce::Component& dial (const juce::String& id) { return control (id); }
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void paint (juce::Graphics&) override;

private:
    void place (juce::Rectangle<int>) override {}
    bool arrange (juce::Rectangle<int>) override;
    void follow() override;
    void tell();
    RiderProcessor& processor;
    juce::Rectangle<int> side, aims, middle, peaks, happens;
    int laid = -1;
    juce::Label tale;
    std::unique_ptr<juce::FileChooser> chooser;
};
