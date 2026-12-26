#pragma once
#include "Balance.h"
#include "Base.h"
#include "Course.h"
#include "Dynamics.h"
#include <mutex>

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

// A plugin that measures all it hears, for a report

class Studio : public Base
{
public:
    using Base::Base;
    ~Studio() override { worker.stopThread (4000); }
    void restartMeters() override;
    float highestPeak() const { return juce::Decibels::gainToDecibels (dynamics.top.load(), -100.0f); }
    openwork::meter::Picture picture();
    int pictures() const { return number; }
    Piece piece (const juce::String& name);
    void close();
    void digest();
    virtual void onlyMeasure() {}
    virtual void beat() {}
    std::atomic<bool> latest { false };
    openwork::Dynamics dynamics;
    openwork::meter::Course course;

protected:
    void ready (double rate);
    void study (const Block&);
    std::atomic<bool> afresh { false };

private:
    struct Worker : juce::Thread
    {
        explicit Worker (Studio& p) : Thread ("Openwork meter"), owner (p) {}
        void run() override { while (! threadShouldExit()) { owner.digest(); wait (10); } }
        Studio& owner;
    };
    openwork::meter::Balance balance;
    std::mutex desk;
    std::atomic<int> number { 0 };
    int seen = 0, watched = 0;
    std::array<std::vector<float>, 2> part;
    Worker worker { *this };
};
