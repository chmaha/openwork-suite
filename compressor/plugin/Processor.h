#pragma once
#include "Base.h"
#include "Compressor.h"

class CompressorProcessor : public Base
{
public:
    enum Source { own, input, beat, notes };
    CompressorProcessor();
    openwork::compressor::Settings settings() const;
    bool overlaid() const { return view ("overlay", 0) != 0; }
    bool soloed() const override { return on ("removed") || on ("listen"); }
    juce::AudioProcessorEditor* createEditor() override;
    std::atomic<float> heard { -100 }, threshold { -18 };

private:
    void begin (double rate, int block) override;
    int update() override { compressor.set (settings()); return compressor.latency(); }
    void work (const Block&) override;
    openwork::compressor::Compressor compressor;
    std::array<std::vector<double>, 2> key;
    std::array<float, 128> held {};
    float loudest = 0;
};
