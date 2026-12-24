#pragma once
#include <juce_audio_basics/juce_audio_basics.h>

class Catch
{
public:
    static constexpr int longest = 60;
    void prepare (double r)
    {
        if (std::exchange (rate, r) != r) { taking = false; kept = 0; }
    }
    void listen (bool on)
    {
        if (on)
        {
            std::vector<float> fresh ((size_t) (rate * longest) * 2, 0.0f);
            const juce::SpinLock::ScopedLockType guard (lock);
            ring.swap (fresh);
            kept = 0;
        }
        taking = on;
    }
    bool listening() const { return taking; }
    double seconds() const { return rate > 0 ? (double) juce::jmin (kept.load(), (long long) room()) / rate : 0; }
    double sampleRate() const { return rate; }
    std::vector<float> take()
    {
        const juce::SpinLock::ScopedLockType guard (lock);
        const auto total = (size_t) kept.load(), all = room();
        if (all == 0) return {};
        std::vector<float> out (2 * std::min (all, total));
        const size_t from = total > all ? total % all : 0;
        for (size_t i = 0; i < out.size() / 2; ++i)
            for (size_t c = 0; c < 2; ++c) out[2 * i + c] = ring[2 * ((from + i) % all) + c];
        return out;
    }
    void add (const double* const* audio, int channels, int count)
    {
        if (! taking.load (std::memory_order_relaxed)) return;
        const juce::SpinLock::ScopedTryLockType guard (lock);
        if (! guard.isLocked() || ring.empty()) return;
        const auto all = (long long) room();
        auto at = kept.load (std::memory_order_relaxed);
        for (int i = 0; i < count; ++i, ++at)
            for (int c = 0; c < 2; ++c) ring[(size_t) (2 * (at % all) + c)] = (float) audio[juce::jmin (c, channels - 1)][i];
        kept = at;
    }

private:
    size_t room() const { return ring.size() / 2; }
    std::vector<float> ring;
    juce::SpinLock lock;
    double rate = 0;
    std::atomic<long long> kept { 0 };
    std::atomic<bool> taking { false };
};
