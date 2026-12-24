#pragma once
#include "Reverb.h"
#include <atomic>
#include <vector>

namespace openwork::reverb
{
// Reads an impulse response and finds settings that sound like it

struct Heard
{
    static constexpr size_t bands = 17, marks = 8;
    static constexpr std::array<double, marks> times { 0.02, 0.04, 0.07, 0.11, 0.17, 0.28, 0.45, 0.8 };
    std::array<double, bands> hertz {}, seconds {}, level {}, trust {};
    std::array<std::array<double, marks>, bands> left {};
    double start = 0, range = 0, sides = 1, centre = 0, middle = 1;
    bool stereo = false;
};

struct Matched
{
    enum class Verdict { good, unsure, unusable } verdict = Verdict::unusable;
    Settings settings;
    double error = 0;
};

Heard hear (const std::vector<double>& left, const std::vector<double>& right, double rate);
double apart (const Heard& wanted, const Heard& found);
Matched match (const std::vector<double>& left, const std::vector<double>& right, double rate, const Settings& keep, const std::atomic<bool>* stop = nullptr, std::atomic<int>* percent = nullptr);
}
