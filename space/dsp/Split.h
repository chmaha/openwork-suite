#pragma once
#include "Fft.h"
#include <algorithm>
#include <array>
#include <vector>

namespace openwork::space
{

// A pair of channels: what stays, a centre taken out of it, and a copy of the room sound. Coherence alone decides, by one fixed rule

class Split
{
public:
    struct Parts { double left = 0, right = 0, centre = 0, roomLeft = 0, roomRight = 0; };

    void prepare (double rate)
    {
        size = 2048;
        while (size < rate * 0.06) size *= 2;
        hop = size / 4;
        fft = Fft (size);
        const auto n = (size_t) size;
        window.resize (n);
        for (size_t i = 0; i < n; ++i) window[i] = std::sin (std::numbers::pi * ((double) i + 0.5) / size);
        for (auto* v : { &in, &work, &middle, &room, &outRoom }) v->assign (n, {});
        outMiddle.assign (n, 0);
        cross.assign (n / 2 + 1, 0);
        for (auto& p : power) p.assign (n / 2 + 1, 0);
        for (auto& g : gains) g.assign (n / 2 + 1, 0);
        keep = std::exp (-hop / (0.15 * rate));
        ease = 1 - std::exp (-hop / (0.03 * rate));
        clear();
    }

    void clear()
    {
        for (auto* v : { &in, &outRoom }) std::fill (v->begin(), v->end(), Complex());
        std::fill (outMiddle.begin(), outMiddle.end(), 0.0);
        std::fill (cross.begin(), cross.end(), 0.0);
        for (auto& p : power) std::fill (p.begin(), p.end(), 0.0);
        for (auto& g : gains) std::fill (g.begin(), g.end(), 0.0);
        at = wait = 0;
    }

    int latency() const { return size; }

    Parts next (double l, double r, double centre)
    {
        const auto i = (size_t) at;
        const Complex old = in[i], far = outRoom[i];
        const double mid = outMiddle[i];
        outRoom[i] = 0;
        outMiddle[i] = 0;
        in[i] = { l, r };
        at = (at + 1) & (size - 1);
        if (++wait == hop) { wait = 0; turn (centre); }
        return { old.real() - mid, old.imag() - mid, mid * std::numbers::sqrt2, far.real(), far.imag() };
    }

private:
    static double rising (double x, double from, double to) { const double t = std::clamp ((x - from) / (to - from), 0.0, 1.0); return t * t * (3 - 2 * t); }

    void turn (double centre)
    {
        const auto n = work.size(), mask = n - 1;
        for (size_t i = 0; i < n; ++i) work[i] = in[((size_t) at + i) & mask] * window[i];
        fft.forward (work.data());
        for (size_t k = 0; k < cross.size(); ++k)
        {
            const size_t m = (n - k) & mask;
            const auto [l, r] = Fft::split (work[k], work[m]);
            cross[k] = keep * cross[k] + (1 - keep) * (l.real() * r.real() + l.imag() * r.imag());
            power[0][k] = keep * power[0][k] + (1 - keep) * std::norm (l);
            power[1][k] = keep * power[1][k] + (1 - keep) * std::norm (r);
            const double quiet = 1e-9, alike = 2 * std::max (0.0, cross[k]) / (power[0][k] + power[1][k] + 1e-30);
            const double same = (std::abs (cross[k]) + quiet) / (std::sqrt (power[0][k] * power[1][k]) + quiet);
            gains[0][k] += ease * (1 - rising (same, 0.35, 0.9) - gains[0][k]);
            gains[1][k] += ease * (rising (alike, 0.6, 1) - gains[1][k]);
            const double away = gains[0][k], inside = centre * gains[1][k];
            room[k] = work[k] * away;
            const Complex mid = (l + r) * (0.5 * inside);
            middle[k] = mid;
            if (m != k) { room[m] = work[m] * away; middle[m] = std::conj (mid); }
        }
        fft.inverse (room.data());
        fft.inverse (middle.data());
        for (size_t i = 0; i < n; ++i)
        {
            const size_t j = ((size_t) at + i) & mask;
            const double w = window[i] * 0.5;
            outRoom[j] += room[i] * w;
            outMiddle[j] += middle[i].real() * w;
        }
    }

    int size = 4096, hop = 1024, at = 0, wait = 0;
    double keep = 0, ease = 0;
    Fft fft;
    std::vector<double> window, cross, outMiddle;
    std::array<std::vector<double>, 2> power, gains;
    std::vector<Complex> in, work, middle, room, outRoom;
};

// Sparse noise with fixed places and signs, another set for every loudspeaker

class Scatter
{
public:
    void prepare (double rate, unsigned seed, double predelay)
    {
        unsigned dice = 20261226 + 7919 * seed;
        const auto roll = [&] { dice = dice * 1664525u + 1013904223u; return (dice >> 8) / 16777216.0; };
        const double length = 0.03 * rate, each = length / count;
        double power = 0;
        for (int i = 0; i < count; ++i)
        {
            const double size = std::exp (-3.0 * i / count) * (roll() < 0.5 ? -1 : 1);
            pulses[(size_t) i] = { (size_t) (predelay * rate + (i + roll()) * each), size };
            power += size * size;
        }
        for (auto& p : pulses) p.size /= std::sqrt (power);
    }

    double read (const std::vector<double>& line, size_t spot) const
    {
        double y = 0;
        for (const auto& p : pulses) y += p.size * line[(spot - p.at) & (line.size() - 1)];
        return y;
    }

private:
    static constexpr int count = 48;
    struct Pulse { size_t at = 0; double size = 0; };
    std::array<Pulse, count> pulses;
};
}
