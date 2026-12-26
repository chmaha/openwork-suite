#pragma once
#include "Strip.h"

namespace openwork::strip
{
// Two sets of strips. For another order or detection the second set starts beside the first and then takes over

class Rack
{
public:
    explicit Rack (size_t pairs = 1);
    void prepare (double rate);
    void reset();
    void play (size_t pair, Bond::Part p) { for (auto& s : sets) s[pair].play (p); }
    void set (const Settings&);
    size_t size() const { return sets[0].size(); }
    int latency() const { return sets[0][0].latency(); }
    void process (double* const* audio, const double* const* beside, int channels, int count, double* down);
    void process (const Strip::Pointers* audio, const Strip::Readers* beside, const int* counts, const Bond&, int count, double* down);
    double taken (Module);
    double heat() const;
    const std::vector<Strip>& heard() const { return sets[(size_t) (share < 0.5 ? 1 - now : now)]; }

private:
    static constexpr int chunk = 64;
    static bool alike (const Settings& a, const Settings& b) { return a.order == b.order && a.comp.way == b.comp.way; }
    void apply (const Settings&);
    std::array<std::vector<Strip>, 2> sets;
    Settings wanted, used;
    std::array<std::array<std::array<double, chunk>, 2>, Strip::most> other {};
    std::array<double, chunk> fell {};
    double rate = 48000, share = 1;
    int now = 0, warm = 0;
    bool playing = false, ready = false;
};
}
