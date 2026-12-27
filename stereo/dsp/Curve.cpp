#include "Curve.h"

namespace openwork::stereo
{
double Curve::drawn (double hz) const
{
    if (points.empty()) return 1;
    if (hz <= points.front().hz) return points.front().width;
    for (size_t i = 1; i < points.size(); ++i)
        if (hz < points[i].hz)
        {
            const auto &a = points[i - 1], &b = points[i];
            const double t = std::log (hz / a.hz) / std::log (b.hz / a.hz);
            return a.width + (b.width - a.width) * t * t * (3 - 2 * t);
        }
    return points.back().width;
}

double Curve::at (double hz) const
{
    const double w = drawn (hz);
    return low > 0 ? w / std::sqrt (1 + std::pow (low / std::max (hz, 1e-3), 8)) : w;
}

bool Curve::flat() const
{
    return low <= 0 && std::all_of (points.begin(), points.end(), [] (const Point& p) { return p.width == 1; });
}

// Minimum phase from the logarithm of the curve

std::shared_ptr<const Kernel> shaped (const Curve& given, double rate)
{
    if (given.flat()) return {};
    Curve curve = given;
    std::sort (curve.points.begin(), curve.points.end(), [] (const Point& a, const Point& b) { return a.hz < b.hz; });
    int length = 8192;
    while (length < rate * 0.17) length *= 2;
    const int n = 8 * length;
    const Fft fft (n);
    std::vector<Complex> x ((size_t) n);
    for (int k = 0; k <= n / 2; ++k)
        x[(size_t) k] = x[(size_t) ((n - k) % n)] = std::log (std::max (curve.at (k * rate / n), 1e-5));
    fft.inverse (x.data());
    for (int i = 1; i < n / 2; ++i) { x[(size_t) i] *= 2; x[(size_t) (n - i)] = 0; }
    fft.forward (x.data());
    for (auto& v : x) v = std::exp (v);
    fft.inverse (x.data());
    monitor::Paths paths;
    for (auto& p : paths) p.assign ((size_t) length, 0);
    const int fade = length / 4;
    for (int i = 0; i < length; ++i)
    {
        const int left = length - i;
        const double keep = left >= fade ? 1 : 0.5 - 0.5 * std::cos (std::numbers::pi * left / fade);
        paths[0][(size_t) i] = (float) (x[(size_t) i].real() * keep);
    }
    return std::make_shared<const Kernel> (paths);
}
}
