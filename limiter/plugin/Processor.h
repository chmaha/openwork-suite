#pragma once
#include "Base.h"
#include "Dither.h"
#include "Limiter.h"

class LimiterProcessor : public Base
{
public:
    LimiterProcessor();
    openwork::limiter::Settings settings() const;
    float loudnessTarget() const { return tree.state.getProperty ("view_target", -14.0f); }
    void aimFor (float lufs) { tree.state.setProperty ("view_target", lufs, nullptr); }
    float loudnessNow() const { const float heard = loudOut.whole; return heard <= -70 ? heard : heard + (on ("unity") ? value ("gain") : 0); }
    bool canMatch() const override { return loudnessNow() > -70 && ! on ("bypass") && ! on ("removed"); }
    void match() override;
    bool canShape() const { return speed < 50000; }
    juce::AudioProcessorEditor* createEditor() override;

private:
    void begin (double rate, int block) override;
    int update() override;
    void work (const Block&) override;
    float finish (const Block&) override;
    openwork::limiter::Limiter limiter;
    std::array<openwork::limiter::Peaks, 2> watch;
    std::array<openwork::Dither, 2> dither;
    std::array<double, 2> lastIn {}, lastOut {};
    juce::SmoothedValue<double> blocker;
};
