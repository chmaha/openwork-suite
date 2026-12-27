#pragma once
#include "Codec.h"
#include "Peaks.h"
#include <atomic>
#include "Phones.h"
#include "Systems.h"

namespace openwork::monitor
{
struct Settings
{
    int system = -1, place = 0;
    Choice codec;
    bool lost = false, phones = true, corrects = false, even = true, passes = false, instant = false;
    Dials dials;
    double amount = 1, level = 0;
};

class Monitor
{
public:
    void prepare (double rate, const void* rooms, size_t size);
    void correct (const Profile&);
    void want (const Settings&);
    int latency() const { return codec < 0 ? 0 : rounds[(size_t) codec].latency(); }
    static int longest (double rate);
    void process (double* left, double* right, const double* dryLeft, const double* dryRight, int count);
    double held() const { return lowest; }
    void forgetPeaks() { again = true; }
    float topBefore() const { return tops[0]; }
    float topAfter() const { return tops[1]; }
    double evened() const { return slots[(size_t) active].gain; }
    double decibels (double hz) const;
    const Rooms& measured() const { return *rooms; }
    static const std::vector<Choice>& codecs();
    static bool evens (int system) { return system != sides && system != bass && system != fast; }

private:
    struct Slot
    {
        Voice voice;
        std::array<Section, 2> before, after;
        double in = 0, out = 0, gain = 1;
        long long heard = 0;
    };
    double usual (const Voice::Key&) const;
    void start (int slot, Voice::Key);
    void measure (Slot&, double inLeft, double inRight, double outLeft, double outRight);
    double rate = 48000;
    std::shared_ptr<const Rooms> rooms;
    std::vector<Round> rounds;
    std::array<Peaks, 4> peaks;
    std::array<std::atomic<float>, 2> tops {};
    std::atomic<bool> again { false };
    std::array<Slot, 2> slots;
    std::array<std::array<double, 4>, systems> learned {};
    Settings s;
    Profile profile;
    Row correction;
    std::vector<Spot> scaled;
    double corrected = 1, correctedShare = 0, shapedAmount = -1;
    std::vector<std::array<double, 2>> line;
    size_t spot = 0;
    int codec = -1, asked = -1, active = 0, warming = 0, quiet = 0;
    double blend = 0, open = 1, sound = 1, level = 1, guard = 1, lowest = 1, lostShare = 0;
    bool fresh = true;
    Dials smooth;
};
}
