#pragma once
#include "Base.h"
#include "Space.h"

class SpaceProcessor : public Base
{
public:
    SpaceProcessor();
    juce::AudioProcessorEditor* createEditor() override;
    static constexpr int movable = openwork::space::kinds - 1;
    static juce::String id (int kind, const char* what) { return "s" + juce::String (kind + 1) + what; }
    static juce::StringArray formatNames();
    static int formatOf (const juce::AudioChannelSet&);
    double rate() const { return speed; }
    int inFormat() const { return inNow; }
    int target() const { return targetNow; }
    int heard() const { return hearNow; }
    int tracks() const { return outSet.size(); }
    int outputs() const { return outputsNow; }
    float level (int speaker) { return lights[(size_t) speaker].exchange (0, std::memory_order_relaxed); }
    std::array<Tap, 4> taps;

private:
    void begin (double rate, int block) override;
    int update() override;
    void work (const Block&) override;
    int longest() const override { return engine.longest(); }
    bool surrounds() const override { return true; }
    bool converts() const override { return true; }
    void resolve();
    static std::array<int, openwork::space::most> order (const juce::AudioChannelSet&, int format);
    openwork::space::Space engine;
    juce::AudioChannelSet inSet, outSet;
    int inTrack = 1, outTrack = 1;
    std::atomic<int> inNow { 1 }, targetNow { 5 }, hearNow { 0 }, outputsNow { 2 };
    std::array<int, openwork::space::most> inOrder {}, outOrder {};
    std::array<std::atomic<float>, openwork::space::most> lights {};
    std::array<std::vector<double>, 4> check;
    struct Knobs { std::array<const std::atomic<float>*, 7> at {}; };
    std::array<Knobs, movable> knobs;
};
