#pragma once
#include "Dither.h"
#include "Limiter.h"
#include "Loudness.h"
#include <juce_audio_processors/juce_audio_processors.h>

struct Moment { float in = 0, out = 0, down = 0, loud = -100; };

class Trace
{
public:
    static constexpr int size = 65536, perSecond = 200;
    void prepare (double rate) { step = juce::jmax (1, (int) (rate / perSecond)); }
    void add (float in, float out, float down, float loud)
    {
        now.in = juce::jmax (now.in, in);
        now.out = juce::jmax (now.out, out);
        now.down = juce::jmax (now.down, down);
        if (++count < step) return;
        const int h = head.load (std::memory_order_relaxed);
        auto& s = data[(size_t) (h % size)];
        s[0].store (now.in, std::memory_order_relaxed);
        s[1].store (now.out, std::memory_order_relaxed);
        s[2].store (now.down, std::memory_order_relaxed);
        s[3].store (loud, std::memory_order_relaxed);
        head.store (h + 1, std::memory_order_release);
        now = {};
        count = 0;
    }
    int written() const { return head.load (std::memory_order_acquire); }
    Moment at (int i) const { const auto& s = data[(size_t) (i % size)]; return { s[0].load (std::memory_order_relaxed), s[1].load (std::memory_order_relaxed), s[2].load (std::memory_order_relaxed), s[3].load (std::memory_order_relaxed) }; }

private:
    std::vector<std::array<std::atomic<float>, 4>> data = std::vector<std::array<std::atomic<float>, 4>> ((size_t) size);
    std::atomic<int> head { 0 };
    Moment now;
    int step = 240, count = 0;
};

class LimiterProcessor : public juce::AudioProcessor
{
public:
    LimiterProcessor();
    openwork::limiter::Settings settings() const;
    float value (const char* id) const { return *tree.getRawParameterValue (id); }
    int seconds() const { return tree.state.getProperty ("view_seconds", 10); }
    void showSeconds (int s) { tree.state.setProperty ("view_seconds", s, nullptr); }
    float loudnessTarget() const { return tree.state.getProperty ("target", -14.0f); }
    void aimFor (float lufs) { tree.state.setProperty ("target", lufs, nullptr); }
    float loudnessNow() const { const float heard = loudness.whole; return heard <= -70 ? heard : heard + (value ("unity") > 0.5f ? value ("gain") : 0); }
    bool canMatch() const { return loudnessNow() > -70 && value ("bypass") < 0.5f && value ("removed") < 0.5f; }
    void match();
    void restartMeters() { loudness.restart(); highest = 0; deepest = 0; }
    float peak (int channel) { return peaks[(size_t) channel].exchange (0, std::memory_order_relaxed); }
    bool canShape() const { return speed < 50000; }
    int side() const { return chosenSide; }
    void chooseSide (int);

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override { render (b); }
    void processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer&) override { render (b); }
    bool supportsDoublePrecisionProcessing() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Openwork Limiter"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return tree.getParameter ("bypass"); }

    juce::UndoManager undo;
    juce::AudioProcessorValueTreeState tree;
    openwork::Loudness loudness;
    Trace trace;
    std::atomic<float> highest { 0 }, deepest { 0 };

private:
    template <typename Sample> void render (juce::AudioBuffer<Sample>&);
    openwork::limiter::Limiter limiter;
    std::array<openwork::limiter::Peaks, 2> watch;
    std::array<openwork::Dither, 2> dither;
    std::array<std::vector<double>, 2> work, dry, line;
    std::array<double, 2> lastIn {}, lastOut {};
    std::array<std::atomic<float>, 2> peaks {};
    std::array<juce::ValueTree, 2> sides;
    double speed = 48000;
    int head = 0, chosenSide = 0;
    juce::SmoothedValue<double> wet, blocker;
};
