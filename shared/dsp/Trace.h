#pragma once
#include "Story.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <vector>

class Trace
{
public:
    static constexpr int size = 65536, perSecond = 200;
    Story story;
    void prepare (double rate) { step = std::max (1, (int) (rate / perSecond)); }
    void add (float in, float out, float down, float loud)
    {
        now.in = std::max (now.in, in);
        now.out = std::max (now.out, out);
        if (std::abs (down) > std::abs (now.down)) now.down = down;
        if (++count < step) return;
        const int h = head.load (std::memory_order_relaxed);
        auto& s = data[(size_t) (h % size)];
        s[0].store (now.in, std::memory_order_relaxed);
        s[1].store (now.out, std::memory_order_relaxed);
        s[2].store (now.down, std::memory_order_relaxed);
        s[3].store (loud, std::memory_order_relaxed);
        head.store (h + 1, std::memory_order_release);
        now.loud = loud;
        story.add (now);
        now = {};
        count = 0;
    }
    int written() const { return head.load (std::memory_order_acquire); }
    Moment at (int i) const { const auto& s = data[(size_t) (i % size)]; return { s[0].load (std::memory_order_relaxed), s[1].load (std::memory_order_relaxed), s[2].load (std::memory_order_relaxed), s[3].load (std::memory_order_relaxed) }; }

private:
    std::vector<std::array<std::atomic<float>, 4>> data = std::vector<std::array<std::atomic<float>, 4>> ((size_t) size);
    std::atomic<int> head { 0 };
    Moment now;
    int step = 240, count = 0;
};
