#pragma once
#include "Base.h"

// One sample of a surround layout, sorted into pairs

class Field
{
public:
    void begin (const Speakers& s, double pace)
    {
        speakers = &s;
        ease = pace;
        for (size_t g = 0; g < most; ++g) { io[g] = x[g].data(); key[g] = k[g].data(); }
        fresh = true;
    }
    void set (double wantedIn, double wantedOut)
    {
        goalIn = wantedIn;
        goalOut = wantedOut;
        if (std::exchange (fresh, false)) { in = goalIn; out = goalOut; }
    }
    void gather (const Base::Block& b, int n, const std::array<double, 2>& gain, bool external)
    {
        in += ease * (goalIn - in);
        out += ease * (goalOut - out);
        for (size_t g = 0; g < speakers->pairs.size(); ++g)
        {
            const auto& p = speakers->pairs[g];
            const bool single = p.single();
            counts[g] = p.count();
            x[g] = { b.audio[p.a][n] * (single ? in : gain[0]), single ? 0 : b.audio[p.b][n] * gain[1] };
            if (! external) k[g] = x[g];
            else if (single) k[g] = { (b.side[0][n] + b.side[1][n]) / 2, 0 };
            else k[g] = { b.side[0][n], b.side[1][n] };
        }
    }
    void scatter (const Base::Block& b, int n, const std::array<double, 2>& gain) const
    {
        for (size_t g = 0; g < speakers->pairs.size(); ++g)
        {
            const auto& p = speakers->pairs[g];
            b.audio[p.a][n] = x[g][0] * (p.single() ? out : gain[0]);
            if (! p.single()) b.audio[p.b][n] = x[g][1] * gain[1];
        }
    }
    void hear (double* to, bool sound = false) const
    {
        const auto& from = sound ? x : k;
        for (size_t c = 0; c < 2; ++c) to[c] = from[0][c];
        for (size_t g = 0; g < speakers->pairs.size(); ++g)
            if (speakers->pairs[g].row == Speakers::centre) for (size_t c = 0; c < 2; ++c) to[c] += from[g][0];
    }
    static constexpr size_t most = Speakers::most;
    std::array<double*, most> io {};
    std::array<const double*, most> key {};
    std::array<int, most> counts {};

private:
    const Speakers* speakers = nullptr;
    std::array<std::array<double, 2>, most> x {}, k {};
    double in = 1, out = 1, goalIn = 1, goalOut = 1, ease = 1;
    bool fresh = true;
};
