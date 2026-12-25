#pragma once
#include "Base.h"
#include "Catch.h"
#include "Field.h"
#include "Lean.h"
#include "Multiband.h"

class MultibandProcessor : public Base
{
public:
    enum Field { used, on, solo, mute, low, high, lowSlope, highSlope, level, threshold, range, ratio, knee, attack, release, look, link, mode, external, ranged, hear, sideLow, sideHigh, place, balance, only, fields };
    static constexpr int bands = openwork::multiband::bands;

    MultibandProcessor();
    static juce::String prefix (int band) { return "b" + juce::String (band + 1) + "_"; }
    static juce::String id (int band, Field);
    using Base::value;
    using Base::put;
    float value (int band, Field f) const { return *raw[(size_t) band][(size_t) f]; }
    bool is (int band, Field f) const { return value (band, f) > 0.5f; }
    void put (int band, Field f, float v) { Base::put (id (band, f), v); }
    juce::RangedAudioParameter& parameter (int band, Field f) const { return *tree.getParameter (id (band, f)); }
    openwork::multiband::Band band (int) const;
    openwork::multiband::Settings settings() const;
    bool soloed() const override;
    juce::AudioProcessorEditor* createEditor() override;
    std::array<std::atomic<float>, bands> loud, moved;
    Catch caught, aside;

private:
    void begin (double rate, int block) override;
    int update() override;
    void work (const Block&) override;
    bool surrounds() const override { return true; }
    std::vector<openwork::multiband::Multiband> engines { 1 };
    ::Field field;
    Lean entering, leaving;
    std::array<std::array<std::atomic<float>*, fields>, bands> raw {};
    std::atomic<float>*phase, *mix, *output, *input, *ahead;
    double gainIn = 1, gainOut = 1, ease = 1;
};
