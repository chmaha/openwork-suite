#pragma once
#include "Listen.h"
#include <atomic>

namespace openwork::meter
{
struct Range { double low, high; const char* name; };
inline constexpr std::array<Range, 4> ranges {{ { 40, 200, "Bass" }, { 200, 2000, "Middle" }, { 2000, 16000, "Highs" }, { 40, 16000, "All" } }};

struct Image { float width = 0, correlation = 1, lost = 0; };

struct Picture
{
    Listen::Curve average {}, live {}, peak {}, lost {};
    std::array<Image, ranges.size()> images {};
    double seconds = 0;
    int number = 0;
    bool ready = false, sounding = false;
};

class Balance
{
public:
    void prepare (double rate);
    void reset();
    void add (const float* mid, const float* side, int count, bool counts);
    const Picture& picture() const { return now; }

private:
    struct Powers
    {
        std::vector<double> all, mid, side, cross;
        void clear (size_t n) { for (auto* v : { &all, &mid, &side, &cross }) v->assign (n, 0); }
    };
    struct Look
    {
        void prepare (int length);
        bool add (float m, float s, Powers& to);
        int length = 0, filled = 0;
        Fft fft;
        std::vector<double> window, mid, side;
        std::vector<Complex> work;
    };
    void whole();
    void quick();
    double rate = 48000;
    Look slow, fast;
    Powers one, total, brief, glide;
    int heard = 0;
    bool peaked = false;
    Picture now;
};
}
