#pragma once
#include "Music.h"
#include "Processor.h"
#include "Readings.h"
#include "Skin.h"
#include <mutex>

class MusicChoice : public Tool
{
public:
    MusicChoice (ReverbProcessor&, Skin&);
    void follow();
    static const openwork::reverb::Music& chosen (const ReverbProcessor&);
    std::function<void()> changed;

private:
    ReverbProcessor& processor;
};

class Acoustics : public juce::Component
{
public:
    Acoustics (ReverbProcessor&, Skin&);
    ~Acoustics() override { stop(); }
    void advance();
    void follow();
    void stop();
    void paint (juce::Graphics&) override;
    void resized() override;
    bool open() const { return processor.view ("room", 0) != 0; }
    bool working() const { return busy; }
    const openwork::reverb::Readings& result() const { return now; }
    struct Row
    {
        juce::String name, value;
        double at = 0, low = 0, high = 1;
        openwork::reverb::Span usual;
        int step = 0;
        const char *below = "", *above = "", *says = "";
        bool ratio = false;
        int verdict() const;
    };
    std::vector<Row> rows() const;
    juce::String verdict() const;
    MusicChoice music;
    static constexpr int wide = 352;

private:
    static bool same (const openwork::reverb::Settings&, const openwork::reverb::Settings&);
    ReverbProcessor& processor;
    openwork::reverb::Settings asked;
    openwork::reverb::Readings now, arrived;
    std::mutex desk;
    std::atomic<int> turn { 0 };
    std::atomic<bool> busy { false }, fresh { false };
    bool any = false;
    juce::String shown;
    juce::ThreadPool pool { juce::ThreadPoolOptions{}.withThreadName ("Openwork room").withNumberOfThreads (1).withDesiredThreadPriority (juce::Thread::Priority::low) };
};
