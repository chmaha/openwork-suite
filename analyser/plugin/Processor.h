#pragma once
#include "Measure.h"
#include "Options.h"
#include "Peaks.h"
#include "Studio.h"

// A spectrum to compare with, for each choice of sides

struct Kept
{
    static constexpr int points = 480;
    juce::String name;
    std::array<std::vector<float>, openwork::analyser::Mean::sides> levels;
    juce::String text() const;
    static std::shared_ptr<const Kept> read (const juce::String&);
};

class AnalyserProcessor : public Studio
{
public:
    using Set = openwork::analyser::Set;
    static constexpr int stored = 8192;
    AnalyserProcessor();
    juce::AudioProcessorEditor* createEditor() override;
    bool canBlind() const override { return false; }
    void restartMeters() override;
    void onlyMeasure() override { keep ({}); }
    void beat() override;
    void setStateInformation (const void*, int) override;
    void getStateInformation (juce::MemoryBlock&) override;
    void hold (std::shared_ptr<const Kept> k) { const juce::SpinLock::ScopedLockType lock (shelf); reference.swap (k); }
    std::shared_ptr<const Kept> kept() const { const juce::SpinLock::ScopedLockType lock (shelf); return reference; }
    int get (Set s) const { return values[(size_t) s].load (std::memory_order_relaxed); }
    void choose (Set, int);
    void refer();
    openwork::analyser::Plan plan() const { return openwork::analyser::Plan::read (tree.state.getProperty ("view_plan", begins).toString().toStdString()); }
    void keep (const openwork::analyser::Plan&);
    juce::String layoutName() const { return tree.state.getProperty ("view_layout", "Overview"); }
    void called (const juce::String& name) { tree.state.setProperty ("view_layout", name, nullptr); }
    bool works (int module) const { return (active.load (std::memory_order_relaxed) & (1 << module)) != 0; }
    double rate() const { return speed; }
    int restarts() const { return serial.load(); }

    struct Moment { float momentary, recent; };
    int moments() const { return written.load (std::memory_order_acquire); }
    Moment moment (int i) const { const auto k = (size_t) (i & (stored - 1)); return { past[k].load (std::memory_order_relaxed), pastRecent[k].load (std::memory_order_relaxed) }; }
    int channels() const { return count.load(); }
    std::array<openwork::analyser::Held, Speakers::most> tops, averages, peaks;
    std::array<std::atomic<float>, Speakers::most> highest {}, sampled {};
    std::array<openwork::analyser::Held, 2> swing, programme;
    struct Look { std::array<openwork::analyser::Bits::Count, 2> now, all; };
    Look look() const { const juce::SpinLock::ScopedLockType hold (desk); return shown; }
    std::atomic<bool> frozen { false };
    struct Tilt { std::atomic<bool> heard { false }; std::atomic<float> lean { 0 }, loss { 0 }; } lately, since;
    struct Over { float time, top; };
    int overs() const { return overCount.load (std::memory_order_acquire); }
    Over over (int i) const { const auto& o = overAt[(size_t) (i % (int) overAt.size())]; return { o[0].load (std::memory_order_relaxed), o[1].load (std::memory_order_relaxed) }; }
    static const char* const start;

    void startLikeThis();
    void startUsual();

private:
    juce::String begins = start;
    std::array<int, openwork::analyser::settings> usual {};
    void begin (double rate, int block) override;
    int update() override { return 0; }
    bool surrounds() const override { return true; }
    void work (const Block&) override;
    void clear();
    std::array<std::atomic<int>, openwork::analyser::settings> values {};
    std::atomic<int> active { 0 }, serial { 0 }, written { 0 }, count { 2 };
    std::atomic<bool> again { false };
    std::array<std::atomic<float>, stored> past {}, pastRecent {};
    int tenth = 0;
    mutable juce::SpinLock shelf;
    std::shared_ptr<const Kept> reference;
    struct Sum { double left = 0, right = 0, middle = 0; };
    Sum glide, total;
    std::array<std::array<std::atomic<float>, 2>, 64> overAt {};
    std::atomic<int> overCount { 0 };
    int beats = 0, overLimit = 0, heardGroup = -1;
    bool above = false;
    std::array<openwork::Peaks, Speakers::most> fine;
    std::array<openwork::Average, Speakers::most> average;
    std::array<openwork::Needle, 2> needle;
    std::array<openwork::Programme, 2> first, second;
    std::array<openwork::analyser::Bits::Count, 2> now, all;
    int counted = 0;
    mutable juce::SpinLock desk;
    Look shown;
    std::array<std::vector<Speakers::Share>, Speakers::groups> shares;
};
