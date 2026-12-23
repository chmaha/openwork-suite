#pragma once
#include "Base.h"
#include "DeEsser.h"

class DeEsserProcessor : public Base
{
public:
    DeEsserProcessor();
    openwork::deesser::Settings settings() const;
    bool soloed() const override { return on ("removed") || on ("listen") || on ("caught"); }
    juce::AudioProcessorEditor* createEditor() override;

private:
    void begin (double rate, int) override;
    int update() override { engine.set (settings()); return engine.latency(); }
    void work (const Block&) override;
    double level (const char* id) const { return juce::Decibels::decibelsToGain ((double) value (id)); }
    openwork::deesser::DeEsser engine;
    double gainIn = 1, gainOut = 1, ease = 1;
};
