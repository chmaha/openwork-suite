#pragma once
#include "Tank.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace openwork::reverb
{
class Drift
{
public:
    static constexpr size_t strands = 12;
    void prepare (double rate, uint64_t seed);
    void reset();
    void wipe (size_t strand);
    void absorb (const Decay&, double middle, bool now);
    void balance (const Balance&, bool now);
    void step (double depth, double turns, bool frozen, double freely);
    void process (const float* left, const float* right, float* outLeft, float* outRight, int count);

private:
    using Rows = std::array<std::array<float, chunk>, strands>;
    static void mix (Rows&, int count);

    struct Bank
    {
        std::array<std::vector<float>, strands> data;
        std::array<int, strands> delay {};
        int size = 0, at = 0;
        void prepare (int extra);
        void write (const Rows&, int count);
        void read (Rows&, int count) const;
        void drift (Rows&, const std::array<float, strands>& from, const std::array<float, strands>& move, int count) const;
    };

    double rate = 48000, passed = 0;
    std::array<Bank, 2> spread;
    Bank loop;
    Absorber<strands> filter;
    std::array<std::array<float, strands>, 2> fade {};
    Wander<strands> wander;
    Rotor<strands> rotor;
    Twist<strands> twist;
    std::array<float, strands> offset {}, move {};
    std::array<Glide, 2> blend;
    Glide near, level, own, cross;
    float held = 0, heldMove = 0, still = 0;
    std::array<float, strands> in {}, outLeft {}, outRight {};
};
}
