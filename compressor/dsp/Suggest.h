#pragma once
#include "Compressor.h"
#include <atomic>

namespace openwork::compressor
{
struct Wish { double amount = 3, way = 0.35; bool ride = false; double most = 4; };

struct Proposal
{
    static constexpr int bins = 120;
    double threshold = -18, ratio = 3, knee = 6, attack = 5, release = 100;
    double loud = -100, reached = 0, busy = 0, crest = 12;
    bool settled = false, ready = false;
    std::array<float, bins> before {}, after {};
};

double crest (const std::vector<float>& sound, double rate);
void shape (Proposal&, const Wish&);
double guess (const Proposal& heard, const Proposal& wanted, double amount);
Proposal suggest (const std::vector<float>& sound, double rate, Settings, const Wish&, double crest, bool find, const std::atomic<int>& turn, int mine);
}
