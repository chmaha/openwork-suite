#pragma once
#include "Base.h"
#include "Catch.h"
#include "Dither.h"
#include "Stages.h"

class LimiterProcessor : public Base
{
public:
    LimiterProcessor();
    openwork::limiter::Settings settings() const;
    float loudnessTarget() const { return tree.state.getProperty ("view_target", -14.0f); }
    void aimFor (float lufs) { tree.state.setProperty ("view_target", lufs, nullptr); }
    float real (float heard) const { return heard <= -70 ? heard : heard + (on ("unity") && ! on ("bypass") ? value ("gain") : 0); }
    float loudnessNow() const { return real (loudOut.whole); }
    bool canMatch() const override { return loudnessNow() > -70 && ! on ("bypass") && ! on ("removed") && heard() < 0; }
    void match() override;
    juce::AudioProcessorEditor* createEditor() override;
    Catch caught;
    double rate() const { return speed; }
    float taken (int block) { return stripped[(size_t) block].exchange (0, std::memory_order_relaxed); }
    Tap before, after;
    bool canCompare() const { return ! on ("removed") && heard() < 0 && ! on ("bypass"); }
    float takenBy (int range) { return ranged[(size_t) range].exchange (0, std::memory_order_relaxed); }
    using Order = std::array<openwork::limiter::Kind, 4>;
    Order order() const;
    void arrange (const Order&);
    void press (const juce::String& id, float v);
    int heard() const { const int v = pick ("hear"); return v == 0 ? -1 : v == 1 ? 0 : v; }
    float cut (int c) { return cuts[(size_t) c].exchange (0, std::memory_order_relaxed); }

private:
    std::array<std::atomic<float>, 2> cuts {};
    std::array<std::atomic<float>, openwork::limiter::Master::blocks> stripped {};
    std::array<std::atomic<float>, openwork::limiter::Settings::ranges> ranged {};
    std::vector<float> waiting = std::vector<float> (32768);
    size_t passed = 0;
    void begin (double rate, int block) override;
    int update() override;
    int steady() const override { return std::max (limiter.latency (pick ("over")), limiter.latency (openwork::limiter::Chain::most)); }
    int doublings() const { return finest() ? openwork::limiter::Chain::most : pick ("over"); }
    bool rendered = false;
    void work (const Block&) override;
    float finish (const Block&) override;
    openwork::limiter::Master limiter;
    std::array<openwork::Peaks, 2> watch;
    std::array<openwork::Dither, 2> dither;
    std::array<double, 2> lastIn {}, lastOut {};
    juce::SmoothedValue<double> blocker;
};
