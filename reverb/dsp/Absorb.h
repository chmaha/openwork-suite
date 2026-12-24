#pragma once
#include "Decay.h"
#include <algorithm>
#include <array>
#include <cstddef>

namespace openwork::reverb
{
inline constexpr int chunk = 32;

struct Lines { float g, k; float *s1, *s2; const float *band, *low; };
template <int groups> void absorbLines (const Lines&, const float* in, float* out, int count);
extern template void absorbLines<2> (const Lines&, const float*, float*, int);
extern template void absorbLines<4> (const Lines&, const float*, float*, int);

template <size_t lines>
class Absorber
{
public:
    static constexpr size_t lanes = (lines + 15) / 16 * 16;

    void aim (const Decay& decay, size_t line, double samples)
    {
        g = decay.g;
        k = decay.k;
        const auto w = decay.at (samples);
        for (size_t a = 0; a < weights; ++a)
        {
            goal[a][line] = (float) w[a];
            move[a][line] = (goal[a][line] - now[a][line]) / ramp;
        }
    }

    void begin (bool jump)
    {
        left = jump ? 0 : ramp;
        if (jump) now = goal;
        wake();
    }

    void reset() { s1 = {}; s2 = {}; if (left > 0) now = goal; left = 0; }

    void step()
    {
        if (left == 0) return;
        if (--left == 0) { now = goal; wake(); return; }
        for (size_t a = 0; a < weights; ++a)
            for (size_t i = 0; i < lanes; ++i) now[a][i] += move[a][i];
    }

    void process (std::array<std::array<float, chunk>, lines>& rows, int count)
    {
        alignas (32) std::array<std::array<float, lanes>, chunk> x, y;
        for (int n = 0; n < count; ++n)
        {
            for (size_t i = 0; i < lines; ++i) x[(size_t) n][i] = rows[i][(size_t) n];
            for (size_t i = lines; i < lanes; ++i) x[(size_t) n][i] = 0;
            for (size_t i = 0; i < lanes; ++i) y[(size_t) n][i] = x[(size_t) n][i] * now[weights - 1][i];
        }
        for (size_t q = 0; q < sections; ++q)
            if (live[q]) absorbLines<lanes / 8> ({ g[q], k[q], s1[q].data(), s2[q].data(), now[q].data(), now[sections + q].data() }, x[0].data(), y[0].data(), count);
        for (int n = 0; n < count; ++n)
            for (size_t i = 0; i < lines; ++i) rows[i][(size_t) n] = y[(size_t) n][i];
    }

private:
    static constexpr int ramp = 8;
    void wake()
    {
        for (size_t q = broad; q < sections; ++q)
        {
            bool any = false;
            for (size_t a : { q, sections + q })
                for (size_t i = 0; i < lanes; ++i) any = any || now[a][i] != 0 || goal[a][i] != 0;
            if (any && ! live[q]) s1[q].fill (0), s2[q].fill (0);
            live[q] = any;
        }
    }

    std::array<bool, sections> live = [] { std::array<bool, sections> l {}; std::fill_n (l.begin(), broad, true); return l; }();
    std::array<float, sections> g {}, k {};
    alignas (32) std::array<std::array<float, lanes>, weights> now {}, goal {}, move {};
    alignas (32) std::array<std::array<float, lanes>, sections> s1 {}, s2 {};
    int left = 0;
};
}
