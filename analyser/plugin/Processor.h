#pragma once
#include "Measure.h"
#include "Options.h"
#include "Peaks.h"
#include "Studio.h"

class AnalyserProcessor : public Studio
{
public:
    using Set = openwork::analyser::Set;
    static constexpr int kept = 8192;
    AnalyserProcessor();
    juce::AudioProcessorEditor* createEditor() override;
    void restartMeters() override;
    void onlyMeasure() override { keep ({}); }
    void setStateInformation (const void*, int) override;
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
    Moment moment (int i) const { const auto k = (size_t) (i & (kept - 1)); return { past[k].load (std::memory_order_relaxed), pastRecent[k].load (std::memory_order_relaxed) }; }
    int channels() const { return count.load(); }
    std::array<openwork::analyser::Held, Speakers::most> tops, averages, peaks;
    std::array<std::atomic<float>, Speakers::most> highest {}, sampled {};
    std::array<openwork::analyser::Held, 2> swing, programme;
    struct Look { std::array<openwork::analyser::Bits::Count, 2> now, all; };
    Look look() const { const juce::SpinLock::ScopedLockType hold (desk); return shown; }
    std::atomic<bool> frozen { false };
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
    std::array<std::atomic<float>, kept> past {}, pastRecent {};
    int tenth = 0;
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
