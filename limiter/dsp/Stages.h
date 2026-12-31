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
    void stayAwake (bool stays) { chain.stayAwake (stays); }
    bool resting() const { return chain.resting(); }
    bool guarded() const { return guard; }
    void play (Bond::Part p) { if (std::exchange (role, p) != p) clear(); }
    double fell() { return std::exchange (lately, 0.0); }
    using Pointers = std::array<double*, channels>;
    using Readers = std::array<const double*, channels>;

    template <typename Watch> static void process (std::vector<Master>& all, const Pointers* audio, const Readers* key, const int* counts, const Bond& bond, const Bond& calm, int samples, Watch&& watch)
    {
        for (int at = 0; at < samples; at += chunk)
        {
            const int part = std::min (chunk, samples - at);
            Master* list[Crew::most];
            Pointers sound[Crew::most];
            Readers side[Crew::most];
            Crew crew;
            crew.size = 0;
            crew.pairs = bond.pairs();
            crew.all = bond.all();
            crew.calmPairs = calm.pairs();
            crew.calmAll = calm.all();
            crew.front = bond.front;
            crew.centre = bond.centre;
            for (size_t g = 0; g < all.size(); ++g)
            {
                Pointers here {};
                Readers beside {};
                for (size_t c = 0; c < (size_t) counts[g]; ++c)
                {
                    here[c] = audio[g][c] + at;
                    if (key != nullptr) beside[c] = key[g][c] + at;
                }
                if (all[g].role == Bond::Part::idle) { all[g].pass (here.data(), counts[g], part); continue; }
                const auto k = crew.size++;
                list[k] = &all[g];
                sound[k] = here;
                side[k] = beside;
                crew.channels[k] = counts[g];
                crew.joins[k] = all[g].role == Bond::Part::joins;
            }
            if (crew.size > 0) work (list, crew, sound, key != nullptr ? side : nullptr, part);
            for (size_t g = 0; g < all.size(); ++g)
                if (auto& one = all[g]; one.waiting || one.silent > 0 || one.fade < 1)
                {
                    Pointers here {};
                    for (size_t c = 0; c < (size_t) counts[g]; ++c) here[c] = audio[g][c] + at;
                    one.soften (here.data(), counts[g], part);
                }
            for (int n = 0; n < part; ++n)
            {
                double most = 0;
                for (size_t k = 0; k < crew.size; ++k)
                {
                    most = std::max (most, list[k]->down[(size_t) n]);
                    list[k]->lately = std::max (list[k]->lately, list[k]->down[(size_t) n]);
                }
                watch (at + n, most);
            }
        }
    }

    template <typename Watch> void process (double* const* audio, const double* const* key, int count, int samples, Watch&& watch)
    {
        for (int at = 0; at < samples; at += chunk)
        {
            const int part = std::min (chunk, samples - at);
            Master* one[] { this };
            Pointers sound {};
            Readers side {};
            for (size_t c = 0; c < (size_t) count; ++c)
            {
                sound[c] = audio[c] + at;
                if (key != nullptr) side[c] = key[c] + at;
            }
            work (one, { 1, { count } }, &sound, key != nullptr ? &side : nullptr, part);
            if (waiting || silent > 0 || fade < 1) soften (sound.data(), count, part);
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
    static void work (Master* const* all, const Crew&, const Pointers* audio, const Readers* key, int samples);
    static void act (Kind, Master* const* all, const Crew&, const Pointers* audio, const Readers* key, int samples, int passed);
    static void limit (Master* const* all, const Crew&, const Pointers* audio, const Readers* key, int samples, bool adds);
    void begin (const double* const* audio, const double* const* key, int count, int samples);
    void pass (double* const* audio, int count, int samples);
    void finish (double* const* audio, int count, int samples, int rest, bool louder);
    Bond::Part role = Bond::Part::joins;
    double lately = 0;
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
