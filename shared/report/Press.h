#pragma once
#include "Report.h"
#include <juce_audio_formats/juce_audio_formats.h>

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
        std::unique_ptr<Studio> meter;
        Piece piece;
        std::atomic<bool> done { false }, good { false };
    };
    void measure (Job&);
    std::vector<std::unique_ptr<Job>> jobs;
    std::atomic<bool> quit { false };
    juce::ThreadPool pool { juce::ThreadPoolOptions{}.withThreadName ("Openwork report").withNumberOfThreads (2).withDesiredThreadPriority (juce::Thread::Priority::low) };
};

// Asks what to report and where to keep it

class Press
{
public:
    using Write = std::function<Paperwork (std::vector<Piece>, const juce::String& title)>;
    Press (juce::Component& window, Studio& s, Write w) : owner (window), studio (s), report (std::move (w)) {}
    void offer (juce::PopupMenu&);
    void save (int kind, bool files);
    void follow (juce::TextButton&);
    Desk desk;
    std::function<bool (const juce::File&)> browse = [] (const juce::File& f) { return f.startAsProcess(); };
    std::function<void (const juce::String&)> tell;

private:
    void finish (std::vector<Piece>, const juce::StringArray& failed);
    juce::Component& owner;
    Studio& studio;
    Write report;
    juce::File goesTo;
    juce::String heading;
    int format = 0;
    std::unique_ptr<juce::FileChooser> chooser;
};
