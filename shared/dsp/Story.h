#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <vector>

struct Moment { float in = 0, out = 0, down = 0, loud = -100; };

inline Moment most (const Moment& a, const Moment& b) { return { std::max (a.in, b.in), std::max (a.out, b.out), std::abs (b.down) > std::abs (a.down) ? b.down : a.down, std::max (a.loud, b.loud) }; }

class Story
{
public:
    static constexpr int size = 4096;
    void restart() { again.store (true, std::memory_order_relaxed); }

    void add (const Moment& m)
    {
        if (again.exchange (false, std::memory_order_relaxed))
        {
            turn.fetch_add (1);
            count = 0;
            per = 1;
            gathered = 0;
            now = {};
            turn.fetch_add (1);
        }
        now = gathered == 0 ? m : most (now, m);
        if (++gathered < per) return;
        gathered = 0;
        put (count, now);
        count.fetch_add (1);
        if (count < size) return;
        turn.fetch_add (1);
        for (int i = 0; i < size / 2; ++i) put (i, most (get (2 * i), get (2 * i + 1)));
        count = size / 2;
        per = per * 2;
        turn.fetch_add (1);
    }

    int read (std::vector<Moment>& to) const
    {
        for (int k = 0; k < 4; ++k)
        {
            const int before = turn, each = per;
            to.resize ((size_t) count.load());
            for (size_t i = 0; i < to.size(); ++i) to[i] = get ((int) i);
            if (before % 2 == 0 && turn == before) return each;
        }
        to.clear();
        return 1;
    }

private:
    void put (int i, const Moment& m)
    {
        auto& s = data[(size_t) i];
        s[0] = m.in;
        s[1] = m.out;
        s[2] = m.down;
        s[3] = m.loud;
    }
    Moment get (int i) const { const auto& s = data[(size_t) i]; return { s[0], s[1], s[2], s[3] }; }

    std::vector<std::array<std::atomic<float>, 4>> data = std::vector<std::array<std::atomic<float>, 4>> ((size_t) size);
    std::atomic<int> count { 0 }, per { 1 }, turn { 0 };
    std::atomic<bool> again { false };
    Moment now;
    int gathered = 0;
};
