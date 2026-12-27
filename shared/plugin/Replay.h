#pragma once
#include <array>
#include <atomic>
#include <functional>
#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>

class Base;

class Replay
{
public:
    enum State { idle, waiting, taking, taken, making, ready, failed };
    struct Clock { bool running = false, plays = true, placed = false; double beat = 0, tempo = 120; long long place = 0; };
    explicit Replay (Base& b) : base (b) {}
    ~Replay();

    // Window

    void record (bool sides, double seconds);
    void advance();
    void leave();
    void play (int which, bool fromStart);
    void stop() { wanted = -1; }
    State state() const { return now; }
    int playing() const { return wanted; }
    double progress() const { return length > 0 ? juce::jlimit (0.0, 1.0, (double) kept.load() / length) : 0; }
    double place() const { return length > 0 ? (double) spot.load() / length : 0; }
    double seconds() const { return rate > 0 ? length / rate : 0; }
    int calls() const { return heard; }
    float apart() const { return juce::Decibels::gainToDecibels (gains[0] / gains[1]); }
    float gain (int which) const { return gains[(size_t) which]; }
    const char* trouble() const { return reason; }
    const std::vector<float>& shape() const { return peaks; }
    const std::vector<float>& sound (int which) const { return both[(size_t) which]; }
    static double luck (int tries, int right);

    // Playback

    void prepare (double rate, int in, int out);
    void hear (const double* const* audio, const double* const* side, int channels, int count, const Clock&);
    template <typename Sample> void speak (Sample* const* audio, int channels, int count);

private:
    void make();
    void fail (const char* why) { reason = why; now = failed; }
    Base& base;
    std::atomic<State> now { idle };
    std::atomic<const char*> reason { "" };
    std::array<std::unique_ptr<juce::AudioProcessor>, 2> copies;
    std::vector<float> in, peaks;
    std::array<std::vector<float>, 2> both, made;
    std::array<float, 2> gains { 1, 1 }, found { 1, 1 };
    Clock start;
    double rate = 0;
    int length = 0, wide = 2, tall = 2, arriving = 2, leaving = 2;
    double hosted = 0;
    std::atomic<int> kept { 0 }, wanted { -1 }, starts { 0 }, spot { 0 }, heard { 0 };
    std::atomic<bool> quit { false }, done { false }, covers { false };
    std::array<double, 2> open {};
    double cover = 0;
    int started = 0;
    bool restarting = false;
    juce::SpinLock lock;
    std::unique_ptr<juce::ThreadPool> pool;
    void halt();
};
