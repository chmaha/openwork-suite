#pragma once
#include "Dither.h"
#include "Limiter.h"
#include "Loudness.h"
#include "State.h"
#include "Trace.h"
#include <juce_audio_processors/juce_audio_processors.h>

class LimiterProcessor : public juce::AudioProcessor
{
public:
    LimiterProcessor();
    openwork::limiter::Settings settings() const;
    float value (const char* id) const { return *tree.getRawParameterValue (id); }
    int seconds() const { return tree.state.getProperty ("view_seconds", 10); }
    void showSeconds (int s) { tree.state.setProperty ("view_seconds", s, nullptr); }
    float loudnessTarget() const { return tree.state.getProperty ("view_target", -14.0f); }
    void aimFor (float lufs) { tree.state.setProperty ("view_target", lufs, nullptr); }
    float loudnessNow() const { const float heard = loudness.whole; return heard <= -70 ? heard : heard + (value ("unity") > 0.5f ? value ("gain") : 0); }
    bool canMatch() const { return loudnessNow() > -70 && value ("bypass") < 0.5f && value ("removed") < 0.5f; }
    void match();
    void restartMeters() { loudness.restart(); highest = 0; deepest = 0; }
    float peak (int channel) { return peaks[(size_t) channel].exchange (0, std::memory_order_relaxed); }
    bool canShape() const { return speed < 50000; }
    int side() const { return state::Sides::now (tree); }
    void chooseSide (int s) { sides.choose (tree, s); }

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
    state::Sides sides;
    double speed = 48000;
    int head = 0;
    juce::SmoothedValue<double> wet, blocker;
};
