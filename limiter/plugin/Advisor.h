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
    void mouseDrag (const juce::MouseEvent& e) override { mouseDown (e); }
    void listen (bool);
    void choose (int goal);
    void add (const juce::StringArray& files);
    void keep();
    static bool readable (const juce::String& file) { return juce::File (file).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3"); }
    bool working() const { return waiting > 0 || pending > 0; }
    int recordings() const { return (int) records.size(); }
    openwork::limiter::Outcome outcome() const { return openwork::limiter::between (curve, pick); }
    const std::vector<openwork::limiter::Outcome>& results() const { return curve; }
    Tool close { "Close" };

private:
    struct Record { juce::String name; float loudness = -100, dynamics = -1; };
    static constexpr int steps = 11, own = 4;
    static constexpr double apart = 2;
    void begin();
    void aim();
    void collect();
    void read (const juce::File&);
    void recall();
    void store();
    void menu();
    double wanted() const;
    juce::Rectangle<float> graph() const { return getLocalBounds().toFloat().withTrimmedRight (270).reduced (52, 44); }

    LimiterProcessor& processor;
    std::vector<openwork::limiter::Outcome> curve;
    std::vector<std::pair<int, openwork::limiter::Outcome>> arrived;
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
    Tool ear { "Listen" }, goals[5] { { "Open" }, { "Natural" }, { "Dense" }, { "Loud" }, { "My recordings" } }, more { "Add..." }, apply { "Set Gain" };
    std::unique_ptr<juce::FileChooser> chooser;
};
