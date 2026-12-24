#pragma once
#include "Base.h"
#include "Dither.h"
#include "Bands.h"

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
    void capture (bool on);
    bool capturing() const { return taking; }
    double captured() const { return (double) juce::jmin (kept.load(), (long long) roomFor()) / speed; }
    std::vector<float> take();
    double rate() const { return speed; }
    static constexpr int longestCapture = 60;
    float cut (int c) { return cuts[(size_t) c].exchange (0, std::memory_order_relaxed); }

    float cutOf (int band) { return shares[(size_t) band].exchange (0, std::memory_order_relaxed); }
    static constexpr const char* edgeNames[] { "low", "middle", "high" };
    std::atomic<int> solo { -1 };

private:
    std::array<std::atomic<float>, 2> cuts {};
    std::array<std::atomic<float>, openwork::limiter::Settings::bands + 1> shares {};
    size_t roomFor() const { return ring.size() / 2; }
    void record (const Block&);
    std::vector<float> ring;
    juce::SpinLock ringLock;
    double ringRate = 0;
    std::atomic<long long> kept { 0 };
    std::atomic<bool> taking { false };
    void begin (double rate, int block) override;
    int update() override;
    void work (const Block&) override;
    float finish (const Block&) override;
    openwork::limiter::Master limiter;
    std::array<openwork::Peaks, 2> watch;
    std::array<openwork::Dither, 2> dither;
    std::array<double, 2> lastIn {}, lastOut {};
    juce::SmoothedValue<double> blocker;
};
