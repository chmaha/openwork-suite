#pragma once
#include "Base.h"
#include "Catch.h"
#include "Compressor.h"

class CompressorProcessor : public Base
{
public:
    enum Source { own, input, beat, notes };
    enum Field { used, active, shape, slope, place, frequency, gain, q, reach, fields };
    static constexpr int bands = openwork::compressor::sideBands;
    static constexpr std::array<float, 10> slopes { 3, 6, 12, 18, 24, 36, 48, 72, 96, 100 };
    CompressorProcessor();
    openwork::compressor::Settings settings() const;
    static juce::String prefix (int band) { return "s" + juce::String (band + 1) + "_"; }
    static juce::String id (int band, Field);
    using Base::value;
    using Base::put;
    float value (int band, Field f) const { return *raw[(size_t) band][(size_t) f]; }
    void put (int band, Field f, float v) { Base::put (id (band, f), v); }
    juce::RangedAudioParameter& parameter (int band, Field f) const { return *tree.getParameter (id (band, f)); }
    openwork::eq::Band band (int) const;
    bool hears() const { return value ("source") < 1.5f; }
    enum Curve { beside, over, hidden };
    int curve() const { return juce::jlimit (0, 2, view ("overlay", 0)); }
    bool overlaid() const { return curve() == over; }
    bool watches() const { return ! hears() || on ("listen") || pick ("source") == input; }
    bool soloed() const override { return on ("removed") || on ("listen"); }
    juce::AudioProcessorEditor* createEditor() override;
    openwork::Bond::Part part (const Speakers::Pair&) const override;
    std::atomic<float> heard { -100 }, threshold { -18 }, width { -100 }, sideDown { 0 }, recovery { 0 };
    static constexpr size_t points = 128;
    static double placeHertz (size_t i) { return 20 * std::pow (1000.0, (double) i / (points - 1)); }
    std::array<std::atomic<float>, points> placeLevel {}, placeTaken {};
    std::atomic<float> placeDelay { 0 };
    bool placing() const { return openwork::compressor::Compressor::spreadsOut (settings()); }
    Tap keyBefore, keyAfter;
    Catch caught;

private:
    void begin (double rate, int block) override;
    int update() override;
    bool surrounds() const override { return true; }
    Lock lock() const override { return { "Keep Follow level", { "follow" } }; }
    openwork::compressor::Settings fit (openwork::compressor::Settings, size_t pair) const;
    int steady() const override { return std::max (engines[0].latency (pick ("over")), engines[0].latency (openwork::compressor::Compressor::finest)); }
    openwork::compressor::Settings running() const { auto s = settings(); if (finest()) s.oversample = openwork::compressor::Compressor::finest; return s; }
    void work (const Block&) override;
    void tell();
    std::vector<openwork::compressor::Compressor> engines = std::vector<openwork::compressor::Compressor> (1);
    std::array<std::vector<double>, 2> key;
    std::vector<double> middle;
    std::array<std::array<std::atomic<float>*, fields>, bands> raw {};
    std::array<float, 128> held {};
    float loudest = 0;
    double trigger = -100;
};
