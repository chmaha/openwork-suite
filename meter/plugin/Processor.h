#pragma once
#include "Balance.h"
#include "Base.h"
#include "Course.h"
#include "Dynamics.h"
#include "Heard.h"
#include "Kinds.h"
#include "Smart.h"
#include <mutex>

struct Goal { const char* name; float loudness, slack, peak; };
inline constexpr std::array<Goal, 6> goals {{ { "None", 0, 1, 0 }, { "Streaming", -14, 1, -1 }, { "Quiet streaming", -16, 1, -1 }, { "Broadcast, Europe", -23, 0.5f, -1 }, { "Broadcast, US", -24, 2, -2 }, { "Loud release", -9, 1, -1 } }};

struct Record
{
    juce::String name;
    float loudness = -100, dynamics = -1;
    openwork::Listen::Curve curve {};
};

struct Piece
{
    juce::String name, loudest;
    juce::StringArray labels;
    double rate = 48000, seconds = 0;
    float whole = -100, range = 0, low = -100, high = -100, recent = -100, momentary = -100, peak = -100, dynamics = -1;
    openwork::meter::Trip trip;
    openwork::meter::Picture picture;
    openwork::Loudness::Tally tally;
    std::array<int, openwork::Dynamics::levels> often {};
};

class MeterProcessor : public Base
{
public:
    static constexpr int own = (int) goals.size(), mine = own + 1, usual = mine + 1;
    MeterProcessor();
    ~MeterProcessor() override;
    juce::AudioProcessorEditor* createEditor() override;
    void restartMeters() override;
    void pause (bool);
    bool paused() const { return dynamics.loud.paused; }
    float highestPeak() const { return juce::Decibels::gainToDecibels (dynamics.top.load(), -100.0f); }
    openwork::meter::Picture picture();
    int pictures() const { return number; }
    Piece piece (const juce::String& name);
    void close();
    void digest();
    std::atomic<bool> latest { false };
    openwork::Dynamics dynamics;
    openwork::meter::Course course;
    openwork::meter::Heard heard;
    std::atomic<float> seat { 0 };
    std::atomic<bool> hissing { false }, listens { false };
    void sitAt (float decibels);
    void refer();

private:
    struct Worker : juce::Thread
    {
        explicit Worker (MeterProcessor& p) : Thread ("Openwork meter"), owner (p) {}
        void run() override { while (! threadShouldExit()) { owner.digest(); wait (10); } }
        MeterProcessor& owner;
    };
    void begin (double rate, int block) override;
    int update() override { return 0; }
    bool surrounds() const override { return true; }
    int watched = 0;
    void work (const Block&) override;
    openwork::meter::Balance balance;
    openwork::meter::Hiss hiss;
    double hissed = 0, hissStep = 0;
    int hissLeft = 0;
    std::mutex desk;
    std::atomic<bool> again { false };
    std::atomic<int> number { 0 };
    int seen = 0;
    std::array<std::vector<float>, 2> part;
    Worker worker { *this };
};
