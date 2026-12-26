#pragma once
#include <algorithm>
#include <cmath>

namespace openwork::strip
{
class Expander
{
public:
    struct Settings { double threshold = -40, ratio = 4, range = 40, attack = 0.5, hold = 40, release = 150; bool operator== (const Settings&) const = default; };
    static constexpr double gap = 4, settle = 10;

    static double target (const Settings& s, double level, bool open) { return open || level >= s.threshold ? 0 : std::min (s.range, (s.ratio - 1) * (s.threshold - level)); }

    void prepare (double sampleRate) { rate = sampleRate; fit(); reset(); }
    void set (const Settings& s) { if (s != now) { now = s; fit(); } }
    void reset() { peak = 0; down = 0; waits = 0; open = false; }

    double next (double loudest) { return act (sense (loudest)); }

    double sense (double loudest)
    {
        peak = std::max (loudest, peak * fall);
        return 20 * std::log10 (peak + 1e-9);
    }

    double act (double level)
    {
        if (level >= now.threshold) { open = true; waits = stay; }
        else if (level >= now.threshold - gap && open) waits = stay;
        else if (waits > 0) --waits;
        else open = false;
        const double goal = target (now, level, open);
        down = goal + (down - goal) * (goal < down ? up : back);
        return down;
    }

    static double gain (double decibels) { return decibels < 1e-6 ? 1 : std::exp (decibels * -0.11512925464970229); }

private:
    void fit()
    {
        const auto pole = [this] (double ms) { return std::exp (-1000 / (std::max (0.01, ms) * rate)); };
        fall = pole (settle);
        up = pole (now.attack);
        back = pole (now.release);
        stay = (int) (now.hold * rate / 1000);
    }

    Settings now;
    double rate = 48000, peak = 0, down = 0, fall = 0, up = 0, back = 0;
    int stay = 0, waits = 0;
    bool open = false;
};
}
