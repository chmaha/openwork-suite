#pragma once
#include "Bond.h"
#include "Fft.h"
#include <array>
#include <span>
#include <vector>

namespace openwork::compressor
{
// Decides where in the spectrum a reduction lands. How much and when is left to
// the compressor: the sound is split into parts that each take a fixed multiple
// of its reduction, and together they are the sound itself.

class Spread
{
public:
    static constexpr int parts = 5;
    static constexpr std::array<double, parts> steps { 0, 0.6, 1, 1.6, 2.6 };
    static constexpr double most = steps.back();
    struct Wish
    {
        double amount = 0, threshold = -18, knee = 12;
        int spare = 0;
        double hertz = 120, spared = 0, link = 1;
        bool coded = false, apart = false;
    };
    static double line (double hertz);
    void prepare (double rate);
    void reset();
    void set (const Wish& w) { wish = w; }
    int latency() const { return size; }
    int room() const { return hop - filled; }
    void feed (const double* const* sound, const double* const* key, int channels, int count);
    void next (int count, std::array<std::array<const double*, 2>, parts>& out);
    static void turn (std::span<Spread* const> all, const int* channels, const bool* joins, double share, const double* reduction);
    double shown (int bin) const { return weights[0][(size_t) bin]; }
    double level (int bin) const { return levels[0][(size_t) bin]; }
    int bins() const { return size / 2 + 1; }
    double hertz (int bin) const { return bin * rate / size; }

private:
    void look (int channels);
    void split (int channels, double reduction);
    double rate = 48000, scale = 1;
    int size = 2048, hop = 256, filled = 0, read = 0;
    Wish wish;
    Fft fft;
    std::vector<double> window, base;
    std::vector<int> low, high;
    std::array<std::vector<double>, 2> sound, key, power, levels, weights;
    std::array<std::array<std::vector<double>, 2>, parts> sum, ready;
    std::vector<double> run, sparing;
    int shape = -1;
    double shapeHertz = 0;
    std::vector<Complex> work, heard;
    std::array<std::vector<Complex>, 2> spectrum;
};
}
