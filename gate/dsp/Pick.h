#pragma once
#include "Fft.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

namespace openwork::gate
{
struct Print
{
    static constexpr size_t bands = 9;
    std::array<float, bands> db {};
    float loud = -100;
    double bright() const
    {
        double sum = 0, all = 0;
        for (size_t b = 0; b < bands; ++b)
        {
            const double power = std::pow (10, 0.1 * db[b]);
            sum += power * (double) b;
            all += power;
        }
        return sum / all / (bands - 1);
    }
    double apart (const Print& o) const
    {
        double sum = 0;
        for (size_t b = 0; b < bands; ++b) sum += (db[b] - o.db[b]) * (db[b] - o.db[b]);
        return std::sqrt (sum / bands);
    }
};

struct Examples
{
    static constexpr int most = 8;
    std::array<Print, most> print;
    int count = 0;
    double apart (const Print& p) const
    {
        double least = 1000;
        for (int i = 0; i < count; ++i) least = std::min (least, p.apart (print[(size_t) i]));
        return least;
    }
};

// Finds the start of each hit and compares its first milliseconds with the examples

class Pick
{
public:
    static constexpr double window = 0.008, before = 0.0005;
    struct Hit { Print print; double apart = 1000; bool passed = true; };

    void prepare (double r)
    {
        rate = r;
        length = (int) std::lround (window * rate);
        early = (int) std::lround (before * rate);
        int size = 256;
        while (size < 0.08 * rate) size *= 2;
        fft = Fft (size);
        work.assign ((size_t) size, {});
        heard.assign ((size_t) length, 0);
        shape.resize ((size_t) length);
        for (int i = 0; i < length; ++i) shape[(size_t) i] = 0.5 + 0.5 * std::cos (std::numbers::pi * i / length);
        for (size_t b = 0; b <= Print::bands; ++b) edge[b] = std::max (1, (int) std::lround (std::min (hertz[b], 0.49 * rate) * size / rate));
        fall = std::exp (-1 / (0.005 * rate));
        settle = std::exp (-1 / (0.03 * rate));
        reset();
    }

    void reset()
    {
        std::fill (heard.begin(), heard.end(), 0.0);
        at = 0;
        since = 1 << 30;
        level = usual = tallest = 0;
    }

    void set (const Examples& e, double near) { examples = e; reach = near; }
    const Hit& last() const { return hit; }

    bool next (double x)
    {
        heard[(size_t) at] = x;
        at = (at + 1) % length;
        level = std::max (std::abs (x), level * fall);
        const int young = (int) (0.003 * rate), busy = (int) (0.012 * rate);
        if (since < (1 << 30)) ++since;
        const bool starts = level > 1.4 * usual + 0.0005 && (since > busy || (since > young && level > 1.4 * tallest));
        if (starts) { since = 0; tallest = level; }
        if (since <= busy) { tallest = std::max (tallest, level); usual = std::max (usual, level); }
        else usual = level + (usual - level) * settle;
        if (since != length - early - 1) return false;
        judge();
        return true;
    }

private:
    static constexpr std::array<double, Print::bands + 1> hertz { 30, 80, 160, 320, 640, 1280, 2560, 5120, 10240, 16000 };

    void judge()
    {
        std::fill (work.begin(), work.end(), Complex {});
        double top = 0;
        for (int i = 0; i < length; ++i)
        {
            const double v = heard[(size_t) ((at + i) % length)];
            top = std::max (top, std::abs (v));
            work[(size_t) i] = v * shape[(size_t) i];
        }
        fft.forward (work.data());
        std::array<double, Print::bands> sum {};
        double all = 0;
        for (size_t b = 0; b < Print::bands; ++b)
        {
            for (int i = edge[b]; i < std::max (edge[b] + 1, edge[b + 1]); ++i) sum[b] += std::norm (work[(size_t) i]);
            all += sum[b];
        }
        double most = -300, mean = 0;
        for (auto& s : sum) { s = 10 * std::log10 (s + 1e-9 * all + 1e-20); most = std::max (most, s); }
        for (auto& s : sum) { s = std::max (s, most - 40); mean += s / Print::bands; }
        for (size_t b = 0; b < Print::bands; ++b) hit.print.db[b] = (float) (sum[b] - mean);
        hit.print.loud = (float) (20 * std::log10 (top + 1e-6));
        hit.apart = examples.apart (hit.print);
        hit.passed = examples.count == 0 || hit.apart <= reach;
    }

    double rate = 48000, fall = 0, settle = 0, level = 0, usual = 0, tallest = 0, reach = 3;
    int length = 384, early = 24, at = 0, since = 1 << 30;
    Fft fft;
    std::vector<Complex> work;
    std::vector<double> heard, shape;
    std::array<int, Print::bands + 1> edge {};
    Examples examples;
    Hit hit;
};
}
