#pragma once
#include "Clipper.h"
#include "Compressor.h"
#include "Highs.h"

namespace openwork::limiter
{
class Master
{
public:
    static constexpr int channels = Limiter::channels, chunk = 64, blocks = 5;
    void prepare (double rate);
    void reset();
    void set (const Settings&, int doublings);
    int latency() const;
    int latency (int rate) const { return latency() + (settings.limit ? chain.latency (rate) - chain.latency() : 0); }
    double cut (int c) { return chain.cut (c); }
    double cutOf (int band) { return chain.cutOf (band); }
    double taken (int block) { return block == (int) Kind::clipper ? clipper.cut() : std::exchange (deep[(size_t) block], 0.0); }
    bool guarded() const { return guard; }
    template <typename Watch> void process (double* const* audio, const double* const* key, int count, int samples, Watch&& watch)
    {
        for (int at = 0; at < samples; at += chunk)
        {
            const int part = std::min (chunk, samples - at);
            double* sound[channels];
            const double* side[channels];
            for (int c = 0; c < count; ++c)
            {
                sound[c] = audio[c] + at;
                side[c] = key != nullptr ? key[c] + at : nullptr;
            }
            work (sound, key != nullptr ? side : nullptr, count, part);
            if (waiting || silent > 0 || fade < 1) soften (sound, count, part);
            for (int n = 0; n < part; ++n) watch (at + n, down[(size_t) n]);
        }
    }

private:
    static bool alike (const Settings&, int, const Settings&, int);
    void apply (const Settings&, int doublings);
    void clear();
    void soften (double* const* audio, int count, int samples);
    bool runs (Kind) const;
    int late (Kind) const;
    void work (double* const* audio, const double* const* key, int count, int samples);
    void act (Kind, double* const* audio, const double* const* key, int count, int samples, int passed);
    struct Ring
    {
        std::array<std::vector<double>, channels> line;
        void prepare (size_t room) { for (auto& l : line) l.assign (room, 0); }
        void reset() { for (auto& l : line) std::fill (l.begin(), l.end(), 0); }
        double& at (int c, long long moment) { auto& l = line[(size_t) c]; return l[(size_t) moment & (l.size() - 1)]; }
    };
    Settings settings, wanted;
    compressor::Compressor body;
    Highs highs;
    Clipper clipper;
    Chain chain;
    Trim last;
    Ring start, beside, dry, aside;
    std::array<double, chunk> down {}, levels {};
    std::array<double, blocks> deep {};
    double level = 1, target = 1, glide = 0, ceiling = 1;
    long long clock = 0;
    double fade = 1, step = 0.004;
    int whole = 0, doublings = 0, next = 0, silent = 0;
    bool waiting = false, guard = false, simple = true;
};
}
