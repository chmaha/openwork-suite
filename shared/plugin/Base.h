#pragma once
#include "Bond.h"
#include "Library.h"
#include "Links.h"
#include "Loudness.h"
#include "Replay.h"
#include "Speakers.h"
#include "State.h"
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
    void latest (float* out, int n) const { for (int i = 0, end = written(); i < n; ++i) out[i] = at (end - n + i); }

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
    void number (const juce::String& id, const juce::String& name, Range, float start, int places, const juce::String& unit, const juce::String& lowest = {}, const juce::String& highest = {});
    void flag (const juce::String& id, const juce::String& name, bool on = false);
    void choice (const juce::String& id, const juce::String& name, juce::StringArray items, int start = 0);
    void common();
    void surround();
    juce::AudioProcessorValueTreeState::ParameterLayout all;
};

class Field;

class Base : public juce::AudioProcessor, private juce::AsyncUpdater, private juce::AudioProcessorParameter::Listener
{
public:
    struct Clock { bool running = false; double beat = 0, step = 0, tempo = 120; bool plays = true, placed = false; long long place = 0; };
    Base (juce::String product, juce::AudioProcessorValueTreeState::ParameterLayout, std::vector<Preset>, bool side, Renewal renew = {});
    ~Base() override;

    float value (const juce::String& id) const { return *tree.getRawParameterValue (id); }
    bool on (const juce::String& id) const { return value (id) > 0.5f; }
    int pick (const juce::String& id) const { return (int) value (id); }
    void put (const juce::String& id, float v);
    int view (const char* name, int start) const { return tree.state.getProperty (juce::String ("view_") + name, start); }
    void show (const char* name, int v);
    static const juce::StringArray& carried();
    virtual bool soloed() const { return false; }
    virtual bool canMatch() const { return ! loudOut.restarting() && loudIn.whole > -70 && loudOut.whole > -70 && ! on ("bypass") && ! soloed(); }
    float difference() const { return loudOut.whole - loudIn.whole; }
    virtual void match();
    void restartWithPlayback (bool on) { tree.state.setProperty ("view_fresh", on ? 1 : 0, nullptr); fresh = on; }
    bool restartsWithPlayback() const { return fresh; }
    void bypassEvenly (bool on) { tree.state.setProperty ("view_even", on ? 1 : 0, nullptr); even = on; }
    bool bypassesEvenly() const { return even; }
    void exportFinely (bool on) { tree.state.setProperty ("view_finely", on ? 1 : 0, nullptr); finely = on; }
    bool exportsFinely() const { return finely; }
    float evened() const { return evenedBy.load (std::memory_order_relaxed); }
    virtual void restartMeters() { loudIn.restart(); loudOut.restart(); trace.story.restart(); deepest = 0; highest = 0; }
    const Speakers& speakers() const { return places; }
    bool canSurround() const { return surrounds(); }
    void watch (int group) { watched.store (group, std::memory_order_relaxed); }
    int watching() const { return watched.load (std::memory_order_relaxed); }
    virtual bool guardsLfe() const { return false; }
    openwork::Bond bond() const;
    virtual openwork::Bond::Part part (const Speakers::Pair&) const;
    float speakerPeak (int channel) { return tops[(size_t) channel].exchange (0, std::memory_order_relaxed); }
    float speakerIn (int channel) { return ins[(size_t) channel].exchange (0, std::memory_order_relaxed); }
    float speakerOut (int channel) { return outs[(size_t) channel].exchange (0, std::memory_order_relaxed); }
    float peak (int which) { return peaks[(size_t) which].exchange (0, std::memory_order_relaxed); }
    int side() const { return state::Sides::now (tree); }
    void chooseSide (int s) { sides.choose (tree, s); }
    void copySide() { sides.copy (tree); }
    juce::ValueTree sideState (int s) { return sides.of (tree, s); }
    virtual bool canBlind() const { return true; }
    int lateness() const { return wanted; }
    bool sidesMatch() const { return sides.same (tree); }
    int code (const juce::String& id) const;
    void wait (const juce::String& id) { links.wait (id.isEmpty() ? Links::none : code (id)); }
    bool waits (const juce::String& id) const { return links.waitsFor() != Links::none && links.waitsFor() == code (id); }
    int controller (const juce::String& id) const { return links.controllerOf (code (id)); }
    void unlink (const juce::String& id) { links.tie (Links::none, code (id)); }
    struct Linked { int number; juce::String id, name; };
    std::vector<Linked> linked() const;
    void unlinkAll() { links.clear(); }
    bool followsBands() const { return stride > 0; }
    void keepLinks();
    void revertLinks();
    bool programs() const { return choosesPrograms; }
    void usePrograms (bool);
    bool usesMidi() const { return controlled; }
    void useMidi (bool on) { tree.state.setProperty ("view_nomidi", on ? 0 : 1, nullptr); controlled = on; }
    struct Lock { juce::String name; juce::StringArray ids; };
    virtual Lock lock() const { return {}; }
    bool locks() const { return view ("lock", 0) != 0; }
    void keepLocked (bool);
    void refreshLatency() { handleUpdateNowIfNeeded(); }

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override { render (b, m); }
    void processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer& m) override { render (b, m); }
    bool supportsDoublePrecisionProcessing() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    virtual juce::AudioProcessorEditor* createFrame() = 0;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Openwork " + called(); }
    virtual juce::String called() const { return product; }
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

    const juce::String product;
    juce::UndoManager undo;
    juce::AudioProcessorValueTreeState tree;
    Library library;
    openwork::Loudness loudIn, loudOut;
    Trace trace;
    Tap before, after, beforeWide, afterWide, outside;
    std::atomic<float> deepest { 0 }, now { 0 }, highest { 0 };
    std::atomic<int> chosen { 0 };
    std::array<std::atomic<float>, Speakers::most> downs {};
    template <typename Engine> void fell (const std::vector<Engine>& engines)
    {
        for (size_t g = 0; g < places.pairs.size(); ++g)
            for (int c : { places.pairs[g].a, places.pairs[g].b }) if (c >= 0) downs[(size_t) c].store ((float) engines[g].fell(), std::memory_order_relaxed);
    }

protected:
    friend class Field;
    struct Block { double* const* audio; const double* const* side; const double* const* dry; int channels, count; double* level; double* extra; const juce::MidiBuffer& midi; int offset; Clock clock; };
    virtual void begin (double rate, int block) = 0;
    virtual int update() = 0;
    virtual void work (const Block&) = 0;
    virtual float finish (const Block&);
    virtual bool audition (double* const*, int, int) { return false; }
    virtual int longest() const { return 0; }
    virtual bool surrounds() const { return false; }
    virtual bool converts() const { return false; }
    virtual int steady() const { return 0; }
    bool finest() const { return finely && isNonRealtime(); }
    void bandsAre (const juce::String& first, const juce::String& second);
    double speed = 48000, lift = 1, raise = 1;

private:
    template <typename Sample> void render (juce::AudioBuffer<Sample>&, juce::MidiBuffer&);
    void handleAsyncUpdate() override;
    int delay();
    void parameterValueChanged (int index, float) override;
    void parameterGestureChanged (int, bool) override {}
    void listen (const juce::MidiBuffer&);
    void readLinks (const juce::String&);
    juce::String writeLinks() const;
    static BusesProperties buses (bool side);
    static constexpr size_t most = Speakers::most;
    std::array<std::vector<double>, most> main, dry, line, held;
    std::array<std::vector<double>, 2> key;
    std::array<std::atomic<float>, most> tops {}, ins {}, outs {};
    std::array<std::vector<Speakers::Share>, Speakers::groups> mixes;
    Speakers places;
    int lanes = 2, arrivals = 2;
    std::atomic<int> watched { 0 };
    std::vector<double> level, extra;
    std::array<std::atomic<float>, 4> peaks {};
    state::Sides sides;
    Links links;
    juce::String firstBand;
    std::vector<std::atomic<bool>> quiet;
    std::atomic<bool> choosesPrograms { false }, fresh { false }, even { false }, finely { false };
    std::atomic<bool> controlled { true };
    std::atomic<float> evenedBy { 0 };
    double matched = 1, tallest = 0;
    bool played = false;
    std::atomic<int> program { -1 };
    int stride = 0, bank = 0;
    std::atomic<int> wanted { 0 };
    int head = 0, extraDelay = 0;
    bool wasFinest = false;
    juce::SmoothedValue<double> wet, plain;

public:
    Replay replay { *this };
};
