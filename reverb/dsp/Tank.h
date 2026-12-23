#pragma once
#include "Decay.h"
#include "Random.h"

namespace openwork::reverb
{
inline constexpr int lines = 32, chunk = 32, taps = 4;
using Rows = std::array<std::array<float, chunk>, lines>;
using Frames = std::array<std::array<float, lines>, chunk>;

struct Balance
{
    std::array<double, taps> spread { 0, 0.4, 0.7, 0.6 };
    double near = 1, level = 1, own = 0.9, cross = 0.44;
};

class Tank
{
public:
    void prepare (double rate, uint64_t seed);
    void reset();
    void absorb (const Decay&, double middle, bool now);
    void balance (const Balance&, bool now);
    void step (double depth, double turns, bool frozen);
    void process (const float* own, const float* other, float* out, int count);
    static int longest (double rate);
    double meanPass() const { return passed; }

private:
    static constexpr int stages = 5, plain = 2, filtered = stages - plain, scatters = 2, ramp = 8;

    struct Bank
    {
        std::vector<float> data;
        std::array<int, lines> delay {};
        size_t stride = 0;
        int size = 0, at = 0;
        void prepare();
        void write (const Rows&, int count);
        void read (Rows&, int count) const;
        void advance (int count) { at = (at + count) & (size - 1); }
        void pass (Rows& rows, int count) { write (rows, count); read (rows, count); advance (count); }
        double mean() const;
    };

    struct Filter
    {
        alignas (32) std::array<std::array<float, lines>, weights> now {}, goal {}, move {};
        alignas (32) std::array<std::array<float, lines>, sections> s1 {}, s2 {};
    };

    struct Rotor
    {
        static constexpr int pairs = lines / 2;
        std::array<std::array<double, pairs>, 2> phase {}, speed {};
        alignas (32) std::array<float, pairs> c {}, s {}, dc {}, ds {};
        void step (double depth, double turns);
        void turn (Rows&, int count);
    };

    struct Glide
    {
        float now = 0, goal = 0, move = 0;
        void aim (double v, bool jump) { goal = (float) v; if (jump) now = goal; }
        void step() { move = (goal - now) * (0.12f / chunk); }
    };

    static void filter (Filter&, const float* g, const float* k, Rows&, int count);

    double rate = 48000, passed = 0;
    std::array<Bank, stages> onset;
    std::array<Bank, scatters> scatter;
    Bank loop;
    std::array<Filter, filtered + 1> filters;
    std::array<std::array<float, lines>, plain> plainGain {};
    std::array<float, sections> g {}, k {};
    Rotor feedRotor, loopRotor;
    std::array<Glide, taps> spread;
    Glide near, level, own, cross;
    float held = 0, heldMove = 0;
    int ramping = 0;
    alignas (32) std::array<float, lines> in {}, inCross {}, out {}, flip {};
};
}
