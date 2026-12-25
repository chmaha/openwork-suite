#pragma once
#include "Matched.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

namespace openwork::deesser
{
enum class Colour { soft, balanced, sharp };

// Nine narrow bands over the S. Each is held against a line that is fixed by the
// threshold and the chosen colour, and turned down as far as it sticks out.

class Shaper
{
public:
    static constexpr int count = 9;
    static double hertz (int i) { return 2500 * std::exp2 (i / 3.0); }
    static double line (Colour c, double hz, double threshold) { return threshold - 5 + (c == Colour::soft ? -5 : c == Colour::sharp ? 5 : 0) * std::log2 (hz / 6300); }

    void prepare (double sampleRate, int longest)
    {
        rate = sampleRate;
        used = 0;
        while (used < count && hertz (used) < rate * 0.42) ++used;
        for (int i = 0; i < used; ++i)
        {
            const double g = std::tan (std::numbers::pi * hertz (i) / rate);
            const auto at = (size_t) i;
            ears[at] = { g, 1 / sharp, 0, 1 / sharp, 0 };
            warp[at] = g;
        }
        std::array<std::array<double, count>, count> m {};
        for (int r = 0; r < used; ++r)
            for (int c = 0; c < used; ++c) m[(size_t) r][(size_t) c] = bell (hertz (c), hertz (r), 6) / 6;
        for (int r = 0; r < used; ++r)
            for (int c = 0; c < used; ++c)
            {
                const double x = hertz (c) / hertz (r), off = sharp * (x - 1 / x), one = 1 / (1 + off * off);
                leak[(size_t) r][(size_t) c] = one * one;
            }
        for (auto& row : inverse) row.fill (0);
        for (size_t i = 0; i < (size_t) used; ++i) inverse[i][i] = 1;
        for (size_t p = 0; p < (size_t) used; ++p)
        {
            const double by = 1 / m[p][p];
            for (size_t c = 0; c < (size_t) used; ++c) { m[p][c] *= by; inverse[p][c] *= by; }
            for (size_t r = 0; r < (size_t) used; ++r)
            {
                if (r == p) continue;
                const double f = m[r][p];
                for (size_t c = 0; c < (size_t) used; ++c) { m[r][c] -= f * m[p][c]; inverse[r][c] -= f * inverse[p][c]; }
            }
        }
        fall = std::exp (-1 / (0.003 * rate));
        rise = 1 - std::exp (-1 / (0.0015 * rate));
        drop = 1 - std::exp (-1 / (0.012 * rate));
        for (auto& l : wait) l.assign ((size_t) longest + 1, {});
        reset();
    }

    void reset()
    {
        top = eased = {};
        for (auto& c : hears) c = {};
        for (auto& c : again) c = {};
        for (auto& c : acts) c = {};
        for (auto& l : wait) std::fill (l.begin(), l.end(), Set {});
        head = 0;
        awake = {};
    }

    using Set = std::array<double, count>;

    void hear (int channel, double key, bool caught, double amount, double range)
    {
        const auto c = (size_t) channel;
        for (size_t i = 0; i < (size_t) used; ++i)
        {
            top[c][i] = std::max (std::abs (again[c][i].tick (hears[c][i].tick (key, ears[i]), ears[i])), top[c][i] * fall);
            goal[c][i] = 0;
        }
        if (! caught) return;
        for (size_t i = 0; i < (size_t) used; ++i)
        {
            if (top[c][i] <= gate[i]) continue;
            double own = top[c][i] * top[c][i];
            for (size_t k = 0; k < (size_t) used; ++k) if (k != i) own -= leak[i][k] * top[c][k] * top[c][k];
            if (own > gate[i] * gate[i]) goal[c][i] = amount * std::min (10 * std::log10 (own) - lines[i], range);
        }
    }

    void aim (Colour colour, double threshold, double low, double high)
    {
        for (int i = 0; i < used; ++i)
        {
            const double hz = hertz (i);
            lines[(size_t) i] = hz > low / 1.2 && hz < high * 1.2 ? line (colour, hz, threshold) : 200;
            gate[(size_t) i] = std::pow (10, lines[(size_t) i] / 20);
        }
    }

    // Writes how far each band sticks out now and returns what was found a while ago

    const Set& delay (int channel, int by)
    {
        const auto c = (size_t) channel;
        auto& e = eased[c];
        for (size_t i = 0; i < (size_t) used; ++i) e[i] += (goal[c][i] > e[i] ? rise : drop) * (goal[c][i] - e[i]);
        const size_t size = wait[c].size();
        wait[c][(size_t) head] = e;
        return wait[c][((size_t) head + size - (size_t) by) % size];
    }
    void turn() { head = (head + 1) % (int) wait[0].size(); }

    double act (int channel, double x, const Set& stick)
    {
        double sum = 0;
        for (double v : stick) sum += v;
        auto& left = awake[(size_t) channel];
        if (sum >= 1e-5) left = (int) (0.05 * rate);
        else if (left == 0) return x;
        else if (--left == 0) { acts[(size_t) channel] = {}; return x; }
        for (size_t i = 0; i < (size_t) used; ++i)
        {
            double cut = 0;
            for (size_t k = 0; k < (size_t) used; ++k) cut += inverse[i][k] * stick[k];
            cut = std::clamp (cut, 0.0, 30.0);
            const double a = std::exp (-cut * 0.057564627324851145), k = 1 / (narrow * a);
            x = acts[(size_t) channel][i].tick (x, { warp[i], k, 1, k * (a * a - 1), 0 });
        }
        return x;
    }

    double level (int band) const { return 20 * std::log10 (std::max (top[0][(size_t) band], top[1][(size_t) band]) + 1e-6); }
    int bands() const { return used; }
    std::array<Set, 2> goal {};

private:
    static constexpr double sharp = 2.8, narrow = 4.3;
    static double bell (double centre, double hz, double cut)
    {
        const double a = std::pow (10, -cut / 40), s = hz / centre, d = (1 - s * s) * (1 - s * s), n = a * s / narrow, m = s / (narrow * a);
        return -10 * std::log10 ((d + n * n) / (d + m * m));
    }
    double rate = 48000, fall = 0, rise = 0, drop = 0;
    int used = count, head = 0;
    std::array<int, 2> awake {};
    std::array<SvfCoefficients, count> ears;
    Set warp {}, lines {}, gate {};
    std::array<Set, count> inverse {}, leak {};
    std::array<Set, 2> top {}, eased {};
    std::array<std::array<SvfState, count>, 2> hears, again, acts;
    std::array<std::vector<Set>, 2> wait;
};
}
