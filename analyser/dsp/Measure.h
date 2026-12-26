#pragma once
#include "Fft.h"
#include "Needle.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <tuple>
#include <vector>

namespace openwork::analyser
{
inline float level (double x) { return x > 1e-10 ? (float) (20 * std::log10 (x)) : -200.0f; }

// The highest value since it was last read. Without a new one it keeps still

class Held
{
public:
    void push (double x) { if ((float) x > v.load (std::memory_order_relaxed)) v.store ((float) x, std::memory_order_relaxed); }
    bool take (float& into)
    {
        const float now = v.exchange (-1, std::memory_order_relaxed);
        if (now < 0) return false;
        into = now;
        return true;
    }

private:
    std::atomic<float> v { -1 };
};

// Which of 24 bits are in use

class Bits
{
public:
    static constexpr int depth = 24;
    using Counts = std::array<long long, depth>;
    struct Count { Counts set {}; long long samples = 0, finer = 0, over = 0; double low = 0, high = 0, sum = 0; };

    static void add (Count& c, double x)
    {
        ++c.samples;
        c.sum += x;
        const double size = std::abs (x);
        if (size > c.high) c.high = size;
        if (size == 0) return;
        if (c.low == 0 || size < c.low) c.low = size;
        if (size >= 1) { ++c.over; return; }
        const double v = size * (1 << 23), whole = std::floor (v);
        if (v != whole) ++c.finer;
        for (auto bits = (std::uint32_t) whole; bits != 0; bits &= bits - 1) ++c.set[(size_t) (23 - std::countr_zero (bits))];
    }

    static void join (Count& all, const Count& c)
    {
        for (size_t i = 0; i < all.set.size(); ++i) all.set[i] += c.set[i];
        all.samples += c.samples;
        all.sum += c.sum;
        all.finer += c.finer;
        all.over += c.over;
        all.high = std::max (all.high, c.high);
        if (c.low > 0 && (all.low == 0 || c.low < all.low)) all.low = c.low;
    }

    static int used (const Count& c)
    {
        for (int i = depth; --i >= 0;)
            if (c.set[(size_t) i] > 0) return i + 1;
        return 0;
    }
};

// A spectrum of left and right at once. A full-scale sine reads 1

class Shot
{
public:
    void set (int size, int shape);

    void take (const float* a, const float* b)
    {
        for (int i = 0; i < n; ++i) work[(size_t) i] = Complex (a[i], b[i]) * window[(size_t) i];
        fft.forward (work.data());
        for (int k = 0; k < n / 2; ++k) std::tie (one[(size_t) k], two[(size_t) k]) = Fft::split (work[(size_t) k], work[(size_t) ((n - k) & (n - 1))]);
    }

    int size() const { return n; }
    std::vector<Complex> one, two;

private:
    int n = 0, kind = -1;
    Fft fft;
    std::vector<double> window;
    std::vector<Complex> work;
};

// The average of many spectra, for left, right, middle and sides at once

class Mean
{
public:
    static constexpr int sides = 5;
    static int size (double rate) { return 8192 << std::clamp ((int) std::lround (std::log2 (rate / 48000)), 0, 2); }
    void clear() { count = 0; }

    void add (const Shot& s)
    {
        const auto n = (size_t) s.size() / 2;
        if (count == 0 || left.size() != n) { count = 0; for (auto* v : { &left, &right, &both }) v->assign (n, 0); }
        ++count;
        for (size_t k = 0; k < n; ++k)
        {
            left[k] += std::norm (s.one[k]);
            right[k] += std::norm (s.two[k]);
            both[k] += (s.one[k] * std::conj (s.two[k])).real();
        }
    }

    void power (int side, std::vector<double>& to) const
    {
        to.assign (left.size() + 1, 0);
        for (size_t k = 0; k < left.size(); ++k)
        {
            const double l = left[k], r = right[k], c = 2 * both[k];
            to[k] = (side == 0 ? (l + r) / 2 : side == 1 ? l : side == 2 ? r : (l + r + (side == 3 ? c : -c)) / 4) / std::max (1, count);
        }
    }

    int many() const { return count; }

private:
    int count = 0;
    std::vector<double> left, right, both;
};

// How alike left and right are: 1 the same, 0 unrelated, -1 turned over

class Kinship
{
public:
    void clear() { *this = {}; }

    void process (const float* left, const float* right, int n, double seconds, bool low, double rate)
    {
        const double pace = 1 - std::exp (-1 / (seconds * rate)), turn = 1 - std::exp (-2 * std::numbers::pi * 2000 / rate);
        for (int i = 0; i < n; ++i)
        {
            l += turn * (left[i] - l);
            r += turn * (right[i] - r);
            const double a = low ? l : left[i], b = low ? r : right[i];
            both += pace * (a * b - both);
            one += pace * (a * a - one);
            two += pace * (b * b - two);
        }
        time = heard() ? time + n / rate : 0;
        if (time > 2 * seconds) worst = std::min (worst, now());
    }

    bool heard() const { return one + two > 1e-9; }
    bool settled() const { return worst <= 1; }
    double now() const { return heard() ? std::clamp (both / std::sqrt (one * two + 1e-30), -1.0, 1.0) : 0; }
    double lowest() const { return worst; }

private:
    double l = 0, r = 0, both = 0, one = 0, two = 0, time = 0, worst = 2;
};

// How alike left and right are, band by band

class Alike
{
public:
    static constexpr int most = 64;
    void set (int bands, double narrow, double rate)
    {
        if (bands == count && narrow == tight && rate == speed) return;
        count = bands;
        tight = narrow;
        speed = rate;
        all.fill ({});
        const double octaves = std::log2 (1000.0) / bands, q = narrow / (2 * std::sinh (std::log (2.0) / 2 * octaves));
        for (int i = 0; i < count; ++i)
        {
            auto& b = all[(size_t) i];
            b.hz = 20 * std::pow (1000.0, (i + 0.5) / count);
            const double w = 2 * std::numbers::pi * std::min (b.hz, 0.48 * rate) / rate, a = std::sin (w) / (2 * q);
            b.g = a / (1 + a);
            b.c1 = -2 * std::cos (w) / (1 + a);
            b.c2 = (1 - a) / (1 + a);
        }
    }

    void process (const float* left, const float* right, int n, double seconds);

    int bands() const { return count; }
    double hz (int i) const { return all[(size_t) i].hz; }
    bool heard (int i) const { return all[(size_t) i].one + all[(size_t) i].two > 1e-11; }
    double at (int i) const { const auto& b = all[(size_t) i]; return heard (i) ? std::clamp (b.both / std::sqrt (b.one * b.two + 1e-30), -1.0, 1.0) : 0; }

private:
    struct Band
    {
        double hz = 0, g = 0, c1 = 0, c2 = 0, both = 0, one = 0, two = 0;
        std::array<double, 2> l {}, r {};
        double step (double x, std::array<double, 2>& z) const
        {
            const double y = g * x + z[0];
            z[0] = -c1 * y + z[1];
            z[1] = -g * x - c2 * y;
            return y;
        }
    };
    std::array<Band, most> all {};
    int count = 0;
    double tight = 0, speed = 0;
};

// The pitch of one note: a normalised square difference after McLeod and Wyvill (2005), then the turn of its phase

class Pitch
{
public:
    struct Note { double hz = 0, clear = 0; };
    void prepare (double rate)
    {
        if (rate == speed) return;
        speed = rate;
        for (n = 1024; n < 0.15 * rate && n < 16384;) n *= 2;
        up = rate < 60000 ? 4 : 1;
        fft = Fft (2 * n);
        fine = Fft (2 * n * up);
        work.assign ((size_t) (2 * n), {});
        dense.assign ((size_t) (2 * n * up), {});
        like.assign ((size_t) (n * up), 0);
    }

    int length() const { return n; }

    Note find (const float* x)
    {
        double power = 0;
        for (int i = 0; i < 2 * n; ++i) work[(size_t) i] = i < n ? x[i] : 0;
        for (int i = 0; i < n; ++i) power += (double) x[i] * x[i];
        if (power / n < 1e-8) return {};
        fft.forward (work.data());
        std::fill (dense.begin(), dense.end(), Complex());
        for (int k = 0; k < n; ++k)
        {
            dense[(size_t) k] = std::norm (work[(size_t) k]);
            if (k > 0) dense[dense.size() - (size_t) k] = dense[(size_t) k];
        }
        fine.forward (dense.data());
        const int first = std::max (2, (int) (speed * up / 5000)), last = std::min (n * 2 / 3, (int) (speed / 25)) * up;
        double both = 2 * power, best = 0;
        for (int t = 0; t <= last + 1; ++t)
        {
            like[(size_t) t] = both > 1e-12 ? 2 * dense[(size_t) t].real() / (2 * n) / both : 0;
            const auto i = (size_t) (t / up);
            both -= ((double) x[i] * x[i] + (double) x[(size_t) n - 1 - i] * x[(size_t) n - 1 - i]) / up;
        }
        struct Top { int at; double high; };
        std::vector<Top> tops;
        int t = 1;
        while (t <= last && like[(size_t) t] > 0) ++t;
        while (t <= last)
        {
            while (t <= last && like[(size_t) t] <= 0) ++t;
            Top top { -1, 0 };
            for (; t <= last && like[(size_t) t] > 0; ++t)
                if (like[(size_t) t] > top.high && like[(size_t) t] >= like[(size_t) t - 1] && like[(size_t) t] >= like[(size_t) t + 1]) top = { t, like[(size_t) t] };
            if (top.at >= first) { tops.push_back (top); best = std::max (best, top.high); }
        }
        for (const auto& top : tops)
        {
            if (top.high < 0.9 * best) continue;
            const double a = like[(size_t) top.at - 1], b = top.high, c = like[(size_t) top.at + 1], bend = a - 2 * b + c;
            return { near (x, speed * up / (top.at + (bend < 0 ? 0.5 * (a - c) / bend : 0))), b };
        }
        return {};
    }

    double near (const float* x, double hz) const
    {
        const int m = n / 2;
        if (hz * m / speed < 6 || hz > 0.45 * speed) return hz;
        for (int apart : { m / 32, m / 8, m / 2, m })
        {
            const Complex a = tone (x + (n - m - apart) / 2, m, hz), b = tone (x + (n - m - apart) / 2 + apart, m, hz);
            const double turn = std::arg (b * std::conj (a) * std::polar (1.0, -2 * std::numbers::pi * std::fmod (hz * apart / speed, 1.0)));
            hz += turn * speed / (2 * std::numbers::pi * apart);
        }
        return hz;
    }

    double strength (const float* x, double hz) const { return std::abs (tone (x + n / 4, n / 2, hz)) * 4 / n; }

private:
    Complex tone (const float* x, int m, double hz) const
    {
        const Complex turn = std::polar (1.0, -2 * std::numbers::pi * hz / speed), slow = std::polar (1.0, 2 * std::numbers::pi / m);
        Complex at = 1, w = 1, sum = 0;
        for (int i = 0; i < m; ++i)
        {
            sum += at * ((double) x[i] * (0.5 - 0.5 * w.real()));
            at *= turn;
            w *= slow;
        }
        return sum;
    }

    double speed = 0;
    int n = 8192, up = 1;
    Fft fft, fine;
    std::vector<Complex> work, dense;
    std::vector<double> like;
};
}
