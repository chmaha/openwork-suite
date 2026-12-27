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

// The sounds that come in, as the engine sees them

struct Dots
{
    struct Dot { int kind = 0, side = 0; float azimuth = 0, height = 0, distance = 1, size = 0; bool off = false; };
    static std::vector<Dot> of (const SpaceProcessor&);
    static juce::Colour colour (int kind) { return Skin::glass (kind); }
};

// The room from above

class Room : public Stage, public juce::SettableTooltipClient
{
public:
    explicit Room (SpaceProcessor&);
    ~Room() override { leave(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { held = none; }
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = none; }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    juce::Point<float> spot (double azimuth, double height, double distance) const;
    std::atomic<int> chosen { 0 };
    std::function<void (int)> choose;
    void home (int kind);

private:
    static constexpr int none = -1, turns = 100;
    void advance (double) override;
    void draw (juce::Graphics&, juce::Rectangle<float>, float) override;
    float ring() const { return 0.5f * (float) juce::jmin (getWidth(), getHeight() - 40) * 0.6f; }
    juce::Point<float> middle() const { return { (float) getWidth() * 0.5f, (float) getHeight() * 0.5f + 16 }; }
    int at (juce::Point<float>) const;
    SpaceProcessor& processor;
    std::vector<Dots::Dot> dots;
    std::array<float, openwork::space::most> light {};
    std::atomic<int> hover { none }, held { none };
    double grabbed = 0;
};

// The same room from the side

class Height : public Stage, public juce::SettableTooltipClient
{
public:
    explicit Height (SpaceProcessor&, Room&);
    ~Height() override { leave(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { held = -1; }
    juce::Point<float> spot (double azimuth, double height) const;

private:
    void advance (double) override { dots = Dots::of (processor); }
    void draw (juce::Graphics&, juce::Rectangle<float>, float) override;
    float ring() const { return juce::jmin ((float) getWidth() * 0.5f - 30, (float) getHeight() - 78); }
    juce::Point<float> middle() const { return { (float) getWidth() * 0.5f, juce::jmin ((float) getHeight() - 28, (float) getHeight() * 0.5f + 8 + ring() * 0.5f) }; }
    SpaceProcessor& processor;
    Room& room;
    std::vector<Dots::Dot> dots;
    int held = -1;
};

// The result folded back to stereo, against the sound that came in

class Check : public Stage, public juce::SettableTooltipClient
{
public:
    explicit Check (SpaceProcessor&);
    ~Check() override { leave(); }
    float whole() const { return overall; }

private:
    void advance (double) override;
    void draw (juce::Graphics&, juce::Rectangle<float>, float) override;
    SpaceProcessor& processor;
    Analyser axis;
    openwork::Fft fft { 8192 };
    std::vector<openwork::Complex> work;
    std::array<std::vector<double>, 2> power;
    static constexpr int columns = 90;
    std::array<float, columns> gap {};
    std::atomic<float> overall { 0 };
    bool heard = false;
};

class Segments : public juce::Component, public juce::SettableTooltipClient
{
public:
    Segments (Base&, juce::String parameter, juce::StringArray, int tint);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void follow (int automatic) { if (std::exchange (shown, base.pick (id) * 10 + automatic) != base.pick (id) * 10 + automatic) { own = automatic; repaint(); } }

private:
    Base& base;
    juce::String id;
    juce::StringArray words;
    int tint, shown = -1, own = 0;
};

class SpaceEditor : public Frame
{
public:
    explicit SpaceEditor (SpaceProcessor&);
    ~SpaceEditor() override { end(); }
    Room room;
    Height height;
    Check check;
    Segments hear;
    Tool reset { "Put it back" }, all { "Put all back" };
    void paint (juce::Graphics&) override;
    void select (int kind);
    juce::String words() const;

private:
    void place (juce::Rectangle<int>) override {}
    bool arrange (juce::Rectangle<int>) override;
    void follow() override;
    SpaceProcessor& processor;
    std::array<juce::Rectangle<int>, 4> cards;
    juce::Rectangle<int> top;
    juce::String shown;
};
