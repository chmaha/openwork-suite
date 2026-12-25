#pragma once
#include "Bands.h"
#include <array>
#include <atomic>
#include <cstddef>
#include <vector>

namespace openwork::eq
{
std::array<SvfCoefficients, 2> senseFilters (const Band& band, double rate);

class Engine
{
public:
    void prepare (double sampleRate);
    void reset();
    void setBand (int index, const Band& band);
    void process (double* left, double* right, int count, const double* sideLeft = nullptr, const double* sideRight = nullptr);
    void sense (const double* left, const double* right, int count, const double* sideLeft, const double* sideRight);
    double heardLevel (int index) const { return heard[(size_t) index].load (std::memory_order_relaxed); }
    double liveGain (int index) const { return live[(size_t) index].load (std::memory_order_relaxed); }

private:
    static constexpr int step = 16, tableSize = 17;
    using Set = std::array<SvfCoefficients, maxSections>;

    struct Slot
    {
        Band wanted, active;
        bool dirty = false, loaded = false, dynamic = false;
        int sections = 0, entries = 1;
        double wet = 0, level = -120, offset = 0, held = 0, usual = -120;
        double lift = 0, kept = 0;
        std::array<Set, tableSize> table;
        Set now;
        std::array<std::array<SvfState, maxSections>, 2> state;
        std::array<std::array<SvfState, 2>, 2> sense;
        std::array<SvfCoefficients, 2> senseFilter;
    };

    void build (Slot& slot) const;
    void run (Slot& slot, double* left, double* right, int count, const double* sideLeft, const double* sideRight, std::atomic<double>& shown);
    void follow (Slot& slot, const double* a, const double* b, int count, bool encode) const;
    static bool sameKind (const Band& a, const Band& b) { return a.shape == b.shape && a.place == b.place && (a.order == b.order || (a.order < brickwall && b.order < brickwall && a.shape != Shape::allPass)); }

    double rate = 48000;
    std::array<Slot, maxBands> slots;
    std::array<std::atomic<double>, maxBands> live {}, heard {};
};
}
