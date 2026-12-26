#include "Measure.h"

namespace openwork::analyser
{
void Shot::set (int size, int shape)
{
    if (size == n && shape == kind) return;
    n = size;
    kind = shape;
    fft = Fft (n);
    window.resize ((size_t) n);
    double sum = 0;
    for (int i = 0; i < n; ++i)
    {
        const double t = 2 * std::numbers::pi * i / n;
        window[(size_t) i] = shape == 1 ? 0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2 * t) - 0.01168 * std::cos (3 * t)
                           : shape == 2 ? 0.21557895 - 0.41663158 * std::cos (t) + 0.277263158 * std::cos (2 * t) - 0.083578947 * std::cos (3 * t) + 0.006947368 * std::cos (4 * t)
                                        : 0.5 - 0.5 * std::cos (t);
        sum += window[(size_t) i];
    }
    for (auto& w : window) w *= 2 / sum;
    work.assign ((size_t) n, {});
    one.assign ((size_t) n / 2, {});
    two = one;
}

void Alike::process (const float* left, const float* right, int n, double seconds)
{
    const double pace = 1 - std::exp (-1 / (seconds * speed));
    for (int i = 0; i < count; ++i)
    {
        auto b = all[(size_t) i];
        for (int k = 0; k < n; ++k)
        {
            const double l = b.step (left[k], b.l), r = b.step (right[k], b.r);
            b.both += pace * (l * r - b.both);
            b.one += pace * (l * l - b.one);
            b.two += pace * (r * r - b.two);
        }
        all[(size_t) i] = b;
    }
}
}
