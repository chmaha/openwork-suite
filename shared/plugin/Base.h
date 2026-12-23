#pragma once
#include "Loudness.h"
#include "Trace.h"
#include <juce_audio_processors/juce_audio_processors.h>

class Tap
{
public:
    static constexpr int size = 32768;
    void add (float x)
    {
        const int h = head.load (std::memory_order_relaxed);
        data[(size_t) (h & (size - 1))].store (x, std::memory_order_relaxed);
        head.store ((h + 1) & 0x3fffffff, std::memory_order_release);
    }
    int written() const { return head.load (std::memory_order_acquire); }
    float at (int i) const { return data[(size_t) (i & (size - 1))].load (std::memory_order_relaxed); }

private:
    std::vector<std::atomic<float>> data = std::vector<std::atomic<float>> ((size_t) size);
    std::atomic<int> head { 0 };
};

struct Controls
{
    using Range = juce::NormalisableRange<float>;
    static Range curved (float low, float high, float middle);
    static Range even (float low, float high);
    static juce::String write (float v, int places, const juce::String& unit);
    static float read (const juce::String&);
    void number (const juce::String& id, const juce::String& name, Range, float start, int places, const juce::String& unit);
    void flag (const juce::String& id, const juce::String& name, bool on = false);
    void choice (const juce::String& id, const juce::String& name, juce::StringArray items, int start = 0);
    void common();
    juce::AudioProcessorValueTreeState::ParameterLayout all;
};

class Base : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    struct Uses { bool side = false, notes = false; };
    struct Clock { bool running = false; double beat = 0, step = 0, tempo = 120; };
    Base (juce::String product, juce::AudioProcessorValueTreeState::ParameterLayout, Uses);
    ~Base() override { cancelPendingUpdate(); }

    float value (const juce::String& id) const { return *tree.getRawParameterValue (id); }
    bool on (const juce::String& id) const { return value (id) > 0.5f; }
    int pick (const juce::String& id) const { return (int) value (id); }
    void put (const juce::String& id, float v);
    int view (const char* name, int start) const { return tree.state.getProperty (juce::String ("view_") + name, start); }
    void show (const char* name, int v) { tree.state.setProperty (juce::String ("view_") + name, v, nullptr); }
    virtual bool soloed() const { return false; }
    bool canMatch() const { return loudIn.whole > -70 && loudOut.whole > -70 && ! on ("bypass") && ! soloed(); }
    float difference() const { return loudOut.whole - loudIn.whole; }
    void match();
    void restartMeters() { loudIn.restart(); loudOut.restart(); deepest = 0; }
    float peak (int which) { return peaks[(size_t) which].exchange (0, std::memory_order_relaxed); }
    int side() const { return chosenSide; }
    void chooseSide (int);
    void refreshLatency() { handleUpdateNowIfNeeded(); }

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override { render (b, m); }
    void processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer& m) override { render (b, m); }
    bool supportsDoublePrecisionProcessing() const override { return true; }
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Openwork " + product; }
    bool acceptsMidi() const override { return uses.notes; }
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

    const juce::String product;
    juce::UndoManager undo;
    juce::AudioProcessorValueTreeState tree;
    openwork::Loudness loudIn, loudOut;
    Trace trace;
    Tap before, after;
    std::atomic<float> deepest { 0 }, now { 0 };

protected:
    struct Block { double* const* audio; const double* const* side; int channels, count; double* level; double* extra; const juce::MidiBuffer& midi; int offset; Clock clock; };
    virtual void begin (double rate, int block) = 0;
    virtual int update() = 0;
    virtual void work (const Block&) = 0;
    double speed = 48000;

private:
    template <typename Sample> void render (juce::AudioBuffer<Sample>&, juce::MidiBuffer&);
    void handleAsyncUpdate() override { setLatencySamples (wanted.load()); }
    static BusesProperties buses (Uses);
    Uses uses;
    std::array<std::vector<double>, 2> main, dry, key, line;
    std::vector<double> level, extra;
    std::array<std::atomic<float>, 4> peaks {};
    std::array<juce::ValueTree, 2> sides;
    std::atomic<int> wanted { 0 };
    int head = 0, chosenSide = 0;
    juce::SmoothedValue<double> wet;
};
