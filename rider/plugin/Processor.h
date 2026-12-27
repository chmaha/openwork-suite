#pragma once
#include "Base.h"
#include "Ride.h"
#include <mutex>

class RiderProcessor : public Base, private juce::Thread, private juce::ValueTree::Listener
{
public:
    using Aim = openwork::rider::Aim;
    enum Mode { oneVolume, riding, live };
    RiderProcessor();
    ~RiderProcessor() override;
    juce::AudioProcessorEditor* createEditor() override;
    bool canBlind() const override { return false; }
    void restartMeters() override;
    bool canMatch() const override { return false; }
    static const char* targetId (int aim);
    static const char* aimName (int aim);
    static const char* unitOf (int aim) { return aim == openwork::rider::truePeak ? "dBTP" : "LUFS"; }
    Mode mode() const { return (Mode) pick ("mode"); }
    Aim aim() const { return mode() == live ? openwork::rider::integrated : (Aim) pick ("aim"); }
    double target() const { return value (targetId (aim())); }

    void listen (bool);
    bool listening() const { return taking; }
    void forget();
    double older() const;
    void dropOlder();
    void setNonRealtime (bool) noexcept override;
    void open (const juce::File&);
    bool reading() const { return opening; }
    juce::String trouble() const { const std::lock_guard lock (desk); return problem; }
    juce::String source() const { const std::lock_guard lock (desk); return name; }

    struct View { openwork::rider::Fit fit; std::vector<float> course; double from = 0, seconds = 0, heard = 0; };
    std::shared_ptr<const View> view() const { const std::lock_guard lock (desk); return seen; }
    int turns() const { return turn; }
    double position() const { return where; }
    double volume() const { return wanted; }
    void settle();
    bool strange() const { return differs; }
    bool lost() const { return unplaced; }

    struct Marks { std::vector<openwork::rider::Edit> edits; std::vector<int> spared; bool operator== (const Marks&) const; };
    Marks marks() const { const std::lock_guard lock (desk); return kept; }
    void mark (const Marks&);
    void startHere();

    static constexpr int history = 3000;
    struct Past { float before = -100, after = -100, gain = 0; };
    Past past (int i) const { const auto& p = trail[(size_t) (i % history)]; return { p[0].load(), p[1].load(), p[2].load() }; }
    int lived() const { return trailed.load (std::memory_order_acquire); }
    openwork::rider::Reading liveBefore() const;
    openwork::rider::Reading liveAfter() const;

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

private:
    void begin (double rate, int block) override;
    int update() override;
    void work (const Block&) override;
    bool surrounds() const override { return true; }
    void run() override;
    void gather();
    void plan();
    void read (const juce::File&);
    void conclude();
    void ended();
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeRedirected (juce::ValueTree&) override { pull(); }
    void pull();
    void compare();
    struct Wish { std::array<float, 11> knobs {}; Marks marks; bool operator== (const Wish&) const = default; };
    Wish wish() const;
    openwork::rider::Pace pace() const;
    float finish (const Block&) override;

    openwork::rider::Recorder recorder, ear;
    static constexpr int room = 16384;
    juce::AbstractFifo queue { room };
    std::vector<openwork::rider::Level> levels = std::vector<openwork::rider::Level> ((size_t) room);
    std::mutex planning;
    mutable std::mutex desk;
    openwork::rider::Record record;
    std::shared_ptr<const View> seen = std::make_shared<View>();
    Wish planned;
    bool stale = true, unsaved = false;
    juce::String name, problem;
    juce::File file;
    std::atomic<bool> taking { false }, opening { false }, moved { false };
    std::atomic<int> turn { 0 };
    std::atomic<double> wanted { 0 }, where { 0 };
    long long own = 0;
    static constexpr int never = -2147483647;
    int newest = never, left = never;
    bool repeats = false;
    std::atomic<bool> played { false };
    std::atomic<int> blocks { 0 };

    struct Route { std::vector<float> curve, quick; double from = 0, flat = 0; };
    using Way = std::shared_ptr<const Route>;
    juce::SpinLock gate;
    Way fresh = std::make_shared<Route>(), spent, way = fresh;
    double goal (long long place, bool placed) const;
    double taken = 0;
    double current = 1, spare = 0, calm = 0.999, last = 1;
    bool starts = true;
    long long clocked = 0;

    openwork::rider::Leveller leveller;
    double gathered = 0, from = 0, to = 0;
    int parts = 0, since = 0;
    std::atomic<bool> again { false };
    std::array<openwork::Peaks, Speakers::most> finals;
    std::atomic<float> topIn { 0 }, topOut { 0 };
    std::vector<std::array<std::atomic<float>, 3>> trail = std::vector<std::array<std::atomic<float>, 3>> ((size_t) history);
    std::atomic<int> trailed { 0 };

    juce::AbstractFifo passing { 4096 };
    std::vector<openwork::rider::Level> passed = std::vector<openwork::rider::Level> (4096);
    double heardNow = 0, heardThen = 0;
    int compared = 0, apart = 0;
    std::atomic<bool> differs { false }, unplaced { false };
    Marks kept;
};
