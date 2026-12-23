#pragma once
#include "Base.h"
#include "DeEsser.h"

class DeEsserProcessor : public Base
{
public:
    DeEsserProcessor();
    openwork::deesser::Settings settings() const;
    bool soloed() const override { return on ("removed") || on ("listen"); }
    juce::AudioProcessorEditor* createEditor() override;

private:
    void begin (double rate, int) override { engine.set (settings()); engine.prepare (rate); }
    int update() override { engine.set (settings()); return engine.latency(); }
    void work (const Block&) override;
    openwork::deesser::DeEsser engine;
};
