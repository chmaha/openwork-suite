#pragma once
#include "Dynamics.h"
#include <utility>

namespace openwork::meter
{
// The whole piece in at most 2048 columns, for reports

struct Trip
{
    struct Column
    {
        float momentary = Loudness::silent, recent = Loudness::silent;
        std::array<std::pair<float, float>, Loudness::most> reach {};
    };
    std::vector<Column> columns;
    double each = 0.1, seconds = 0, peakAt = 0, recentAt = 0, momentaryAt = 0;
    float sample = 0;
    int overs = 0;
};

class Course
{
public:
    static constexpr int size = 2048;

    void add (const Dynamics& d, const double* const* audio, int channels, int count)
    {
        if (std::exchange (starts, d.starts) != d.starts) restart();
        for (int c = 0; c < std::min (channels, (int) Loudness::most); ++c)
        {
            auto& [low, high] = now.reach[(size_t) c];
            for (int i = 0; i < count; ++i)
            {
                low = std::min (low, (float) audio[c][i]);
                high = std::max (high, (float) audio[c][i]);
            }
        }
        if (d.rounded()) take (d);
    }

    void close (const Dynamics& d) { if (! d.rounded()) take (d); }

    Trip read() const
    {
        Trip t;
        for (int k = 0; k < 8; ++k)
        {
            const int before = turn, many = count;
            t.columns.resize ((size_t) many);
            for (int i = 0; i < many; ++i) t.columns[(size_t) i] = get (i);
            t.each = 0.1 * per;
            t.seconds = 0.1 * ticks;
            t.peakAt = 0.1 * peakAt;
            t.recentAt = 0.1 * recentAt;
            t.momentaryAt = 0.1 * momentaryAt;
            t.sample = sample;
            t.overs = overs;
            if (before % 2 == 0 && turn == before) return t;
        }
        return {};
    }

private:
    static constexpr size_t wide = 2 + 2 * Loudness::most;

    void restart()
    {
        ++turn;
        count = ticks = overs = peakAt = recentAt = momentaryAt = 0;
        per = 1;
        sample = 0;
        gathered = 0;
        top = topRecent = topMomentary = -200;
        over = false;
        now = held = {};
        ++turn;
    }

    static Trip::Column join (Trip::Column a, const Trip::Column& b)
    {
        a.momentary = std::max (a.momentary, b.momentary);
        a.recent = std::max (a.recent, b.recent);
        for (size_t c = 0; c < a.reach.size(); ++c) a.reach[c] = { std::min (a.reach[c].first, b.reach[c].first), std::max (a.reach[c].second, b.reach[c].second) };
        return a;
    }

    void take (const Dynamics& d)
    {
        auto one = std::exchange (now, {});
        if (d.loud.paused) return;
        one.momentary = ticks >= 3 ? d.loud.momentary.load() : Loudness::silent;
        one.recent = ticks >= 29 ? d.loud.recent.load() : Loudness::silent;
        for (const auto& [low, high] : one.reach) sample = std::max ({ sample.load(), -low, high });
        if (d.last > top) { top = d.last; peakAt = ticks.load(); }
        if (one.recent > topRecent) { topRecent = one.recent; recentAt = ticks + 1; }
        if (one.momentary > topMomentary) { topMomentary = one.momentary; momentaryAt = ticks + 1; }
        if (std::exchange (over, d.last > 1) != (d.last > 1) && over) ++overs;
        ++ticks;
        held = gathered == 0 ? one : join (held, one);
        if (++gathered < per) return;
        gathered = 0;
        put (count, held);
        if (++count < size) return;
        ++turn;
        for (int i = 0; i < size / 2; ++i) put (i, join (get (2 * i), get (2 * i + 1)));
        count = size / 2;
        per = 2 * per;
        ++turn;
    }

    void put (int i, const Trip::Column& c)
    {
        auto& to = data[(size_t) i];
        to[0] = c.momentary;
        to[1] = c.recent;
        for (size_t k = 0; k < c.reach.size(); ++k) { to[2 + 2 * k] = c.reach[k].first; to[3 + 2 * k] = c.reach[k].second; }
    }

    Trip::Column get (int i) const
    {
        const auto& from = data[(size_t) i];
        Trip::Column c;
        c.momentary = from[0];
        c.recent = from[1];
        for (size_t k = 0; k < c.reach.size(); ++k) c.reach[k] = { from[2 + 2 * k], from[3 + 2 * k] };
        return c;
    }

    std::vector<std::array<std::atomic<float>, wide>> data = std::vector<std::array<std::atomic<float>, wide>> ((size_t) size);
    std::atomic<int> count { 0 }, per { 1 }, turn { 0 }, ticks { 0 }, overs { 0 }, peakAt { 0 }, recentAt { 0 }, momentaryAt { 0 };
    std::atomic<float> sample { 0 };
    double top = -200, topRecent = -200, topMomentary = -200;
    Trip::Column now, held;
    int gathered = 0, starts = -1;
    bool over = false;
};
}
