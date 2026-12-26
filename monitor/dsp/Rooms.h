#pragma once
#include "Convolver.h"
#include <memory>
#include <string>
#include <vector>

namespace openwork::monitor
{

// Recorded rooms: for each seat the way from both speakers to both ears, split at a fixed point into the direct sound and the rest

std::vector<float> turned (const std::vector<float>&, double from, double to, bool response);

struct Seat
{
    int room = 0, place = 0;
    std::unique_ptr<Kernel> direct, rest;
    std::vector<float> level;
};

class Rooms
{
public:
    static constexpr int points = 160;
    static double point (int i) { return 20 * std::pow (1000, i / (points - 1.0)); }
    static std::shared_ptr<const Rooms> at (double rate, const void* data, size_t size);
    const Seat* find (int room, int place) const;
    int places (int room) const;
    std::vector<Seat> seats;
};
}
