#pragma once
#include "Forecast.h"
#include "Processor.h"
#include "Skin.h"
#include <mutex>

class Advisor : public juce::Component
{
public:
    Advisor (LimiterProcessor&, Skin&);
    ~Advisor() override;
    void advance();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent& e) override { if (page == Page::gain) mouseDown (e); }
    void listen (bool);
    void choose (int goal);
    void add (const juce::StringArray& files);
    void keep();
    static bool readable (const juce::String& file) { return juce::File (file).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3"); }
    bool working() const { return waiting > 0 || pending > 0; }
    int recordings() const { return (int) records.size(); }
    openwork::limiter::Outcome outcome() const { return openwork::limiter::between (curve, pick); }
    const std::vector<openwork::limiter::Outcome>& results() const { return curve; }
    enum class Page { gain, style, release, clipper };
    struct Try { juce::String name; std::vector<std::pair<juce::String, float>> values; openwork::limiter::Trial result; };
    void turnTo (Page);
    const std::vector<Try>& tries() const { return row; }
    bool trying() const { return page != Page::gain && sound != nullptr && (waiting > 0 || testing > 0 || due || basis.isEmpty()); }
    int current() const;
    void take (int which);
    void louder (double by);
    double target() const { return level; }
    Tool close { "Close" };

private:
    struct Record { juce::String name; float loudness = -100, dynamics = -1; };
    static constexpr int steps = 11, own = 4;
    static constexpr double apart = 2;
    void begin();
    void test();
    void arrange();
    void set (const std::vector<std::pair<juce::String, float>>&);
    bool heardOnce() const { return ! curve.empty() && waiting == 0; }
    juce::String described (Page) const;
    juce::String obstacle() const;
    void paintTries (juce::Graphics&, juce::Rectangle<int> side);
    float across (int i) const;
    void aim();
    void collect();
    void read (const juce::File&);
    void recall();
    void store();
    void menu();
    double wanted() const;
    juce::Rectangle<float> graph() const { return getLocalBounds().toFloat().withTrimmedRight (270).withTrimmedTop (38).reduced (52, 44); }

    LimiterProcessor& processor;
    std::vector<openwork::limiter::Outcome> curve;
    std::vector<std::pair<int, openwork::limiter::Outcome>> arrived;
    std::vector<std::pair<int, openwork::limiter::Trial>> tested;
    std::vector<Try> row;
    std::vector<std::pair<juce::String, float>> before;
    std::shared_ptr<const openwork::limiter::Attacks> attacks;
    juce::String basis;
    Page page = Page::gain;
    double level = 1;
    int testing = 0, calm = 0;
    bool due = false;
    std::vector<std::pair<Record, bool>> finished;
    std::vector<Record> records;
    std::shared_ptr<const std::vector<float>> sound;
    juce::String shape, message;
    std::mutex desk;
    std::atomic<bool> quit { false };
    std::atomic<int> turn { 0 };
    int waiting = 0, pending = 0, goal = 1, quiet = 0;
    double pick = 0, rate = 48000;
    bool moved = false;
    juce::ThreadPool pool { juce::ThreadPoolOptions{}.withThreadName ("Openwork forecast").withNumberOfThreads (3).withDesiredThreadPriority (juce::Thread::Priority::low) };
    Tool ear { "Listen" }, goals[5] { { "Open" }, { "Natural" }, { "Dense" }, { "Loud" }, { "My recordings" } }, more { "Add..." }, apply { "Set Gain" }, tabs[4] { { "Gain" }, { "Styles" }, { "Release" }, { "Clipper" } }, down { "Quieter" }, up { "Louder" };
    std::unique_ptr<juce::FileChooser> chooser;
};
