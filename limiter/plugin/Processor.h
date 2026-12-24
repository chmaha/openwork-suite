#pragma once
#include "Base.h"
#include "Dither.h"
#include "Chain.h"

class LimiterProcessor : public Base
{
public:
    LimiterProcessor();
    openwork::limiter::Settings settings() const;
    float loudnessTarget() const { return tree.state.getProperty ("view_target", -14.0f); }
    void aimFor (float lufs) { tree.state.setProperty ("view_target", lufs, nullptr); }
    float real (float heard) const { return heard <= -70 ? heard : heard + (on ("unity") && ! on ("bypass") ? value ("gain") : 0); }
    float loudnessNow() const { return real (loudOut.whole); }
    bool canMatch() const override { return loudnessNow() > -70 && ! on ("bypass") && ! on ("removed"); }
    void match() override;
    bool canShape() const { return speed < 50000; }
    juce::AudioProcessorEditor* createEditor() override;
    float cut (int c) { return cuts[(size_t) c].exchange (0, std::memory_order_relaxed); }

private:
    std::array<std::atomic<float>, 2> cuts {};
    void begin (double rate, int block) override;
    int update() override;
    void work (const Block&) override;
    float finish (const Block&) override;
    openwork::limiter::Chain limiter;
    std::array<openwork::limiter::Peaks, 2> watch;
    std::array<openwork::Dither, 2> dither;
    std::array<double, 2> lastIn {}, lastOut {};
    juce::SmoothedValue<double> blocker;
};
