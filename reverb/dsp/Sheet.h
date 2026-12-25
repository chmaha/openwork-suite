#pragma once
#include "Tank.h"
#include <array>
#include <cstddef>
#include <vector>

namespace openwork::reverb
{
class Sheet
{
public:
    static constexpr size_t strands = 12;
    void prepare (double rate, int place = 0);
    void reset();
    void wipe (size_t strand);
    void absorb (const Decay&, double middle, bool now);
    void balance (const Balance&, bool now);
    void step (double depth, double speed, bool frozen, double freely);
    void process (const float* left, const float* right, float* outLeft, float* outRight, int count);

private:
    struct Bend
    {
        std::vector<float> pole, state;
        void prepare (double rate, double metres);
        void process (std::array<float, chunk>&, int count);
    };

    struct Line
    {
        std::vector<float> data;
        int size = 0, at = 0, delay = 0;
        void prepare (double samples, int extra);
        float back (int k) const { return data[(size_t) ((at - k) & (size - 1))]; }
        void push (float x) { data[(size_t) at] = x; at = (at + 1) & (size - 1); }
        float pass (float x, float g, float heard);
    };

    double rate = 48000;
    std::array<Bend, 2> bend;
    std::array<Line, strands> all;
    std::array<int, 14> tap {};
    Absorber<8> filter;
    std::array<float, 4> fade {};
    std::array<double, 2> phase {};
    std::array<float, 2> offset {}, move {};
    Glide near, early, level, own, cross, air;
    Twist<8> twist;
    std::array<float, 2> dull {};
    float slow = 0.6f;
    float held = 0, heldMove = 0, still = 1;
};
}
