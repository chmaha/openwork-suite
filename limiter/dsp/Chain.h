#pragma once
#include "Bands.h"
#include "Limiter.h"

namespace openwork::limiter
{
class Resample
{
public:
    static constexpr int half = Peaks::delay;
    void prepare (int factor);
    void reset();
    void up (double x, double* to);
    double down (const double* from);

private:
    std::vector<double> filter, low, high;
    int factor = 2, atLow = 0, atHigh = 0;
};

class Trim
{
public:
    static constexpr int channels = Limiter::channels;
    void prepare (double rate);
    void reset();
    void set (double look, double ceiling);
    int latency() const { return reach + Peaks::delay; }
    double tick (double* sound, int count, bool between = true);

private:
    std::array<Peaks, channels> peaks;
    std::array<std::vector<double>, channels> line;
    std::vector<double> kernel, held;
    Highest highest;
    double rate = 48000, ceiling = 1;
    int reach = 48, taps = 0, head = 0, at = 0, quiet = 0;
};

class Chain
{
public:
    static constexpr int channels = Limiter::channels, most = 5;
    static constexpr double fastest = 1.6e6;
    void prepare (double rate);
    void reset();
    void set (const Settings&, int doublings);
    int latency() const { return main() + (settings.truePeak || banded ? trim.latency() : 0); }
    int latency (int doublings) const;
    int longest() const;
    double cut (int c);
    double cutOf (int band) { return banded ? bands.cutOf (band) : 0; }
    template <typename Watch> void process (double* const* audio, const double* const* key, int count, int samples, Watch&& watch)
    {
        for (int n = 0; n < samples; ++n) watch (n, tick (audio, key, count, n));
    }

private:
    int main() const { return banded ? bands.latency() : over == 0 ? plain.latency() : stages[(size_t) over - 1].latency; }
    double higher (const std::array<double, channels>& x, const double* const* key, int count, int n, std::array<double, channels>& gain);
    struct Stage
    {
        Limiter inner;
        std::array<Resample, channels> sound, beside;
        int factor = 2, latency = 0, pick = 0;
    };

    static void follow (Stage&);
    double tick (double* const* audio, const double* const* key, int count, int n);
    Limiter plain;
    std::array<Stage, most> stages;
    Trim trim;
    Bands bands;
    std::array<std::vector<double>, channels> line;
    Settings settings;
    double level = 1, target = 1, glide = 0, ceiling = 1;
    int over = 0, head = 0, top = most;
    bool banded = false;
};
}
