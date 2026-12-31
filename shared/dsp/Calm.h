#pragma once
#include <cstdint>
#if (defined(__SSE2__) || defined(_M_X64)) && ! defined(_M_ARM64EC)
#include <xmmintrin.h>
#elif defined(_M_ARM64) || defined(_M_ARM64EC)
#include <intrin.h>
#endif

namespace openwork
{
class Calm
{
public:
    Calm() { write (before | flush); }
    ~Calm() { write (before); }
    Calm (const Calm&) = delete;
    Calm& operator= (const Calm&) = delete;

private:
#if (defined(__SSE2__) || defined(_M_X64)) && ! defined(_M_ARM64EC)
    static constexpr std::uint64_t flush = 0x8040;
    static std::uint64_t read() { return _mm_getcsr(); }
    static void write (std::uint64_t v) { _mm_setcsr ((unsigned) v); }
#elif defined(__aarch64__)
    static constexpr std::uint64_t flush = 1 << 24;
    static std::uint64_t read() { std::uint64_t v; asm volatile ("mrs %0, fpcr" : "=r" (v)); return v; }
    static void write (std::uint64_t v) { asm volatile ("msr fpcr, %0" : : "r" (v)); }
#elif defined(_M_ARM64) || defined(_M_ARM64EC)
    static constexpr std::uint64_t flush = 1 << 24;
    static std::uint64_t read() { return (std::uint64_t) _ReadStatusReg (ARM64_FPCR); }
    static void write (std::uint64_t v) { _WriteStatusReg (ARM64_FPCR, (__int64) v); }
#else
    static constexpr std::uint64_t flush = 0;
    static std::uint64_t read() { return 0; }
    static void write (std::uint64_t) {}
#endif
    const std::uint64_t before = read();
};
}
