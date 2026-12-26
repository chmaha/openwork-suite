#pragma once
#include "Frame.h"
#include "Processor.h"

class DeskSkin : public Skin
{
public:
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Slider::SliderLayout getSliderLayout (juce::Slider&) override;
    juce::Font getLabelFont (juce::Label& l) override { return dynamic_cast<juce::Slider*> (l.getParentComponent()) != nullptr ? font (12.5f) : Skin::getLabelFont (l); }
};

// The curve on the bridge

class Curve : public Stage, public juce::SettableTooltipClient
{
public:
    explicit Curve (StripProcessor&);
    ~Curve() override { leave(); }
    juce::Point<float> grip (int which) const;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { over = -1; }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    static constexpr int grips = openwork::strip::bands;

private:
    void advance (double passed) override;
    void draw (juce::Graphics&, juce::Rectangle<float>, float) override;
    bool shows (int which) const;
    int grabAt (juce::Point<float>) const;
    juce::String along (int which) const;
    juce::String up (int which) const;
    void gesture (bool begins);
    float toY (double db) const { return (float) getHeight() * (0.5f - (float) db / 40); }
    StripProcessor& processor;
    Analyser heard;
    openwork::strip::Equaliser drawn;
    double drawnRate = 0;
    static constexpr int points = 360;
    std::array<std::array<float, points>, openwork::strip::bands> part {};
    std::array<float, points> whole {};
    std::atomic<int> over { -1 };
    int held = -1;
    juce::Point<float> from;
    float across = 0, high = 0;
};

class Needles : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Needles (StripProcessor&);
    void refresh (double passed, float gate, float comp);
    float reading (int which) const { return at[(size_t) which]; }
    void paint (juce::Graphics&) override;
    void resized() override { match.setBounds (words().removeFromBottom (28)); }
    void mouseDown (const juce::MouseEvent&) override;
    Tool match { "Match loudness" };

private:
    juce::Rectangle<int> words() const { return getLocalBounds().reduced (14, 13).removeFromRight (148); }
    void meter (juce::Graphics&, juce::Rectangle<float>, float value, bool reduces, const juce::String& name) const;
    StripProcessor& processor;
    std::array<float, 2> at { -40, -40 };
    std::array<openwork::strip::Needle, 2> swing;
    double told = 0;
    std::array<juce::String, 3> numbers;
};

class Lamps : public juce::Component
{
public:
    void light (int count, const juce::String& text) { if (count == lit && text == said) return; lit = count; said = text; repaint(); }
    void paint (juce::Graphics&) override;
    juce::Colour tint;

private:
    int lit = 0;
    juce::String said;
};

// A word for how hard the circuit works, slow enough to read

class Warmth
{
public:
    const char* follow (float db, double passed)
    {
        const float to = juce::jlimit (-50.0f, 10.0f, db);
        level += (to - level) * (float) (1 - std::exp (-passed / (to > level ? 0.4 : 2.0)));
        constexpr float edges[] { -40, -18, -7 }, slack = 2;
        while (word < 3 && level > edges[word] + slack) ++word;
        while (word > 0 && level < edges[word - 1] - slack) --word;
        const char* words[] { "", "Clean", "Warm", "Hot" };
        return words[word];
    }

private:
    float level = -50;
    int word = 0;
};

class StripEditor;

class Head : public juce::Component, public juce::SettableTooltipClient
{
public:
    Head (StripEditor& e, int m) : editor (e), module (m) { setMouseCursor (juce::MouseCursor::DraggingHandCursor); setTooltip ("Drag to change the order of the sections"); }
    void mouseDown (const juce::MouseEvent& e) override { start = e.position.x; }
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    StripEditor& editor;
    int module;
    float start = 0;
};

class Path : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Path (StripProcessor&);
    void follow();
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    juce::Rectangle<float> row (int) const;

private:
    int rowAt (float y) const;
    void block (juce::Graphics&, juce::Rectangle<float>, int module, int number, bool lifted) const;
    StripProcessor& processor;
    openwork::strip::Order shown {};
    std::array<bool, openwork::strip::modules> on {};
    int held = -1;
    float offset = 0, start = 0;
    bool moving = false;
};

class StripEditor : public Frame
{
public:
    explicit StripEditor (StripProcessor&);
    ~StripEditor() override;
    void paint (juce::Graphics&) override;
    void hover (int module, float x);
    void drop (int module, float x);
    juce::Rectangle<int> section (int module) const { return sections[(size_t) module]; }
    static openwork::strip::Order moved (openwork::strip::Order, int from, int to);
    static const char* name (int module);
    static juce::Colour tint (int module);
    Curve curve;
    Needles needles;
    Path path;
    std::array<Head, openwork::strip::modules> heads;

private:
    using Frame::moved;
    void place (juce::Rectangle<int>) override {}
    bool arrange (juce::Rectangle<int>) override;
    void follow() override;
    void moved (double) override;
    StripProcessor& processor;
    DeskSkin desk;
    juce::OwnedArray<Tool> circuits;
    Lamps warmth, closing, squeezing;
    Warmth word;
    Tool reduction { "Needles show reduction" };
    std::array<juce::Rectangle<int>, openwork::strip::modules + 1> sections;
    juce::Rectangle<int> bench;
    std::vector<std::pair<juce::Rectangle<int>, int>> titles;
    std::vector<float> lines;
    juce::Rectangle<int> stageTitle;
    openwork::strip::Order shown {};
    int target = -1;
    struct Fall { float now = 0, goal = 0; double idle = 0; } gateFall, compFall;
};
