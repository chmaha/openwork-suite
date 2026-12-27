#pragma once
#include "Graph.h"
#include "Smart.h"

class Helper : public juce::Component
{
public:
    enum Task { match, resonances, cuts, width };
    Helper (EqProcessor&, Graph&, Skin&);
    ~Helper() override;
    void open();
    void leave();
    void advance();
    void paint (juce::Graphics&) override;
    void resized() override;
    void drop (const juce::StringArray& files);
    static bool readable (const juce::String& file) { return juce::File (file).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3"); }
    void choose (const juce::String& target);
    void turnTo (Task);
    void listenNow (bool);
    void listenToBoth() { toSide = false; both = true; listenNow (true); }
    void keep();
    void cancel();
    void amount (double v) { strength.setValue (v, juce::dontSendNotification); refresh(); }
    bool listening() const { return busy; }
    bool heard() const { return any; }
    bool reading() const { return pending > 0; }
    const std::vector<openwork::eq::Band>& trial() const { return offered; }
    int ringCount() const { return (int) found.size(); }
    double ringAt (int i) const { return found[(size_t) i].ring.hz; }
    void judge (int i, int verdict);
    void judgeAll (int verdict);
    bool every (int verdict) const { return std::all_of (found.begin(), found.end(), [verdict] (const Found& f) { return f.state == verdict; }); }
    bool offersAll() const { return cutAll.isVisible() && skipAll.isVisible(); }
    juce::String target() const { return aim; }

private:
    struct Found { openwork::eq::Ring ring; int state = 0; };
    void refresh();
    void store() const;
    void recall();
    void targets();
    void saveTarget();
    void place();
    void withdraw();
    bool aimed() const;
    openwork::eq::Target goal() const;
    void read (const juce::File&);
    void took (const juce::String& name, const std::vector<openwork::Listen::Curve>&, const std::vector<openwork::Listen::Curve>& widths);
    static juce::File folder() { return store::root().getChildFile ("Targets"); }

    EqProcessor& processor;
    Graph& graph;
    openwork::Listen ear, beside;
    openwork::Listen::Curve curve {};
    std::vector<Found> found;
    std::vector<openwork::eq::Band> offered, before;
    std::array<bool, openwork::eq::maxBands> lent {};
    std::vector<openwork::Listen::Curve> files, fileWidths;
    openwork::Listen::Curve wideness {};
    double lean = 0;
    openwork::eq::Target custom;
    double seconds = 0, progress = 0;
    bool stale = false;
    struct Finished { juce::String name; openwork::Listen::Curve curve {}, width {}; bool good = false; };
    std::vector<Finished> finished;
    std::mutex desk;
    void collect();
    std::atomic<bool> quit { false };
    juce::ThreadPool pool { juce::ThreadPoolOptions{}.withThreadName ("Openwork targets").withNumberOfThreads (1) };
    openwork::eq::Ends limits;
    juce::StringArray names;
    juce::String aim { "Any music" }, message;
    Task task = match;
    bool any = false, busy = false, toSide = false, both = false, shown = false, lowOn = false, highOn = false;
    int pick = 0, at = 0, pending = 0;
    double lowest = 40, highest = 16000, slope = -1.5;
    std::vector<float> mids, sides;
    Tool listen { "Listen" }, menu { "Any music" }, tabs[4] { { "Match" }, { "Resonances" }, { "Cuts" }, { "Width" } }, gentle { "Only what stands out" }, moving { "Moving bands" }, hear { "Hear it" }, cut { "Cut it" }, skip { "Leave it" }, cutAll { "Cut all" }, skipAll { "Leave all" }, ringing { "Only while it rings" }, low { "Low cut" }, high { "High cut" }, change { "Hear only the change" }, done { "Keep" }, stop { "Cancel" }, earlier { "Previous", Skin::Icon::back }, later { "Next", Skin::Icon::next };
    Dial strength, most, tilt;
    juce::Label strengthName, mostName, tiltName;
    std::unique_ptr<juce::FileChooser> chooser;
};
