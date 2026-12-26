#pragma once
#include "Base.h"
#include "Catch.h"
#include "Field.h"
#include "Lean.h"
#include "Gate.h"
#include "Pick.h"

class GateProcessor : public Base, private juce::ValueTree::Listener
{
public:
    GateProcessor();
    ~GateProcessor() override { tree.state.removeListener (this); }
    openwork::gate::Settings settings() const;
    openwork::gate::Kind kind() const { return openwork::gate::styles[(size_t) pick ("style")].style.kind; }
    bool soloed() const override { return on ("removed") || on ("listen"); }
    juce::AudioProcessorEditor* createEditor() override;
    openwork::Bond::Part part (const Speakers::Pair&) const override;
    std::atomic<float> heard { -100 };
    std::atomic<bool> open { false };
    bool raises() const { return kind() == openwork::gate::Kind::raise; }
    const char* ratio() const { return raises() ? "upratio" : "ratio"; }
    const char* threshold() const { return raises() ? "upthreshold" : "threshold"; }
    Tap ear;
    Catch caught;
    openwork::gate::Examples taught() const { const juce::SpinLock::ScopedLockType guard (desk); return examples; }
    void teach (const openwork::gate::Examples&);
    template <typename Take> void collect (Take&& take) { fifo.read (fifo.getNumReady()).forEach ([&] (int i) { take (queue[(size_t) i]); }); }
    std::atomic<bool> looks { false };

private:
    void begin (double rate, int) override;
    int update() override;
    void read();
    void valueTreePropertyChanged (juce::ValueTree& t, const juce::Identifier& name) override { if (t == tree.state && name == lesson) read(); }
    void valueTreeRedirected (juce::ValueTree&) override { read(); }
    static const juce::Identifier lesson;
    openwork::gate::Pick finder;
    openwork::gate::Examples examples, used;
    juce::SpinLock desk;
    std::atomic<bool> lessonChanged { true };
    std::array<openwork::gate::Print, 128> queue;
    juce::AbstractFifo fifo { 128 };
    int steady() const override { return std::max (engines[0].latency (pick ("over")), engines[0].latency (openwork::gate::Gate::finest)); }
    openwork::gate::Settings running() const { auto s = settings(); if (finest()) s.oversample = openwork::gate::Gate::finest; return s; }
    void work (const Block&) override;
    double level (const char* id) const { return juce::Decibels::decibelsToGain ((double) value (id)); }
    bool surrounds() const override { return true; }
    Field field;
    Lean entering, leaving;
    std::vector<openwork::gate::Gate> engines { 1 };
    double side (const char* id, const char* balance, int channel) const;
    std::array<double, 2> gainIn { 1, 1 }, gainOut { 1, 1 };
    std::array<bool, 128> held {};
    double ease = 1;
};
