#pragma once
#include "Base.h"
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

private:
    void begin (double rate, int) override;
    int update() override { engine.set (settings()); return engine.latency(); }
    void work (const Block&) override;
    double level (const char* id) const { return juce::Decibels::decibelsToGain ((double) value (id)); }
    openwork::gate::Gate engine;
    double gainIn = 1, gainOut = 1, ease = 1;
};
