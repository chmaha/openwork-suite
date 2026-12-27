#pragma once
#include "Curve.h"
#include "Shares.h"
#include "Velvet.h"

namespace openwork::stereo
{
enum class Convert { none, toMiddle, fromMiddle };
enum class Hear { all, mono, sides };

struct Settings
{
    double gainLeft = 0, gainRight = 0, panLeft = -1, panRight = 1;
    bool flipLeft = false, flipRight = false, muteLeft = false, muteRight = false, swap = false;
    double middle = 0, sides = 0, middlePan = 0, sidesBalance = 0;
    bool muteMiddle = false, muteSides = false;
    Convert convert = Convert::none;
    double width = 1, spread = 0, turn = 0, delay = 0, output = 0;
    bool shares = false;
    double centre = 0, around = 0;
    Hear hear = Hear::all;
};

class Late
{
public:
    void prepare (double rate);
    void clear();
    void want (double samples, bool now);
    double next (double x);

private:
    struct Tap
    {
        double samples = 0;
        int whole = 0, order = 0;
        std::array<double, 5> a {}, x {}, y {};
    };
    void set (Tap&, double samples);
    double read (Tap&);
    std::vector<double> line;
    std::array<Tap, 2> taps;
    size_t mask = 0, spot = 0;
    int active = 0;
    double wanted = 0, fade = 1, step = 0;
};

class Stereo
{
public:
    void prepare (double rate);
    void clear();
    void want (const Settings&, bool now = false);
    std::shared_ptr<const Kernel> take (std::shared_ptr<const Kernel>, bool now = false);
    bool takes() const { return blend >= 1; }
    int longest() const { return shares.latency(); }
    int latency() const { return s.shares ? shares.latency() : 0; }
    void process (double* left, double* right, int count, float* middle = nullptr, float* sides = nullptr);

private:
    enum { ll, lr, rl, rr, middleLeft, middleRight, sideLeft, sideRight, cosine, sine, out, monoOut, sidesOut, centre, around, spread, gains };
    double shape (double side);
    Settings s;
    double rate = 48000, smooth = 0, blend = 1, blendStep = 0;
    std::array<double, gains> now {}, to {};
    std::array<Late, 2> late;
    std::array<std::shared_ptr<const Kernel>, 2> kernels;
    Convolver convolver;
    Convolver second;
    Shares shares;
    Velvet velvet;
    int active = 0;
};
}
