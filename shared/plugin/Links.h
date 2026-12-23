#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

class Links
{
public:
    static constexpr int none = -1, follows = 1 << 16;

    Links() { clear(); }
    void clear() { for (auto& t : targets) t = none; }

    int codeOf (int controller) const { return targets[(size_t) controller]; }
    int controllerOf (int code) const
    {
        for (int i = 0; i < 128; ++i)
            if (targets[(size_t) i] == code) return i;
        return none;
    }

    void tie (int controller, int code)
    {
        for (auto& t : targets)
            if (t == code) t = none;
        if (controller >= 0) targets[(size_t) controller] = code;
    }

    void wait (int code) { waiting = code; }
    int waitsFor() const { return waiting; }

    void learn (int controller)
    {
        if (const int code = waiting.exchange (none); code != none) tie (controller, code);
    }

private:
    std::array<std::atomic<int>, 128> targets;
    std::atomic<int> waiting { none };
};
