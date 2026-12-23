#pragma once
#include <cstdint>

namespace openwork::reverb
{
struct Random
{
    uint64_t state;
    uint64_t next()
    {
        uint64_t z = (state += 0x9e3779b97f4a7c15ull);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
        return z ^ (z >> 31);
    }
    double uniform() { return (double) (next() >> 11) * 0x1.0p-53; }
    float sign() { return next() >> 63 ? 1.0f : -1.0f; }
};
}

#if defined(__x86_64__) && defined(__linux__) && defined(__GNUC__) && ! defined(__SANITIZE_ADDRESS__)
#define OPENWORK_WIDE __attribute__ ((target_clones ("arch=haswell", "default")))
#else
#define OPENWORK_WIDE
#endif
