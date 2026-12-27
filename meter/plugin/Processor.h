#pragma once
#include "Heard.h"
#include "Kinds.h"
#include "Smart.h"
#include "Studio.h"

struct Goal { const char* name; float loudness, slack, peak; };
inline constexpr std::array<Goal, 6> goals {{ { "None", 0, 1, 0 }, { "Streaming", -14, 1, -1 }, { "Quiet streaming", -16, 1, -1 }, { "Broadcast, Europe", -23, 0.5f, -1 }, { "Broadcast, US", -24, 2, -2 }, { "Loud release", -9, 1, -1 } }};

struct Record
{
    juce::String name;
    float loudness = -100, dynamics = -1;
    openwork::Listen::Curve curve {};
};

class MeterProcessor : public Studio
{
public:
    static constexpr int own = (int) goals.size(), mine = own + 1, usual = mine + 1;
    MeterProcessor();
    juce::AudioProcessorEditor* createEditor() override;
    bool canBlind() const override { return false; }
    void restartMeters() override;
    juce::String called() const override { return "Loudness and Balance Meter"; }
    void pause (bool);
    bool paused() const { return dynamics.loud.paused; }
    openwork::meter::Heard heard;
    std::atomic<float> seat { 0 };
    std::atomic<bool> hissing { false }, listens { false };
    void sitAt (float decibels);
    void refer();

private:
    void begin (double rate, int block) override;
    int update() override { return 0; }
    bool surrounds() const override { return true; }
    void work (const Block&) override;
    openwork::meter::Hiss hiss;
    double hissed = 0, hissStep = 0;
    int hissLeft = 0;
};
