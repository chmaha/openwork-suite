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

template <int groups, int together> void plain (const Lines* c, const float* in, float* out, int count)
{
#include "Absorb.inc"
}

void plainAround (const float* from, size_t fromStep, float* to, size_t toStep, size_t rows, size_t columns)
{
#include "Around.inc"
}

#if defined(__x86_64__) && defined(__GNUC__)
__attribute__ ((target ("avx2,fma"))) void fastAround (const float* from, size_t fromStep, float* to, size_t toStep, size_t rows, size_t columns)
{
#include "Around.inc"
}

const auto around = __builtin_cpu_supports ("avx2") && __builtin_cpu_supports ("fma") ? fastAround : plainAround;

template <int groups, int together> __attribute__ ((target ("avx2,fma"))) void fast (const Lines* c, const float* in, float* out, int count)
{
#include "Absorb.inc"
}

template <int groups, int together> const auto chosen = __builtin_cpu_supports ("avx2") && __builtin_cpu_supports ("fma") ? fast<groups, together> : plain<groups, together>;
#else
constexpr auto around = plainAround;
template <int groups, int together> constexpr auto chosen = plain<groups, together>;
#endif
}

void turnAround (const float* from, size_t fromStep, float* to, size_t toStep, size_t rows, size_t columns) { around (from, fromStep, to, toStep, rows, columns); }
template <int groups, int together> void absorbLines (const Lines* c, const float* in, float* out, int count) { chosen<groups, together> (c, in, out, count); }
template void absorbLines<2, 1> (const Lines*, const float*, float*, int);
template void absorbLines<2, 5> (const Lines*, const float*, float*, int);
template void absorbLines<4, 1> (const Lines*, const float*, float*, int);
template void absorbLines<4, 5> (const Lines*, const float*, float*, int);
}
