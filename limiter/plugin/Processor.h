#pragma once
#include "Base.h"
#include "Catch.h"
#include "Dither.h"
#include "Firm.h"
#include "Solo.h"
#include "Stages.h"

class LimiterProcessor : public Base
{
public:
    float truePeak (int channel) { return exact[(size_t) channel].exchange (0, std::memory_order_relaxed); }
    float firmness (int channel) const { return firm[(size_t) channel].read(); }
    LimiterProcessor();
    openwork::limiter::Settings settings() const;
    float loudnessTarget() const { return tree.state.getProperty ("view_target", -14.0f); }
    void aimFor (float lufs) { tree.state.setProperty ("view_target", lufs, nullptr); }
    float real (float heard) const { return heard <= -70 ? heard : heard + (on ("unity") && ! on ("bypass") ? value ("gain") : 0); }
    float loudnessNow() const { return loudOut.restarting() ? -100.0f : real (loudOut.whole); }
    bool canMatch() const override { return loudnessNow() > -70 && ! on ("bypass") && ! on ("removed") && heard() < 0; }
    void match() override;
    static constexpr float mostGain = 30;
    float neededGain() const { return value ("gain") + loudnessTarget() - loudnessNow(); }
    float missed() const;
    juce::AudioProcessorEditor* createEditor() override;
    Catch caught;
    double rate() const { return speed; }
    float taken (int block) { return stripped[(size_t) block].exchange (0, std::memory_order_relaxed); }
    Tap before, after;
    std::atomic<int> range { -1 };
    bool canCompare() const { return ! on ("removed") && heard() < 0 && ! on ("bypass"); }
    float takenBy (int range) { return ranged[(size_t) range].exchange (0, std::memory_order_relaxed); }
    using Order = std::array<openwork::limiter::Kind, 4>;
    Order order() const;
    void arrange (const Order&);
    void press (const juce::String& id, float v);
    int heard() const { const int v = pick ("hear"); return v == 0 ? -1 : v == 1 ? 0 : v; }
    float cut (int c) { return cuts[(size_t) c].exchange (0, std::memory_order_relaxed); }

private:
    std::array<std::atomic<float>, Speakers::most> cuts {};
    std::array<std::atomic<float>, openwork::limiter::Master::blocks> stripped {};
    std::array<std::atomic<float>, openwork::limiter::Settings::ranges> ranged {};
    std::vector<float> waiting = std::vector<float> (32768);
    size_t passed = 0;
    void begin (double rate, int block) override;
    int update() override;
    int steady() const override { return std::max (limiters[0].latency (pick ("over")), limiters[0].latency (openwork::limiter::Chain::most)); }
    int doublings() const { return finest() ? openwork::limiter::Chain::most : pick ("over"); }
    bool rendered = false;
    std::atomic<float> edge { -100 };
    void work (const Block&) override;
    float finish (const Block&) override;
    bool audition (double* const* audio, int channels, int count) override;
    Solo solo;
    bool surrounds() const override { return true; }
    bool guardsLfe() const override { return true; }
    Lock lock() const override { return { "Keep the gain and output settings", { "gain", "ceiling", "offset", "unity", "true", "over", "bits", "shape" } }; }
    std::vector<openwork::limiter::Master> limiters = std::vector<openwork::limiter::Master> (1);
    std::array<openwork::Peaks, Speakers::most> watch;
    std::array<std::atomic<float>, Speakers::most> exact {};
    std::array<openwork::Firm, Speakers::most> firm;
    std::array<openwork::Dither, Speakers::most> dither;
    std::array<double, Speakers::most> lastIn {}, lastOut {};
    std::array<std::vector<double>, 2> front;
    std::vector<double> middle;
    juce::SmoothedValue<double> blocker;
};
