#pragma once
#include "../../shared/dsp/Listen.h"
#include "Curve.h"

namespace openwork::stereo
{
inline constexpr int mostPoints = 8;

// How much each frequency loses when both sides are added, with sides against middle in dB

inline double lost (double wide) { return 10 * std::log10 (1 + std::pow (10, wide / 10)); }

struct Loss
{
    double from = 0, to = 0, most = 0;
    bool any() const { return most > 0; }
};

Loss losses (const Listen::Curve& wide, double limit = 3.5);
Curve gentler (const Curve& now, const Listen::Curve& wide, double most = 2);
Curve toward (const Curve& now, const Listen::Curve& wide, const Listen::Curve& wanted, double most = 6);

// Time between left and right: one measurement over everything heard

class Timing
{
public:
    struct Result { bool sure = false, reversed = false; double samples = 0; };
    void begin (double rate);
    void add (const float* middle, const float* sides, int count);
    double seconds() const { return heard * (double) (length / 2) / rate; }
    Result result() const;

private:
    double rate = 48000;
    int length = 32768, filled = 0, heard = 0;
    Fft fft;
    std::vector<double> window, left, right;
    std::vector<Complex> in, work, cross;
};
}
