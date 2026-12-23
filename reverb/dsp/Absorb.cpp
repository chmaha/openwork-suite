#include "Absorb.h"
#include <cstring>

namespace openwork::reverb
{
namespace
{
#if defined(__GNUC__)
using Wide = float __attribute__ ((vector_size (32)));
#else
struct Wide
{
    float v[8];
    friend Wide operator+ (Wide a, const Wide& b) { for (int i = 0; i < 8; ++i) a.v[i] += b.v[i]; return a; }
    friend Wide operator- (Wide a, const Wide& b) { for (int i = 0; i < 8; ++i) a.v[i] -= b.v[i]; return a; }
    friend Wide operator* (Wide a, const Wide& b) { for (int i = 0; i < 8; ++i) a.v[i] *= b.v[i]; return a; }
    friend Wide operator* (float b, Wide a) { for (int i = 0; i < 8; ++i) a.v[i] *= b; return a; }
};
#endif

template <int groups> void plain (const Lines& c, const float* in, float* out, int count)
{
#include "Absorb.inc"
}

#if defined(__x86_64__) && defined(__GNUC__)
template <int groups> __attribute__ ((target ("avx2,fma"))) void fast (const Lines& c, const float* in, float* out, int count)
{
#include "Absorb.inc"
}

template <int groups> const auto chosen = __builtin_cpu_supports ("avx2") && __builtin_cpu_supports ("fma") ? fast<groups> : plain<groups>;
#else
template <int groups> constexpr auto chosen = plain<groups>;
#endif
}

template <int groups> void absorbLines (const Lines& c, const float* in, float* out, int count) { chosen<groups> (c, in, out, count); }
template void absorbLines<2> (const Lines&, const float*, float*, int);
template void absorbLines<4> (const Lines&, const float*, float*, int);
}
