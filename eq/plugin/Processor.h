#pragma once
#include "Base.h"
#include "Character.h"
#include "Engine.h"
#include "Linear.h"
#include "LowMono.h"
#include "Natural.h"

class EqProcessor : public Base
{
public:
    enum Field { on, shape, place, slope, frequency, gain, q, range, threshold, attack, release, external, spectral, density, sloped, active, ranged, low, high, moving, linked, crossed, fields };

    EqProcessor();
    static juce::String id (int band, Field field);
    using Base::value;
    juce::RangedAudioParameter& parameter (int band, Field field) const { return *handles[(size_t) band][(size_t) field]; }
    float value (int band, Field field) const { return values[(size_t) band][(size_t) field]->load (std::memory_order_relaxed); }
    openwork::eq::Band band (int index) const;
    double liveGain (int band) const { return std::abs (this->band (band).range) > 1e-6 ? engine.liveGain (band) : 0; }
    double spectralGain (double hz) const;
    double gainScale() const { return value ("scale") / 100; }
    bool linearPhase() const { return value ("mode") > 1.5f; }
    double lowMonoAt() const { const double hz = value ("lowmono"); return mono() || hz < 20 ? 0 : hz; }
    bool mono() const { return getMainBusNumOutputChannels() == 1; }
    bool usesSpectra() const;
    static juce::String slopeText (double slope);
    bool soloed() const override { return listen >= 0 || hear >= 0 || probe > 0 || onlyChange; }
    void attempt (int band, const openwork::eq::Band*);
    bool attempting (int band) const { return trials[(size_t) band].on.load (std::memory_order_relaxed) && value (band, on) < 0.5f; }
    juce::AudioProcessorEditor* createEditor() override;
    std::atomic<int> listen { -1 }, hear { -1 };
    std::atomic<float> probe { 0 };
    std::atomic<bool> onlyChange { false };

private:
    void begin (double rate, int block) override;
    int update() override;
    void work (const Block&) override;
    float finish (const Block&) override;
    int longest() const override { return linear.latency (openwork::eq::Linear::resolutions - 1); }
    static constexpr int naturalMode = 1, spectralMode = 2, linearMode = 4;
    int wantedMode() const;
    static int resolutionOf (int m) { return m >> 4; }
    int latencyOf (int m) const { return m & linearMode ? linear.latency (resolutionOf (m)) : (m & spectralMode ? spectra.latency (std::min (resolutionOf (m), openwork::eq::Spectral::resolutions - 1)) : 0) + (m & naturalMode ? openwork::eq::Natural::latency : 0); }
    void choose (int m);
    std::array<double, 3> gainsOut() const;

    openwork::eq::Engine engine;
    openwork::eq::Spectral spectra;
    openwork::eq::Linear linear;
    openwork::eq::Natural natural;
    openwork::eq::LowMono lowMono;
    openwork::eq::Character character;
    std::array<std::array<openwork::SvfState, 2>, 2> hearState;
    std::array<openwork::SvfState, 2> listenState;
    std::array<openwork::eq::Band, openwork::eq::maxBands> bands;
    std::array<std::array<juce::RangedAudioParameter*, fields>, openwork::eq::maxBands> handles {};
    std::array<std::array<std::atomic<float>*, fields>, openwork::eq::maxBands> values {};
    struct Trial { std::atomic<bool> on { false }, automatic { false }; std::atomic<int> shape { 0 }; std::atomic<float> order { 2 }, frequency { 1000 }, gain { 0 }, q { 0.7f }, range { 0 }; };
    std::array<Trial, openwork::eq::maxBands> trials;
    juce::SmoothedValue<double> change;
    int mode = 0, wanted = 0;
    double modeFade = 1, compensation = 1;
    bool spectralRan = false;
    std::array<juce::SmoothedValue<double>, 3> level;
};
