#pragma once
#include "Frame.h"
#include "Processor.h"

// A row of buttons for one setting with a few choices

class Segments : public juce::Component, public juce::SettableTooltipClient
{
public:
    Segments (Base& b, juce::String parameter, juce::StringArray words, int tint);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void follow();

private:
    Base& base;
    juce::String id;
    juce::StringArray words;
    int tint, shown = -1;
};

// The way of the sound, from left to right

class Chain : public juce::Component, public juce::TooltipClient
{
public:
    explicit Chain (MonitorProcessor& p) : processor (p) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    juce::String getTooltip() override;
    juce::Rectangle<float> box (int) const;
    void follow();

private:
    struct Stop { juce::String name, what; const char* light; bool works, on; };
    std::array<Stop, 5> stops() const;
    MonitorProcessor& processor;
    juce::String shown;
};

class Shelf : public juce::Component, public juce::TooltipClient
{
public:
    explicit Shelf (MonitorProcessor& p) : processor (p) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { over = -1; repaint(); }
    juce::String getTooltip() override;
    juce::Rectangle<float> spot (int system) const;
    int at (juce::Point<float>) const;
    bool useful (int system) const;
    void step (int by);

private:
    MonitorProcessor& processor;
    int over = -1;
};

class Scene : public Stage
{
public:
    explicit Scene (MonitorProcessor&);
    ~Scene() override { leave(); }
    static const char* words (int system);

private:
    void advance (double) override;
    void draw (juce::Graphics&, juce::Rectangle<float>, float) override;
    void room (juce::Graphics&, juce::Rectangle<float>);
    void things (juce::Graphics&, juce::Rectangle<float>);
    void curve (juce::Graphics&, juce::Rectangle<float>);
    void head (juce::Graphics&, juce::Point<float>, float size) const;
    void box (juce::Graphics&, juce::Point<float>, float turn, float size, juce::Colour) const;
    void waves (juce::Graphics&, juce::Point<float>, float turn, juce::Colour, float far) const;
    MonitorProcessor& processor;
    Analyser heard;
    openwork::monitor::Voice voice;
    std::shared_ptr<const openwork::monitor::Rooms> rooms;
    double rate = 0, clock = 0;
    float loud = 0;
    struct { int system = -1; bool back = false, phones = true, on = true; openwork::monitor::Dials dials; } now;
    std::vector<float> line;
};

// True peak going into the codec and coming out of it

class Crest : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Crest (MonitorProcessor& p) : processor (p) { setTooltip ("The highest true peak before and after the codec. Encoding can raise it. Play the loudest part, or all of it. After you lowered the master, click here and play it again"); }
    void follow();
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { processor.restartMeters(); }
    juce::String words() const { return first + ". " + second; }

private:
    MonitorProcessor& processor;
    juce::String first, second;
    bool clips = false;
};

class MonitorEditor : public Frame, public juce::FileDragAndDropTarget
{
public:
    explicit MonitorEditor (MonitorProcessor&);
    ~MonitorEditor() override { end(); }
    Chain chain;
    Shelf shelf;
    Crest crest;
    Scene scene;
    bool keyPressed (const juce::KeyPress&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray&, int, int) override;
    juce::PopupMenu songMenu();
    juce::PopupMenu profileMenu();
    void paint (juce::Graphics&) override;

private:
    void place (juce::Rectangle<int>) override {}
    bool arrange (juce::Rectangle<int>) override;
    void header (juce::Rectangle<int>&) override;
    void follow() override;
    void choose (const juce::String& title, const juce::String& kinds, std::function<void (juce::File)>);
    void take (const juce::File&);
    void say (const juce::String& words) { message = words; until = juce::Time::getMillisecondCounter() + 7000; }
    juce::String remark() const;
    MonitorProcessor& processor;
    Segments source, listen, mp3, aac, opus, seat;
    Tool song { "Choose..." }, all { "Monitoring on" }, open { "No profile" };
    juce::Label hint;
    std::array<juce::Rectangle<int>, 4> cards;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String message;
    juce::uint32 until = 0;
    int state = -1;
};
