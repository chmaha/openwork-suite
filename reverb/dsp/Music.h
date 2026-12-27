#pragma once
#include <array>

namespace openwork::reverb
{
struct Span
{
    double low = 0, high = 0;
    bool known() const { return high > 0 || low < 0; }
};

struct Music
{
    const char* name;
    Span decay, clarity, first, bass, treble;
};

inline constexpr std::array<Music, 8> musics { {
    { "Any music", {}, {}, {}, {}, {} },
    { "Orchestra, Romantic", { 1.9, 2.1 }, { -5, -1 }, { 0, 25 }, { 0.92, 1.2 }, { 0.71, 0.92 } },
    { "Orchestra, Classical", { 1.6, 1.8 }, { -5, -1 }, { 0, 25 }, { 0.92, 1.2 }, { 0.71, 0.92 } },
    { "Chamber music", { 1.6, 1.8 }, { -2, 2 }, { 7, 27 }, { 0.92, 1.2 }, { 0.71, 0.92 } },
    { "Opera", { 1.2, 1.6 }, { 1, 3 }, { 0, 20 }, { 1.03, 1.23 }, { 0.74, 0.88 } },
    { "Organ", { 3, 5 }, { -11, -2 }, {}, { 0.92, 1.3 }, {} },
    { "Choir in a church", { 2, 3.5 }, { -11, -2 }, {}, { 0.92, 1.3 }, {} },
    { "Speech", { 0.4, 1.2 }, {}, {}, {}, {} } } };
}
