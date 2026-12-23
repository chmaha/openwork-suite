#pragma once
#include <bit>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>
#include <utility>
#include <vector>

namespace openwork
{
using Complex = std::complex<double>;

class Fft
{
public:
    explicit Fft (int length = 2) : n (length), twiddle ((size_t) length), swap ((size_t) length)
    {
        for (int span = 1; span < n; span *= 2)
            for (int i = 0; i < span; ++i) twiddle[(size_t) (span + i)] = std::polar (1.0, -std::numbers::pi * i / span);
        for (int i = 0, j = 0; i < n; ++i)
        {
            swap[(size_t) i] = j;
            for (int bit = n / 2; bit > 0 && ((j ^= bit) & bit) == 0; bit /= 2) {}
        }
    }

    int size() const { return n; }

    int parts() const { return std::bit_width ((unsigned) n); }

    void part (Complex* data, int index) const
    {
        if (index == 0)
        {
            for (int i = 0; i < n; ++i)
                if (i < swap[(size_t) i]) std::swap (data[i], data[swap[(size_t) i]]);
            return;
        }
        auto* d = reinterpret_cast<double*> (data);
        const int span = 1 << (index - 1);
        const auto* t = reinterpret_cast<const double*> (twiddle.data() + span);
        for (int at = 0; at < n; at += 2 * span)
        {
            auto *a = d + 2 * at, *b = a + 2 * span;
            for (int i = 0; i < 2 * span; i += 2)
            {
                const double r = b[i] * t[i] - b[i + 1] * t[i + 1], m = b[i] * t[i + 1] + b[i + 1] * t[i];
                b[i] = a[i] - r;
                b[i + 1] = a[i + 1] - m;
                a[i] += r;
                a[i + 1] += m;
            }
        }
    }

    void forward (Complex* data) const
    {
        for (int i = 0; i < parts(); ++i) part (data, i);
    }

    void flip (Complex* data, double scale) const
    {
        for (int i = 0; i < n; ++i) data[i] = { data[i].imag() * scale, data[i].real() * scale };
    }

    void inverse (Complex* data) const
    {
        flip (data, 1);
        forward (data);
        flip (data, 1.0 / n);
    }

    static std::pair<Complex, Complex> split (Complex at, Complex mirror)
    {
        const Complex m = std::conj (mirror), d = at - m;
        return { (at + m) * 0.5, { d.imag() * 0.5, -d.real() * 0.5 } };
    }

private:
    int n;
    std::vector<Complex> twiddle;
    std::vector<int> swap;
};

inline Complex times (Complex a, Complex b) { return { a.real() * b.real() - a.imag() * b.imag(), a.real() * b.imag() + a.imag() * b.real() }; }
}
