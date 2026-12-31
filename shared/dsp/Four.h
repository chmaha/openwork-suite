#pragma once
#if (defined(__SSE2__) || defined(_M_X64)) && ! defined(_M_ARM64EC)
#include <emmintrin.h>
#elif defined(__aarch64__) || defined(_M_ARM64) || defined(_M_ARM64EC)
#include <arm_neon.h>
#endif

namespace openwork
{
#if (defined(__SSE2__) || defined(_M_X64)) && ! defined(_M_ARM64EC)
struct Four
{
    __m128 v = _mm_setzero_ps();
    static Four all (float x) { return { _mm_set1_ps (x) }; }
    static Four load (const float* x) { return { _mm_loadu_ps (x) }; }
    void store (float* x) const { _mm_storeu_ps (x, v); }
    Four operator+ (Four o) const { return { _mm_add_ps (v, o.v) }; }
    Four operator* (Four o) const { return { _mm_mul_ps (v, o.v) }; }
};
#elif defined(__aarch64__) || defined(_M_ARM64) || defined(_M_ARM64EC)
struct Four
{
    float32x4_t v = vdupq_n_f32 (0);
    static Four all (float x) { return { vdupq_n_f32 (x) }; }
    static Four load (const float* x) { return { vld1q_f32 (x) }; }
    void store (float* x) const { vst1q_f32 (x, v); }
    Four operator+ (Four o) const { return { vaddq_f32 (v, o.v) }; }
    Four operator* (Four o) const { return { vmulq_f32 (v, o.v) }; }
};
#else
struct Four
{
    float v[4] {};
    static Four all (float x) { return { { x, x, x, x } }; }
    static Four load (const float* x) { return { { x[0], x[1], x[2], x[3] } }; }
    void store (float* x) const { for (int i = 0; i < 4; ++i) x[i] = v[i]; }
    Four operator+ (Four o) const { return { { v[0] + o.v[0], v[1] + o.v[1], v[2] + o.v[2], v[3] + o.v[3] } }; }
    Four operator* (Four o) const { return { { v[0] * o.v[0], v[1] * o.v[1], v[2] * o.v[2], v[3] * o.v[3] } }; }
};
#endif
}
