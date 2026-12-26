#pragma once
#include "Fft.h"
#include <algorithm>
#include <array>
#include <complex>
#include <memory>
#include <vector>

namespace openwork::monitor
{

// Two speakers to two ears, without delay: the first samples directly, the rest in blocks of two sizes

using Paths = std::array<std::vector<float>, 4>;

struct Kernel
{
    static constexpr int small = 128, large = 2048;
    using Bins = std::vector<std::complex<float>>;
    Paths head;
    std::vector<Bins> near, far;
    bool starts = false;

    explicit Kernel (const Paths& p)
    {
        const auto length = (int) p[0].size();
        for (size_t i = 0; i < 4; ++i)
        {
            head[i].assign ((size_t) small, 0);
            std::copy_n (p[i].begin(), std::min (length, small), head[i].begin());
            for (float v : head[i]) starts = starts || v != 0;
        }
        cut (p, small, std::min (length, large), small, near);
        cut (p, large, length, large, far);
    }

private:
    static void cut (const Paths& p, int from, int to, int size, std::vector<Bins>& out)
    {
        const Fft fft (2 * size);
        std::vector<Complex> work ((size_t) (2 * size));
        for (int at = from; at < to; at += size)
            for (size_t side : { 0, 2 })
            {
                std::fill (work.begin(), work.end(), Complex());
                for (int i = 0; i < std::min (size, to - at); ++i) work[(size_t) i] = { p[side][(size_t) (at + i)], p[side + 1][(size_t) (at + i)] };
                fft.forward (work.data());
                Bins b (work.size());
                for (size_t k = 0; k < b.size(); ++k) b[k] = std::complex<float> (work[k]);
                out.push_back (std::move (b));
            }
    }
};

class Blocks
{
public:
    explicit Blocks (int s) : size (s), fft (2 * s), in ((size_t) (2 * s)), out ((size_t) s), work ((size_t) (2 * s)), sum ((size_t) (2 * s)) {}

    void clear()
    {
        std::fill (in.begin(), in.end(), Complex());
        std::fill (out.begin(), out.end(), Complex());
        for (auto& p : past) std::fill (p.begin(), p.end(), std::complex<float>());
        at = 0;
    }

    void fit (size_t parts) { if (past.size() < parts) { past.assign (parts, Kernel::Bins ((size_t) (2 * size))); slot = 0; } }

    Complex next (double left, double right, const std::vector<Kernel::Bins>& parts)
    {
        const Complex y = out[(size_t) at];
        in[(size_t) (size + at)] = { left, right };
        if (++at == size) { turn (parts); at = 0; }
        return y;
    }

private:
    void turn (const std::vector<Kernel::Bins>& parts)
    {
        const size_t n = in.size(), count = std::min (parts.size(), past.size());
        std::copy (in.begin(), in.end(), work.begin());
        std::copy (in.begin() + size, in.end(), in.begin());
        fft.forward (work.data());
        if (past.empty()) return;
        slot = slot + 2 >= past.size() ? 0 : slot + 2;
        auto &l = past[slot], &r = past[slot + 1];
        for (size_t k = 0; k < n; ++k)
        {
            const Complex a = work[k], b = std::conj (work[(n - k) & (n - 1)]), d = a - b;
            l[k] = std::complex<float> ((a + b) * 0.5);
            r[k] = std::complex<float> (Complex (d.imag(), -d.real()) * 0.5);
        }
        std::fill (sum.begin(), sum.end(), std::complex<float>());
        for (size_t p = 0; p < count; p += 2)
        {
            const size_t from = slot >= p ? slot - p : slot + past.size() - p;
            for (size_t side = 0; side < 2; ++side)
            {
                const auto* x = reinterpret_cast<const float*> (past[from + side].data());
                const auto* h = reinterpret_cast<const float*> (parts[p + side].data());
                auto* s = reinterpret_cast<float*> (sum.data());
                for (size_t k = 0; k < 2 * n; k += 2)
                {
                    s[k] += x[k] * h[k] - x[k + 1] * h[k + 1];
                    s[k + 1] += x[k] * h[k + 1] + x[k + 1] * h[k];
                }
            }
        }
        for (size_t k = 0; k < n; ++k) work[k] = Complex (sum[k]);
        fft.inverse (work.data());
        std::copy (work.begin() + size, work.end(), out.begin());
    }

    int size, at = 0;
    size_t slot = 0;
    Fft fft;
    std::vector<Complex> in, out, work;
    Kernel::Bins sum;
    std::vector<Kernel::Bins> past;
};

class Convolver
{
public:
    void fit (const Kernel& k) { near.fit (k.near.size()); far.fit (k.far.size()); }
    void clear() { near.clear(); far.clear(); for (auto& l : line) l.fill (0); }

    std::array<double, 2> next (double left, double right, const Kernel& k)
    {
        const auto a = near.next (left, right, k.near), b = far.next (left, right, k.far);
        std::array<double, 2> y { a.real() + b.real(), a.imag() + b.imag() };
        spot = (spot + Kernel::small - 1) & (Kernel::small - 1);
        const float x[] { (float) left, (float) right };
        for (size_t c = 0; c < 2; ++c) line[c][(size_t) spot] = line[c][(size_t) (spot + Kernel::small)] = x[c];
        if (! k.starts) return y;
        float s[2] {};
        for (size_t e = 0; e < 2; ++e)
        {
            const float *l = line[0].data() + spot, *r = line[1].data() + spot, *p = k.head[e].data(), *q = k.head[2 + e].data();
            for (int i = 0; i < Kernel::small; ++i) s[e] += l[i] * p[i] + r[i] * q[i];
        }
        return { y[0] + s[0], y[1] + s[1] };
    }

private:
    Blocks near { Kernel::small }, far { Kernel::large };
    std::array<std::array<float, 2 * Kernel::small>, 2> line {};
    int spot = 0;
};
}
