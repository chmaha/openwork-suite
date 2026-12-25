#pragma once
#include "Base.h"
#include "Catch.h"
#include "Reverb.h"

class ReverbProcessor : public Base
{
public:
    enum Field { on, shape, frequency, amount, q, off, slope, place, reach, fields };
    static bool has (int graph, int field) { return graph == 1 || field < slope || field == reach; }
    enum Graph { time, tone };
    static constexpr int bands = openwork::reverb::bands;
    static constexpr std::array<double, 15> beats { 0.125, 0.25, 0.5, 1, 2, 0.1875, 0.375, 0.75, 1.5, 3, 1 / 12.0, 1 / 6.0, 1 / 3.0, 2 / 3.0, 4 / 3.0 };

    ReverbProcessor();
    static juce::String id (int graph, int band, Field);
    float value (int graph, int band, Field f) const { return *raw[(size_t) graph][(size_t) band][(size_t) f]; }
    using Base::value;
    using Base::put;
    void put (int graph, int band, Field f, float v) { Base::put (id (graph, band, f), v); }
    openwork::eq::Band band (int graph, int index) const;
    static openwork::eq::Shape shapeOf (int graph, int index);
    openwork::reverb::Settings settings() const;
    int group (int graph, int band) const { return (int) value (graph, band, reach); }
    bool shows (int graph, int band) const;

    // Speakers

    struct Tilt { const char* id; const char* name; const char* tip; };
    static const std::array<Tilt, 10> tilts;
    static juce::String rowId (Speakers::Row, const char* what);
    std::vector<double> towards() const;
    openwork::reverb::Settings settings (const Speakers::Pair&, double toward) const;
    void take (const openwork::reverb::Settings&);
    void suggest (const openwork::reverb::Settings&, bool keepMix);
    bool keepsMix() const { return value ("mix") > 99.5f || view ("lockmix", 0) != 0; }
    double getTailLengthSeconds() const override;
    juce::AudioProcessorEditor* createEditor() override;
    Tap tail;
    Catch caught;

private:
    void draw (int graph, const std::array<openwork::eq::Band, bands>&);
    void begin (double rate, int block) override;
    int update() override { return 0; }
    void work (const Block&) override;
    bool surrounds() const override { return true; }
    openwork::reverb::Settings plain() const;
    struct Voice { openwork::reverb::Reverb engine; Speakers::Pair pair; double toward = 0; std::vector<double> twin; };
    std::vector<std::unique_ptr<Voice>> voices;
    openwork::reverb::Halls halls;
    std::array<std::array<std::atomic<float>*, 3>, Speakers::rows> rowRaw {};
    std::array<std::atomic<float>*, 10> tiltRaw {};
    std::atomic<float>* shareRaw = nullptr;
    std::array<std::array<std::array<std::atomic<float>*, fields>, bands>, 2> raw {};
    std::vector<float> seen;
    std::array<double, 2> leaning { 1, 1 };
    std::atomic<double> tempo { 120 };
};
