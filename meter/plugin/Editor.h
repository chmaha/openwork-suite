#pragma once
#include "Frame.h"
#include "Processor.h"
#include "Report.h"
#include <juce_audio_formats/juce_audio_formats.h>

class Shelf
{
public:
    explicit Shelf (MeterProcessor&);
    ~Shelf();
    void add (const juce::StringArray& files);
    bool collect();
    void remove (int);
    bool working() const { return pending > 0; }
    static bool readable (const juce::String& file) { return juce::File (file).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3"); }
    std::vector<Record> records;
    juce::String message;
    int shown = 0;

private:
    void read (const juce::File&);
    void store();
    MeterProcessor& processor;
    std::vector<std::pair<Record, bool>> finished;
    std::mutex desk;
    std::atomic<bool> quit { false };
    int pending = 0;
    juce::ThreadPool pool { juce::ThreadPoolOptions{}.withThreadName ("Openwork files").withNumberOfThreads (2).withDesiredThreadPriority (juce::Thread::Priority::low) };
};

Zone zone (MeterProcessor&, const Shelf&);

// Measures whole files beside the music, each in a meter of its own

class Desk
{
public:
    ~Desk();
    bool start (const juce::StringArray& files);
    bool working() const { return ! jobs.empty(); }
    bool ready() const;
    int done() const;
    int all() const { return (int) jobs.size(); }
    std::vector<Piece> collect (juce::StringArray& failed);

private:
    struct Job
    {
        juce::String name;
        std::unique_ptr<juce::AudioFormatReader> in;
        std::unique_ptr<MeterProcessor> meter;
        Piece piece;
        std::atomic<bool> done { false }, good { false };
    };
    void measure (Job&);
    std::vector<std::unique_ptr<Job>> jobs;
    std::atomic<bool> quit { false };
    juce::ThreadPool pool { juce::ThreadPoolOptions{}.withThreadName ("Openwork report").withNumberOfThreads (2).withDesiredThreadPriority (juce::Thread::Priority::low) };
};

class Map : public juce::Component, public juce::SettableTooltipClient
{
public:
    Map (MeterProcessor& p, Shelf& s) : processor (p), shelf (s) {}
    void refresh();
    void paint (juce::Graphics&) override;

private:
    void history (juce::Graphics&);
    MeterProcessor& processor;
    Shelf& shelf;
    int seen = -1, wait = 0;
};

class Numbers : public juce::Component
{
public:
    Numbers (MeterProcessor& p, Shelf& s) : processor (p), shelf (s) {}
    void refresh (double passed);
    void paint (juce::Graphics&) override;
    juce::String verdict() const;

private:
    MeterProcessor& processor;
    Shelf& shelf;
    std::array<float, Speakers::most> level = quiet(), hold = level;
    static std::array<float, Speakers::most> quiet() { std::array<float, Speakers::most> a; a.fill (-80); return a; }
    size_t many = 2;
};

class Tone : public juce::Component
{
public:
    Tone (MeterProcessor& p, Shelf& s) : processor (p), shelf (s) {}
    void refresh();
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent& e) override { hover = e.position; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = { -1, -1 }; repaint(); }
    openwork::eq::Target target() const;
    float apart (int range) const;
    float slack (int range) const;
    juce::String targetName() const;
    juce::String verdict() const;
    openwork::meter::Picture now;

private:
    MeterProcessor& processor;
    Shelf& shelf;
    juce::Point<float> hover { -1, -1 };
    double by = 0;
};

class Sones : public juce::Component
{
public:
    explicit Sones (MeterProcessor& p) : processor (p) {}
    void refresh (double passed);
    void paint (juce::Graphics&) override;
    juce::String advice() const;
    float bar (int i) const { return bars[(size_t) i]; }

private:
    void drawNow (juce::Graphics&, juce::Rectangle<float>) const;
    void drawTime (juce::Graphics&, juce::Rectangle<float>) const;
    MeterProcessor& processor;
    std::array<float, 24> bars {};
    float top = 1;
    double still = 0;
};

class MeterEditor : public Frame, public juce::FileDragAndDropTarget
{
public:
    juce::PopupMenu musicMenu();
    explicit MeterEditor (MeterProcessor&);
    ~MeterEditor() override { processor.hissing = false; end(); }
    Shelf shelf;
    Map map;
    Numbers numbers;
    Tone tone;
    Sones sones;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    Paperwork report (std::vector<Piece>, const juce::String& title);
    Desk desk;
    void save (int kind, bool files);
    std::function<bool (const juce::File&)> browse = [] (const juce::File& f) { return f.startAsProcess(); };
    void filesDropped (const juce::StringArray& files, int, int) override { shelf.add (files); }

private:
    void place (juce::Rectangle<int>) override {}
    bool arrange (juce::Rectangle<int>) override;
    void moved (double passed) override;
    void follow() override;
    void goalMenu();
    void targetMenu();
    void filesMenu (juce::PopupMenu&);
    void ask();
    void reportMenu();
    void finish (std::vector<Piece>, const juce::StringArray& failed);
    void askSeat();
    bool hears() const { return ! compact() && base.view ("page", 0) == 2; }
    bool balances() const { return ! compact() && base.view ("page", 0) == 1; }
    MeterProcessor& processor;
    Tool restart { "Restart" }, pause { "Pause" }, history { "History" }, goal { "Goal" }, aim { "Target" }, ways[3] { { "Average" }, { "Live" }, { "Peaks" } }, mono { "Mono loss" }, recent { "Last 10 s" }, spans[2] { { "Now" }, { "Over time" } }, noise { "Test sound" }, seat { "Level" }, paper { "Report" };
    juce::File goesTo;
    juce::String heading;
    int format = 0;
    std::unique_ptr<juce::AlertWindow> box;
    std::unique_ptr<juce::FileChooser> chooser;
};
