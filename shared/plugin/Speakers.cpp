#include "Speakers.h"
#include <algorithm>
#include <cmath>
#include <numbers>

using Set = juce::AudioChannelSet;

struct Place
{
    Set::ChannelType left, right;
    double azimuth, elevation;
    Speakers::Row row;
    const char *a, *b;
};

static constexpr Place places[] {
    { Set::left, Set::right, 30, 0, Speakers::front, "L", "R" },
    { Set::centre, Set::unknown, 0, 0, Speakers::centre, "C", "" },
    { Set::leftCentre, Set::rightCentre, 15, 0, Speakers::front, "Lc", "Rc" },
    { Set::wideLeft, Set::wideRight, 60, 0, Speakers::wide, "Lw", "Rw" },
    { Set::leftSurroundSide, Set::rightSurroundSide, 90, 0, Speakers::sides, "Ls", "Rs" },
    { Set::leftSurround, Set::rightSurround, 110, 0, Speakers::sides, "Ls", "Rs" },
    { Set::leftSurroundRear, Set::rightSurroundRear, 145, 0, Speakers::rear, "Lb", "Rb" },
    { Set::centreSurround, Set::unknown, 180, 0, Speakers::rear, "Cb", "" },
    { Set::topFrontLeft, Set::topFrontRight, 40, 45, Speakers::tops, "Tfl", "Tfr" },
    { Set::topSideLeft, Set::topSideRight, 90, 50, Speakers::tops, "Tl", "Tr" },
    { Set::topRearLeft, Set::topRearRight, 140, 45, Speakers::tops, "Tbl", "Tbr" },
    { Set::topFrontCentre, Set::unknown, 0, 45, Speakers::tops, "Tfc", "" },
    { Set::topMiddle, Set::unknown, 0, 90, Speakers::tops, "T", "" },
    { Set::topRearCentre, Set::unknown, 180, 45, Speakers::tops, "Tbc", "" },
    { Set::LFE, Set::unknown, 0, 0, Speakers::lfe, "LFE", "" },
};

// Some hosts give only a number of channels

static bool numbered (const Set& s)
{
    if (s.isDiscreteLayout()) return true;
    if (s.size() != 4 && s.size() < 8) return false;
    for (int c = 0; c < s.size(); ++c)
        if ((int) s.getTypeOfChannel (c) != (int) Set::left + c) return false;
    return true;
}

static Set named (const Set& s)
{
    if (! numbered (s)) return s;
    switch (s.size())
    {
        case 1: return Set::mono();
        case 2: return Set::stereo();
        case 3: return Set::createLCR();
        case 4: return Set::quadraphonic();
        case 5: return Set::create5point0();
        case 6: return Set::create5point1();
        case 7: return Set::create7point0();
        case 8: return Set::create7point1();
        case 10: return Set::create5point1point4();
        case 12: return Set::create7point1point4();
        case 14: return Set::create7point1point6();
        case 16: return Set::create9point1point6();
        default: return {};
    }
}

bool Speakers::supported (const Set& given)
{
    const auto s = named (given);
    if (s.size() < 3 || s.size() > most || s.getChannelIndexForType (Set::left) < 0 || s.getChannelIndexForType (Set::right) < 0) return false;
    int found = 0;
    for (const auto& p : places)
    {
        const bool a = s.getChannelIndexForType (p.left) >= 0, b = p.right != Set::unknown && s.getChannelIndexForType (p.right) >= 0;
        if (p.right != Set::unknown && a != b) return false;
        found += (a ? 1 : 0) + (b ? 1 : 0);
    }
    return found == s.size();
}

Speakers Speakers::of (const Set& given)
{
    Speakers all;
    all.count = given.size();
    all.weights.assign ((size_t) all.count, 1);
    for (int i = 0; i < all.count; ++i) all.labels.add (all.count == 1 ? "M" : i == 0 ? "L" : "R");
    if (all.count < 3)
    {
        if (all.count > 0) all.pairs.push_back ({ 0, all.count == 2 ? 1 : -1, 30, 0, front });
        return all;
    }
    const auto s = named (given);
    for (const auto& p : places)
    {
        const int a = s.getChannelIndexForType (p.left), b = p.right == Set::unknown ? -1 : s.getChannelIndexForType (p.right);
        if (a < 0) continue;
        all.pairs.push_back ({ a, b, p.azimuth, p.elevation, p.row });
        const double weight = p.row == lfe ? 0 : p.elevation < 30 && p.azimuth >= 60 && p.azimuth <= 120 ? 1.41 : 1;
        all.weights[(size_t) a] = weight;
        all.labels.set (a, p.a);
        if (b < 0) continue;
        all.weights[(size_t) b] = weight;
        all.labels.set (b, p.b);
    }
    return all;
}

// Middle and sides of the chosen speakers. All of them are mixed to stereo as in ITU-R BS.775, without the LFE

std::vector<Speakers::Share> Speakers::mix (int group) const
{
    std::vector<Share> all ((size_t) std::max (2, count));
    const bool whole = group < 2;
    for (const auto& p : pairs)
    {
        if (surround() && (whole ? p.row == lfe : ! covers (group, p))) continue;
        const double part = whole && surround() && p.azimuth != 30 ? std::numbers::sqrt2 / 2 : 1;
        if (p.single()) { all[(size_t) p.a] = { part, 0 }; continue; }
        all[(size_t) p.a] = { part / 2, part / 2 };
        all[(size_t) p.b] = { part / 2, -part / 2 };
    }
    return all;
}

juce::String Speakers::groupName (int g)
{
    static constexpr const char* more[] { "L, C, R", "Surrounds", "Front tops", "Middle tops", "Rear tops" };
    return g == everyone ? "All" : g == notLfe ? "All but LFE" : g < frontal ? names[g - rowsFrom] : more[g - frontal];
}

bool Speakers::covers (int group, const Pair& p)
{
    const bool middle = p.elevation > 60 || std::abs (p.azimuth - 90) < 11;
    switch (group)
    {
        case everyone: return true;
        case notLfe: return p.row != lfe;
        case frontal: return p.row == front || p.row == centre;
        case surrounds: return p.row == sides || p.row == rear;
        case topsFront: return p.row == tops && ! middle && p.azimuth < 90;
        case topsMiddle: return p.row == tops && middle;
        case topsRear: return p.row == tops && ! middle && p.azimuth > 90;
        default: return (int) p.row == group - rowsFrom;
    }
}

bool Speakers::reaches (int group) const { return std::any_of (pairs.begin(), pairs.end(), [group] (const Pair& p) { return covers (group, p); }); }

// Leaves out what another group already says in this layout

bool Speakers::offers (int group) const
{
    if (group == everyone) return true;
    if (group == notLfe) return has (lfe);
    if (group == frontal) return has (front) && has (centre);
    if (group == surrounds) return has (sides) && has (rear);
    return reaches (group) && (group < frontal || reaches (topsFront) + reaches (topsMiddle) + reaches (topsRear) > 1);
}

const Speakers::Pair& Speakers::lead (int group) const
{
    static const Pair none;
    for (const auto& p : pairs) if (covers (group, p)) return p;
    return pairs.empty() ? none : pairs.front();
}

bool Speakers::has (Row r) const
{
    return std::any_of (pairs.begin(), pairs.end(), [r] (const Pair& p) { return p.row == r; });
}
