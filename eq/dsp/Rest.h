#pragma once
#include "Bands.h"
#include <array>
#include <atomic>
#include <vector>

namespace openwork::eq
{
// One dynamic gain for everything that no other dynamic band covers. It acts on
// the whole sound, and the shape of each of those bands takes it back again there.

class Rest
{
public:
    enum class Kind { down, up, expand };
    struct Wish
    {
        bool on = false;
        Kind kind = Kind::down;
        double threshold = -28, ratio = 3, range = 12, attack = 20, release = 200;
        bool operator== (const Wish&) const = default;
    };
    using Shares = std::array<double, maxBands>;
    static constexpr int points = 256, step = 16;
    static bool covers (const Band& b) { return b.on && std::abs (b.range) > 0.01 && hasGain (b.shape) && b.shape != Shape::tilt && b.shape != Shape::flatTilt; }
    static double hertz (int point) { return 10 * std::pow (2400.0, point / (points - 1.0)); }
    static double cover (const Band& b, double hz, double rate);
    static Shares shares (const std::array<Band, maxBands>& bands, double rate);
    static double wanted (const Wish& w, double level);

    void prepare (double sampleRate, int block);
    void reset();
    void set (const Wish& w, const std::array<Band, maxBands>& bands);
    bool active() const { return wish.on || running; }
    void sense (const double* left, const double* right, int count);
    void process (double* left, double* right, int count);
    void add (std::array<std::vector<double>, 4>& curves) const;
    double shown() const { return live.load (std::memory_order_relaxed); }

private:
    static constexpr int entries = 17;
    static constexpr double deep = 30;
    using Set = std::array<SvfCoefficients, maxSections>;
    struct Cover
    {
        Band band, next;
        bool loaded = false, dirty = false;
        int sections = 0;
        double share = 0, goal = 0, tuned = -1;
        std::array<Set, entries> table;
        Set now, ear, earGoal;
        std::array<std::array<SvfState, maxSections>, 2> state, earState;
        std::array<float, points> weight {};
    };
    void build (Cover&) const;
    void refresh (Cover&) const;
    void tune (Cover&) const;
    void hear (double peak, double passed);
    static Band bare (Band b);
    static Band narrowed (Band b, double rate);
    static bool sameKind (const Band& a, const Band& b) { return a.shape == b.shape && a.place == b.place && a.order == b.order; }
    static SvfCoefficients flat (const SvfCoefficients& c) { return { c.g, c.k, 1, 0, 0 }; }
    template <typename Pick> void through (Cover&, double* a, double* b, int count, Set& now, std::array<std::array<SvfState, maxSections>, 2>&, Pick&& goal, double pull) const;

    double rate = 48000, span = 12, level = -120, kept = 0, held = 0, wet = 0;
    bool running = false, fresh = true;
    Wish wish;
    std::array<Cover, maxBands> list;
    std::vector<double> gains, heardLeft, heardRight;
    std::atomic<double> live { 0 };
};
}
