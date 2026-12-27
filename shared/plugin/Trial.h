#pragma once
#include "Replay.h"
#include "Skin.h"

class Base;

class Trial : public juce::Component
{
public:
    Trial (Base&, Skin&);
    ~Trial() override;
    void turn (bool on);
    bool open() const { return isVisible(); }
    void advance();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override {}

    enum Step { setup, record, test, result };
    enum Row { compare, question, tries, switching, passage, rows };
    Step step() const { return at; }
    void choose (Row, int option);
    void begin();
    void listen (int button);
    void answer (int button);
    int hidden() const { return secret; }
    juce::String score() const, verdict() const;
    Tool door { "Blind" };

private:
    struct Choice { const char* name; juce::StringArray options; int now; juce::OwnedArray<Tool> tools; };
    bool likes() const { return choices[question].now == 1; }
    bool sides() const { return choices[compare].now == 1; }
    int number() const { return choices[tries].options[choices[tries].now].getIntValue(); }
    bool good() const;
    juce::StringArray names() const { return sides() ? juce::StringArray { "A", "B" } : juce::StringArray { "With", "Without" }; }
    int count() const;
    static juce::String often (double chance);
    void go (Step);
    void hide();
    void lay();
    juce::Rectangle<int> card() const { return getLocalBounds().withSizeKeepingCentre (620, 430); }
    juce::Rectangle<int> wave() const { return card().reduced (26, 22).withTrimmedTop (68).withHeight (64); }
    Base& base;
    std::array<Choice, rows> choices;
    std::vector<int> answers;
    std::array<bool, 3> heard {};
    Step at = setup;
    int secret = 0, lit = -1, idle = 0, calls = 0;
    bool asleep = false;
    Tool shut { "Close" }, start { "Record the passage" }, halt { "Stop" }, again { "Again, same passage" }, fresh { "New test" };
    std::array<Tool, 3> sounds { Tool { "With" }, Tool { "Without" }, Tool { "?" } };
    std::array<Tool, 2> votes { Tool { "1" }, Tool { "2" } };
};
