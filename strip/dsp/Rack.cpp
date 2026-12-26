#include "Rack.h"

namespace openwork::strip
{
Rack::Rack (size_t pairs)
{
    for (auto& s : sets)
    {
        s = std::vector<Strip> (pairs);
        for (size_t g = 0; g < pairs; ++g) s[g].seat ((int) g);
    }
}

void Rack::prepare (double sampleRate)
{
    rate = sampleRate;
    for (auto& set : sets) for (auto& s : set) { s.set (wanted); s.prepare (rate); }
    ready = true;
    reset();
}

void Rack::reset()
{
    playing = false;
    share = 1;
    apply (wanted);
    for (auto& set : sets) for (auto& s : set) s.reset();
}

void Rack::apply (const Settings& s)
{
    used = s;
    for (auto& one : sets[(size_t) now]) one.set (s);
}

void Rack::set (const Settings& s)
{
    wanted = s;
    if (! ready) return;
    if (share < 1 && ! alike (s, used))
    {
        auto rest = s;
        rest.order = used.order;
        rest.comp.way = used.comp.way;
        return apply (rest);
    }
    if (playing && ! alike (s, used))
    {
        const auto& old = sets[(size_t) now];
        now = 1 - now;
        auto& next = sets[(size_t) now];
        for (size_t g = 0; g < next.size(); ++g)
        {
            next[g].set (s);
            next[g].reset();
            next[g].follow (old[g]);
        }
        share = 0;
        warm = (int) (0.2 * rate);
    }
    apply (s);
}

void Rack::process (double* const* audio, const double* const* beside, int channels, int count, double* down)
{
    const Strip::Pointers sound { audio[0], channels > 1 ? audio[1] : nullptr };
    const Strip::Readers key { beside[0], channels > 1 ? beside[1] : nullptr };
    process (&sound, &key, &channels, {}, count, down);
}

void Rack::process (const Strip::Pointers* audio, const Strip::Readers* beside, const int* counts, const Bond& bond, int count, double* down)
{
    playing = true;
    int at = 0;
    for (; at < count && share < 1; at += chunk)
    {
        const int part = std::min (chunk, count - at);
        std::array<Strip::Pointers, Strip::most> sound {}, aside {};
        std::array<Strip::Readers, Strip::most> key {};
        for (size_t g = 0; g < size(); ++g)
            for (size_t c = 0; c < (size_t) counts[g]; ++c)
            {
                sound[g][c] = audio[g][c] + at;
                key[g][c] = beside[g][c] + at;
                aside[g][c] = other[g][c].data();
                std::copy_n (sound[g][c], part, aside[g][c]);
            }
        Strip::process (sets[(size_t) (1 - now)], aside.data(), key.data(), counts, bond, part, fell.data());
        Strip::process (sets[(size_t) now], sound.data(), key.data(), counts, bond, part, down + at);
        for (int n = 0; n < part; ++n)
        {
            if (warm > 0) --warm;
            else share = std::min (1.0, share + 1 / (0.04 * rate));
            const double s = share * share * (3 - 2 * share);
            for (size_t g = 0; g < size(); ++g) for (size_t c = 0; c < (size_t) counts[g]; ++c) sound[g][c][n] = aside[g][c][n] + s * (sound[g][c][n] - aside[g][c][n]);
            down[at + n] = fell[(size_t) n] + s * (down[at + n] - fell[(size_t) n]);
        }
        if (share >= 1) set (wanted);
    }
    if (at >= count) return;
    std::array<Strip::Pointers, Strip::most> sound {};
    std::array<Strip::Readers, Strip::most> key {};
    for (size_t g = 0; g < size(); ++g) for (size_t c = 0; c < (size_t) counts[g]; ++c) { sound[g][c] = audio[g][c] + at; key[g][c] = beside[g][c] + at; }
    Strip::process (sets[(size_t) now], sound.data(), key.data(), counts, bond, count - at, down + at);
}

double Rack::taken (Module m)
{
    double most = 0;
    for (auto& set : sets) for (auto& s : set) if (const double v = s.taken (m); &set == &heard()) most = std::max (most, v);
    return most;
}

double Rack::heat() const
{
    double most = 0;
    for (const auto& s : heard()) most = std::max (most, s.heat());
    return most;
}
}
