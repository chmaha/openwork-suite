#pragma once
#include "Advice.h"
#include "Base.h"
#include "Stereo.h"

class StereoProcessor : public Base, private juce::Thread
{
public:
    StereoProcessor();
    ~StereoProcessor() override;
    juce::AudioProcessorEditor* createEditor() override;
    bool soloed() const override { return pick ("hear") != 0; }
    static juce::String id (int point, const char* what) { return "p" + juce::String (point + 1) + what; }
    openwork::stereo::Curve curve() const;
    void draw (const openwork::stereo::Curve&);
    double rate() const { return speed; }
    bool settled() { const juce::SpinLock::ScopedLockType hold (desk); return ! waiting && ! ready && plain() == current; }
    Tap middles, sideways;

private:
    void begin (double rate, int block) override;
    int update() override;
    void work (const Block&) override;
    int longest() const override { return engine.longest(); }
    void run() override;
    using Made = std::shared_ptr<const openwork::stereo::Kernel>;
    void change();
    openwork::stereo::Stereo engine;
    std::array<const std::atomic<float>*, 3 * openwork::stereo::mostPoints> spots {};
    struct Plain
    {
        std::array<openwork::stereo::Point, openwork::stereo::mostPoints> points;
        int count = 0;
        double low = 0;
        bool operator== (const Plain&) const = default;
        openwork::stereo::Curve whole() const { return { { points.begin(), points.begin() + count }, low }; }
    };
    Plain plain() const;
    juce::SpinLock desk;
    Plain current, asked;
    bool waiting = false, ready = false;
    double asksAt = 48000;
    Made made, spent;
    std::vector<double> second;
    std::vector<float> m, d;
};
