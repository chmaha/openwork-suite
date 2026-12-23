#pragma once
#include "Compressor.h"
#include "Loudness.h"
#include "State.h"
#include "Trace.h"
#include <juce_audio_processors/juce_audio_processors.h>

class CompressorProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    enum Source { own, input, beat, notes };
    CompressorProcessor();
    ~CompressorProcessor() override { cancelPendingUpdate(); }
    openwork::compressor::Settings settings() const;
    float value (const char* id) const { return *tree.getRawParameterValue (id); }
    int seconds() const { return tree.state.getProperty ("view_seconds", 10); }
    void showSeconds (int s) { tree.state.setProperty ("view_seconds", s, nullptr); }
    bool overlaid() const { return tree.state.getProperty ("view_overlay", false); }
    void showOverlay (bool on) { tree.state.setProperty ("view_overlay", on, nullptr); }
    int page() const { return tree.state.getProperty ("view_page", 0); }
    void showPage (int p) { tree.state.setProperty ("view_page", p, nullptr); }
    bool canMatch() const { return loudIn.whole > -70 && loudOut.whole > -70 && value ("bypass") < 0.5f && value ("removed") < 0.5f && value ("listen") < 0.5f; }
    float difference() const { return loudOut.whole - loudIn.whole; }
    void match();
    void restartMeters() { loudIn.restart(); loudOut.restart(); deepest = 0; }
    float peak (int which) { return peaks[(size_t) which].exchange (0, std::memory_order_relaxed); }
    int side() const { return state::Sides::now (tree); }
    void chooseSide (int s) { sides.choose (tree, s); }
    void refreshLatency() { handleUpdateNowIfNeeded(); }

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override { render (b, m); }
    void processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer& m) override { render (b, m); }
    bool supportsDoublePrecisionProcessing() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Openwork Compressor"; }
    bool acceptsMidi() const override { return true; }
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
    openwork::Loudness loudIn, loudOut;
    Trace trace;
    std::atomic<float> deepest { 0 }, heard { -100 }, now { 0 }, threshold { -18 };

private:
    template <typename Sample> void render (juce::AudioBuffer<Sample>&, juce::MidiBuffer&);
    void handleAsyncUpdate() override { setLatencySamples (wanted.load()); }
    openwork::compressor::Compressor compressor;
    std::array<std::vector<double>, 2> work, dry, key, line;
    std::vector<double> level;
    std::array<std::atomic<float>, 4> peaks {};
    state::Sides sides;
    std::array<float, 128> held {};
    float loudest = 0;
    std::atomic<int> wanted { 0 };
    double speed = 48000;
    int head = 0;
    juce::SmoothedValue<double> wet;
};
