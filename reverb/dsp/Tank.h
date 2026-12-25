#pragma once
#include "Motion.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace openwork::reverb
{
inline constexpr int lines = 32, taps = 4;
using Rows = std::array<std::array<float, chunk>, lines>;

struct Balance
{
    std::array<double, taps> spread { 0, 0.4, 0.7, 0.6 };
    double near = 1, level = 1, own = 0.9, cross = 0.44, air = 1;
};

class Tank
{
public:
    void prepare (double rate, uint64_t seed);
    void reset();
    void wipe (size_t line);
    void absorb (const Decay&, double middle, bool now);
    void balance (const Balance&, bool now);
    void step (double depth, double turns, bool frozen, double drift, double freely);
    void process (const float* own, const float* other, float* out, int count);
    static int longest (double rate);
    double meanPass() const { return passed; }

private:
    static constexpr int stages = 5, plain = 2, filtered = stages - plain, scatters = 2;

    struct Bank
    {
        std::vector<float> data;
        std::array<int, lines> delay {};
        size_t stride = 0;
        int size = 0, at = 0;
        void prepare();
        void write (const Rows&, int count);
        void read (Rows&, int count) const;
        void slide (Rows&, int count, size_t lines, const float* from, const float* move) const;
        void advance (int count) { at = (at + count) & (size - 1); }
        void pass (Rows& rows, int count) { write (rows, count); read (rows, count); advance (count); }
        double mean() const;
    };

    double rate = 48000, passed = 0;
    std::array<Bank, stages> onset;
    std::array<Bank, scatters> scatter;
    Bank loop;
    std::array<Absorber<lines>, filtered + 1> filters;
    std::array<std::array<float, lines>, plain> plainGain {};
    Rotor<lines> feedRotor, loopRotor;
    std::array<Glide, taps> spread;
    Glide near, level, own, cross;
    static constexpr size_t movers = 12;
    Wander<movers> wander;
    std::array<float, movers> offset {}, move {};
    Twist<lines> twist;
    float still = 0;
    bool drifting = false;
    float held = 0, heldMove = 0;
    alignas (32) std::array<float, lines> in {}, inCross {}, out {}, flip {};
};
}
