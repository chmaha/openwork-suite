#pragma once
#include "Damage.h"
#include "Processor.h"
#include "Skin.h"

struct Block
{
    const char *id, *name, *help;
    int tint;
    openwork::limiter::Kind kind;
};

const std::array<Block, 4>& blocks();

// The chain under the display

class Row : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Row (LimiterProcessor&);
    void advance();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    juce::Rectangle<int> box (int place) const;
    juce::Rectangle<int> flick (int place) const { return box (place).removeFromTop (32).removeFromRight (46).reduced (8, 7); }
    juce::String warning() const;
    float reading (int kind) const { return now[(size_t) kind]; }
    std::function<void (int)> open;
    int opened = -1;
    Tool usual { "Default order" };

private:
    int over (juce::Point<int>) const;
    int wide() const;
    LimiterProcessor& processor;
    std::array<float, 5> now {}, held {};
    std::array<int, 5> age {};
    int grabbed = -1, from = 0, at = 0;
    bool moving = false, switching = false;
};

// Settings of one stage

class Panel : public juce::Component, public juce::SettableTooltipClient
{
public:
    Panel (LimiterProcessor&, Skin&);
    ~Panel() override { processor.range = -1; setLookAndFeel (nullptr); }
    juce::Rectangle<float> bar (int range) const;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { over = -1; repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    void turnTo (int kind);
    void advance (float reduction);
    void paint (juce::Graphics&) override;
    void resized() override;
    void choose (const juce::String& id, int);
    int shown() const { return kind; }
    Tool close { "Close" }, power { "On" }, hear { "Hear what it removes" };

private:
    static constexpr int side = 430;
    int rangeAt (juce::Point<float>) const;
    int over = -1;
    juce::Rectangle<float> graph() const { return getLocalBounds().toFloat().withTrimmedRight (side).withTrimmedLeft (52).withTrimmedRight (22).withTrimmedTop (48).withTrimmedBottom (44); }
    void curve (juce::Graphics&, juce::Colour, bool on);
    void ranges (juce::Graphics&, juce::Colour, bool on);
    void shelf (juce::Graphics&, juce::Colour, bool on);
    struct Knob
    {
        Dial dial;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> link;
    };
    LimiterProcessor& processor;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> linkPower;
    juce::OwnedArray<Knob> knobs;
    juce::OwnedArray<Tool> ways;
    Tool sides[2] { { "Left and right" }, { "Middle and sides" } };
    int kind = -1;
    float now = 0, held = 0;
    std::array<float, openwork::limiter::Settings::ranges> cut {}, deep {}, rough {};
    openwork::limiter::Damage damage;
    int age = 0;
};
