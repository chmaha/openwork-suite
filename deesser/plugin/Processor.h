#pragma once
#include "Base.h"
#include "Catch.h"
#include "Field.h"
#include "DeEsser.h"

class DeEsserProcessor : public Base
{
public:
    DeEsserProcessor();
    openwork::deesser::Settings settings() const;
    bool soloed() const override { return on ("removed") || on ("listen") || on ("caught"); }
    juce::AudioProcessorEditor* createEditor() override;
    openwork::Bond::Part part (const Speakers::Pair&) const override;
    std::atomic<float> loud { -100 };
    Tap ear;
    Catch caught;
    std::array<std::atomic<float>, openwork::deesser::Shaper::count> bandLevel {}, bandCut {};
    std::atomic<float> evenly { 0 };

private:
    void begin (double rate, int) override;
    int update() override;
    bool surrounds() const override { return true; }
    openwork::deesser::Settings fit (openwork::deesser::Settings, size_t pair) const;
    void work (const Block&) override;
    double level (const char* id) const { return juce::Decibels::decibelsToGain ((double) value (id)); }
    std::vector<openwork::deesser::DeEsser> engines { 1 };
    Field field;
    double side (const char* id, const char* balance, int channel) const;
    std::array<double, 2> gainIn { 1, 1 }, gainOut { 1, 1 };
    double ease = 1;
};
