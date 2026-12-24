#pragma once
#include <algorithm>
#include <array>

namespace openwork::meter
{
struct Span { const char* name; float least, most; };

inline constexpr std::array<Span, 13> spans {{
    { "Any music", 10, 13.5f },
    { "Pop", 8, 11.5f },
    { "Rock", 10, 15 },
    { "Metal", 8.5f, 11.5f },
    { "Electronic", 10, 14 },
    { "Hip-hop", 9, 12 },
    { "R&B", 9.5f, 12.5f },
    { "Folk", 11, 14 },
    { "Jazz", 13, 16 },
    { "Reggae", 9.5f, 12.5f },
    { "Ambient", 12, 18 },
    { "Classical", 16, 22 },
    { "Speech", 15, 18 } }};

// Classical ensembles share one span, and so do both voices. The balance keeps them apart

inline constexpr int broad (int style) { return style < 12 ? std::max (0, style) : style < 17 ? 11 : 12; }
inline constexpr int styleOf (int span) { return span < 12 ? span : 17; }
}
