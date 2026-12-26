#pragma once
#include "Base.h"
#include "Needle.h"
#include "Strip.h"

class StripProcessor : public Base
{
public:
    StripProcessor();
    openwork::strip::Settings settings() const;
    openwork::strip::Order order() const;
    void arrange (const openwork::strip::Order&);
    void press (const juce::String& id, float v);
    juce::AudioProcessorEditor* createEditor() override;
    double rate() const { return speed; }
    static constexpr double zero = -18;
    std::array<std::atomic<float>, 2> needle { -100.0f, -100.0f };
    std::atomic<float> heat { 0 }, gateDown { -1 }, compDown { -1 };

private:
    void begin (double rate, int) override;
    int update() override;
    void work (const Block&) override;
    double level (const char* id) const { return juce::Decibels::decibelsToGain ((double) value (id)); }
    double leaving (int channel) const;
    openwork::strip::Strip engine;
    double ease = 1, entering = 1;
    std::array<double, 2> gone { 1, 1 };
    std::array<openwork::strip::Needle, 2> swing;
};
