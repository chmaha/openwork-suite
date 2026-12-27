#pragma once
#include "Loudness.h"
#include "Peaks.h"
#include <cstdint>
#include <memory>
#include <vector>

namespace openwork::rider
{
// Loudness and peaks of each hundredth of a second, at its place in the song

struct Level { int slot = 0; float power = 0, peak = 0; };

class Recorder
{
public:
    static constexpr int each = 100;

    void prepare (double rate, const std::vector<double>& weights);
    void drop() { filled = 0; }
    void findPeaks (bool on) { peaky = on; }

    template <typename Take>
    void process (const double* const* audio, int channels, int count, long long place, Take&& take)
    {
        for (int i = 0; i < count; ++i, ++place)
        {
            if (filled == 0 || place != next) begin (place);
            for (int c = 0; c < std::min (channels, (int) Loudness::most); ++c)
            {
                if (peaky) peak = std::max (peak, peaks[(size_t) c].next (audio[c][i]));
                if (weight[(size_t) c] > 0) sum += weight[(size_t) c] * weigh (audio[c][i], (size_t) c);
            }
            ++filled;
            next = place + 1;
            if (next < end) continue;
            if (filled == end - start) take (Level { slot, (float) (sum / filled), (float) peak });
            filled = 0;
        }
    }

private:
    void begin (long long place);
    double weigh (double x, size_t channel);
    using Filter = std::array<double, 5>;
    Filter shelf {}, cut {};
    std::array<double, Loudness::most> weight {};
    std::array<std::array<double, 4>, Loudness::most> state {};
    std::array<Peaks, Loudness::most> peaks;
    long long rate = 48000, start = 0, end = 0, next = 0;
    int slot = 0, filled = 0;
    bool peaky = true;
    double sum = 0, peak = 0;
};

class Record
{
public:
    static constexpr int longest = 6 * 3600 * Recorder::each;
    static constexpr float unknown = -1;
    void clear() { first = 0; power.clear(); peak.clear(); known = 0; }
    void add (const Level&);
    void end (int slot);
    double soundFrom (int slot) const;
    bool empty() const { return known == 0; }
    double seconds() const { return (double) known / Recorder::each; }
    int size() const { return (int) power.size(); }
    std::vector<std::int16_t> pack() const;
    static Record unpack (int first, const std::vector<std::int16_t>&);
    int first = 0;
    std::vector<float> power, peak;

private:
    int known = 0;
};

enum Aim { integrated, shortTerm, momentary, truePeak, aims };
using Reading = std::array<double, aims>;
Reading measure (const Record&, double gain = 0);
double range (const Record&);

// One volume for the whole piece: the wish, or as close as the ceiling allows

struct Peak { int slot = 0; double over = 0, done = 0; int from = 0, to = 0; double share = 1; bool lasting() const { return share < 0.01; } };
struct Fit
{
    double wish = 0, room = 0, gain = 0;
    bool any = false;
    Reading before {}, after {};
    double rangeBefore = 0, rangeAfter = 0;
    std::vector<Peak> above;
    std::vector<float> curve, quick;
    std::vector<bool> against;
    double building = 0;
    double missing() const { return wish - gain; }
};
Fit fit (const Record&, Aim, double target, double ceiling);
std::vector<Peak> above (const Record&, double gain, double ceiling);
std::vector<float> course (const Record&, int columns);
}
