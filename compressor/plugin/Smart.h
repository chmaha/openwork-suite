#pragma once
#include "Processor.h"
#include "Skin.h"
#include "Suggest.h"
#include <mutex>

class Smart : public juce::Component
{
public:
    Smart (CompressorProcessor&, Skin&);
    ~Smart() override;
    void open();
    void leave();
    void advance();
    void listen (bool);
    void read (const juce::File&);
    void aim (double amount, double way);
    void rideAt (bool on, double most);
    void home();
    void compare (bool);
    void keep();
    void paint (juce::Graphics&) override;
    void resized() override;
    static bool readable (const juce::String& file) { return juce::File (file).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3"); }
    bool working() const { return busy; }
    bool byHand() const { return manual; }
    bool comparing() const { return beside; }
    const openwork::compressor::Proposal& result() const { return shown; }
    std::function<void()> done;

private:
    static constexpr std::array<const char*, 7> ids { "threshold", "ratio", "knee", "attack", "release", "ride", "ridemost" };
    static constexpr int side = 470;
    using Values = std::array<float, ids.size()>;
    Values values() const;
    void write (const Values&);
    void apply (const openwork::compressor::Proposal&);
    void heard (std::shared_ptr<const std::vector<float>>, double rate);
    void begin (bool find);
    void collect();
    void changed();
    juce::String others() const;
    bool fits() const;
    juce::Rectangle<float> graph() const { return getLocalBounds().toFloat().withTrimmedRight ((float) side).reduced (24, 0).withTrimmedTop (62).withTrimmedBottom (70); }

    CompressorProcessor& processor;
    openwork::compressor::Wish wish;
    openwork::compressor::Proposal shown;
    std::shared_ptr<const std::vector<float>> sound;
    double rate = 48000, crest = 12;
    juce::String message, around;
    std::optional<Values> earlier;
    Values sent {}, proposed {};
    bool manual = false, beside = false, applied = false, loading = false;
    int quiet = 0;
    std::atomic<int> turn { 0 };
    std::atomic<bool> busy { false };
    std::mutex desk;
    std::optional<std::pair<openwork::compressor::Proposal, bool>> arrived;
    std::optional<std::tuple<std::shared_ptr<const std::vector<float>>, double, double>> loaded;
    juce::ThreadPool pool { juce::ThreadPoolOptions{}.withThreadName ("Openwork smart").withNumberOfThreads (1).withDesiredThreadPriority (juce::Thread::Priority::low) };
    Tool ear { "Listen" }, file { "Open a file" }, ride { "Off" }, back { "Back to the proposal" }, compared { "Compare" }, use { "Use these" };
    juce::Slider amount, way, most;
    std::unique_ptr<juce::FileChooser> chooser;
};
