#pragma once
#include <algorithm>
#include <array>

namespace openwork::meter
{
struct Span { const char* name; float least, most, low, high; };

inline constexpr std::array<Span, 13> spans {{
    { "Any music", 10, 13.5f, -13, -9.5f },
    { "Pop", 8, 11.5f, -11.5f, -7.5f },
    { "Rock", 10, 15, -15, -9.5f },
    { "Metal", 8.5f, 11.5f, -11, -8.5f },
    { "Electronic", 10, 14, -13.5f, -9.5f },
    { "Hip-hop", 9, 12, -11.5f, -8.5f },
    { "R&B", 9.5f, 12.5f, -12.5f, -9 },
    { "Folk", 11, 14, -14, -10.5f },
    { "Jazz", 13, 16, -15.5f, -12.5f },
    { "Reggae", 9.5f, 12.5f, -12.5f, -9.5f },
    { "Ambient", 12, 18, -17.5f, -11.5f },
    { "Classical", 16, 22, -23.5f, -18.5f },
    { "Speech", 15, 18, -17, -15 } }};

// Classical ensembles share one span, and so do both voices. The balance keeps them apart

inline constexpr int broad (int style) { return style < 12 ? std::max (0, style) : style < 17 ? 11 : 12; }
inline constexpr int styleOf (int span) { return span < 12 ? span : 17; }
}
