#pragma once
#include "Base.h"
#include "Finder.h"
#include "Shift.h"
#include <mutex>

class AlignProcessor : public Base, private juce::Thread
{
public:
    AlignProcessor();
    ~AlignProcessor() override;
    juce::AudioProcessorEditor* createEditor() override;
    Lock lock() const override { return { "Keep the delay", { "delay", "tape" } }; }

    struct View { openwork::align::Answer answer; double level = 0, tape = 0, part = 0; };
    std::shared_ptr<const View> view() const { const std::lock_guard hold (desk); return seen; }
    void listen (bool);
    bool listening() const { return taking; }
    bool deaf() const { return taking && missing > 3; }
    void forget();
    double mark() const;
    void place (double ms);
    void byFinder() { chosenPlace = byItself; }
    void use();
    bool inUse() const { return mark() >= 0 && value ("delay") > 0 && std::abs (value ("delay") - mark()) < 0.06; }
    double total() const { return value ("delay") < 0.005f ? 0 : value ("delay") + value ("later"); }

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

private:
    void begin (double rate, int block) override;
    int update() override;
    void work (const Block&) override;
    void run() override;
    void gather();
    void conclude();
    void settle();
    static constexpr double byItself = -1000;

    openwork::align::Shift shift;
    openwork::align::Finder finder;
    static constexpr int room = 1 << 18;
    juce::AbstractFifo queue { room };
    std::vector<float> spots = std::vector<float> ((size_t) room), mains = spots;
    std::mutex planning;
    mutable std::mutex desk;
    std::vector<openwork::align::Curve> heard;
    double spotSum = 0, mainSum = 0;
    std::shared_ptr<const View> seen = std::make_shared<View>();
    std::atomic<bool> taking { false };
    std::atomic<double> chosenPlace { byItself }, missing { 0 };
};
