#pragma once
#include "Base.h"
#include "Catch.h"
#include "Gate.h"

class GateProcessor : public Base
{
public:
    GateProcessor();
    openwork::gate::Settings settings() const;
    openwork::gate::Kind kind() const { return openwork::gate::styles[(size_t) pick ("style")].style.kind; }
    bool soloed() const override { return on ("removed") || on ("listen"); }
    juce::AudioProcessorEditor* createEditor() override;
    std::atomic<float> heard { -100 };
    std::atomic<bool> open { false };
    bool raises() const { return kind() == openwork::gate::Kind::raise; }
    const char* ratio() const { return raises() ? "upratio" : "ratio"; }
    const char* threshold() const { return raises() ? "upthreshold" : "threshold"; }
    Tap ear;
    Catch caught;

private:
    void begin (double rate, int) override;
    int update() override { engine.set (running()); return engine.latency(); }
    int steady() const override { return std::max (engine.latency (pick ("over")), engine.latency (openwork::gate::Gate::finest)); }
    openwork::gate::Settings running() const { auto s = settings(); if (finest()) s.oversample = openwork::gate::Gate::finest; return s; }
    void work (const Block&) override;
    double level (const char* id) const { return juce::Decibels::decibelsToGain ((double) value (id)); }
    openwork::gate::Gate engine;
    double side (const char* id, const char* balance, int channel) const;
    std::array<double, 2> gainIn { 1, 1 }, gainOut { 1, 1 };
    std::array<bool, 128> held {};
    double ease = 1;
};
