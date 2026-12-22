#pragma once
#include "Engine.h"
#include "Linear.h"
#include "Natural.h"
#include "Character.h"
#include <juce_audio_processors/juce_audio_processors.h>

struct Tap
{
    static constexpr int size = 32768;
    std::vector<std::atomic<float>> data = std::vector<std::atomic<float>> ((size_t) size);
    std::atomic<int> head { 0 };

    void push (const double* l, const double* r, int n)
    {
        int h = head.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i, h = (h + 1) % size) data[(size_t) h].store ((float) ((l[i] + r[i]) / 2), std::memory_order_relaxed);
        head.store (h, std::memory_order_release);
    }

    void latest (float* out, int n) const
    {
        const int h = head.load (std::memory_order_acquire);
        for (int i = 0; i < n; ++i) out[i] = data[(size_t) ((h - n + i + size) % size)].load (std::memory_order_relaxed);
    }
};

class EqProcessor : public juce::AudioProcessor, private juce::AudioProcessorValueTreeState::Listener, private juce::AsyncUpdater
{
public:
    enum Field { on, shape, place, slope, frequency, gain, q, range, threshold, attack, release, external, spectral, density, sloped, active, ranged, low, high, fields };

    EqProcessor();
    ~EqProcessor() override;
    static juce::String id (int band, Field field);
    juce::RangedAudioParameter& parameter (int band, Field field) const { return *handles[(size_t) band][(size_t) field]; }
    float value (int band, Field field) const { return values[(size_t) band][(size_t) field]->load (std::memory_order_relaxed); }
    openwork::eq::Band band (int index) const;
    double liveGain (int band) const { return engine.liveGain (band); }
    double spectralGain (double hz) const;
    double gainScale() const { return *tree.getRawParameterValue ("scale") / 100; }
    bool linearPhase() const { return *tree.getRawParameterValue ("mode") > 1.5f; }
    float peak (int channel) { return peaks[(size_t) channel].exchange (0, std::memory_order_relaxed); }
    int side() const { return chosenSide; }
    void chooseSide (int);
    void restore (juce::ValueTree);
    int view (const char* name, int fallback) const { return tree.state.getProperty (juce::String ("view_") + name, fallback); }
    void setView (const char* name, int v) { tree.state.setProperty (juce::String ("view_") + name, v, nullptr); }
    void refreshLatency() { handleAsyncUpdate(); }

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override { render (b); }
    void processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer&) override { render (b); }
    bool supportsDoublePrecisionProcessing() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Openwork EQ"; }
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
    Tap before, after;
    std::atomic<int> listen { -1 }, hear { -1 };

private:
    template <typename Sample> void render (juce::AudioBuffer<Sample>&);

    void parameterChanged (const juce::String&, float) override { triggerAsyncUpdate(); }
    void handleAsyncUpdate() override;
    void listenTo (bool);
    static constexpr int naturalMode = 1, spectralMode = 2, linearMode = 4;
    int wantedMode() const;
    int latencyOf (int m) const { return m >= linearMode ? linear.latency (m - linearMode) : (m & spectralMode ? spectra.latency() : 0) + (m & naturalMode ? openwork::eq::Natural::latency : 0); }

    openwork::eq::Engine engine;
    openwork::eq::Spectral spectra;
    openwork::eq::Linear linear;
    openwork::eq::Natural natural;
    openwork::eq::Character character;
    std::array<std::array<openwork::SvfState, 2>, 2> hearState;
    std::array<openwork::eq::Band, openwork::eq::maxBands> bands;
    std::array<std::array<juce::RangedAudioParameter*, fields>, openwork::eq::maxBands> handles {};
    std::array<std::array<std::atomic<float>*, fields>, openwork::eq::maxBands> values {};
    std::array<std::vector<double>, 2> wetSignal, drySignal, sideSignal, history;
    std::array<std::atomic<float>, 4> peaks {};
    std::array<openwork::SvfState, 2> listenState;
    std::array<juce::ValueTree, 2> sides;
    int mode = 0, historyHead = 0, chosenSide = 0;
    double modeFade = 1, compensation = 1;
    bool spectralRan = false;
    juce::SmoothedValue<double> level, wet;
};
