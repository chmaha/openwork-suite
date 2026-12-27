#pragma once
#include "Base.h"
#include "Monitor.h"
#include <thread>

// A finished song to compare with, read in the background

struct Song
{
    juce::String name, path;
    std::array<std::vector<float>, 2> sound;
    float whole = -100;
};

class MonitorProcessor : public Base
{
public:
    MonitorProcessor();
    ~MonitorProcessor() override;
    juce::AudioProcessorEditor* createEditor() override;
    bool canBlind() const override { return false; }
    void setStateInformation (const void*, int) override;

    static const juce::StringArray& systems();
    static juce::StringArray rates (int codec);
    static openwork::monitor::Choice codec (int kind, int rate);
    int system() const { return on ("systemon") ? pick ("system") : -1; }
    bool phones() const { return pick ("listen") == 0; }
    openwork::monitor::Choice codec() const;
    openwork::monitor::Dials dials() const;
    std::shared_ptr<const openwork::monitor::Rooms> rooms() const;
    double rate() const { return speed; }

    bool profile (const juce::File&);
    void profile (const juce::String& name, const juce::String& text);
    juce::String profileName() const { return tree.state.getProperty ("view_profile_name").toString(); }
    juce::String profileText() const { return tree.state.getProperty ("view_profile").toString(); }

    void refer (const juce::File&);
    void rewind() { again = true; }
    juce::String songName() const { const juce::SpinLock::ScopedLockType hold (shelf); return song != nullptr ? song->name : juce::String(); }
    bool reading() const { return busy; }
    bool failed() const { return broken; }
    float progress() const { return place.load(); }
    float guarded() const { return guard.load(); }
    void restartMeters() override { Base::restartMeters(); engine.forgetPeaks(); }
    float peakBefore() const { return juce::Decibels::gainToDecibels (engine.topBefore(), -100.0f); }
    float peakAfter() const { return juce::Decibels::gainToDecibels (engine.topAfter(), -100.0f); }
    float evenness() const { return even.load(); }
    bool exports() const { return exporting.load(); }

private:
    void begin (double rate, int block) override;
    int update() override;
    int longest() const override { return openwork::monitor::Monitor::longest (speed); }
    void work (const Block&) override;
    void read (juce::File, double rate);
    openwork::monitor::Monitor engine;
    openwork::monitor::Profile profileNow;
    mutable juce::SpinLock shelf, desk;
    std::shared_ptr<const Song> song, playing;
    std::vector<std::shared_ptr<const Song>> old;
    std::thread reader;
    std::atomic<bool> busy { false }, broken { false }, stop { false }, again { false }, exporting { false }, corrected { true };
    std::atomic<float> place { 0 }, guard { 1 }, even { 1 };
    size_t at = 0;
    double share = 0, lift = 1;
    double readAt = 0;
    std::vector<double> second, spare;
};
