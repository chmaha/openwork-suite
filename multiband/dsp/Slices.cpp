#include "Slices.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace openwork::multiband
{
double Slice::weight (double hz) const
{
    if (! on) return 0;
    const double f = std::max (hz, 1e-3);
    return (low <= 20.5 ? 1 : 1 / (1 + std::pow (low / f, 2 * n))) * (high >= 19900 ? 1 : 1 / (1 + std::pow (f / high, 2 * n)));
}

void Slices::prepare (double r)
{
    rate = r;
    const int times = rate > 100000 ? 4 : rate > 50000 ? 2 : 1;
    size = 4096 * times;
    hop = size / 8;
    reach = (size - hop) / 2;
    fft = Fft (size);
    for (auto* set : { &now, &old })
        for (auto& v : *set) v.assign ((size_t) size / 2 + 1, 0);
    for (auto& v : line) v.assign ((size_t) size, 0);
    past.assign ((size_t) size, {});
    for (auto* v : { &spectrum, &buffer, &kernel }) v->assign ((size_t) size, {});
    for (auto* set : { &output, &coming })
        for (auto& v : *set) v.assign ((size_t) hop, {});
    plan.reserve (512);
    reset();
}

void Slices::reset()
{
    for (auto& v : line) std::fill (v.begin(), v.end(), 0);
    std::fill (past.begin(), past.end(), Pair {});
    for (auto* set : { &output, &coming })
        for (auto& v : *set) std::fill (v.begin(), v.end(), Complex());
    live = moving = {};
    used = {};
    filled = head = 0;
    plan.clear();
    done = cost = 0;
    fresh = true;
}

void Slices::next (const Pair& in, Pair& dry, std::array<Pair, bands>& out)
{
    const auto at = (size_t) filled;
    for (size_t c = 0; c < 2; ++c) line[c][(size_t) (size - hop) + at] = in[c];
    past[(size_t) head] = in;
    dry = past[wrap (head - latency())];
    head = (head + 1) % size;
    for (size_t b = 0; b < bands; ++b) out[b] = { output[b][at].real(), output[b][at].imag() };
    if (++filled < hop)
    {
        if (filled % 16 == 0) work (cost * (size_t) filled / (size_t) (hop - 16));
        return;
    }
    filled = 0;
    work (cost);
    std::swap (output, coming);
    begin();
}

void Slices::add (Job job, int a, int b, size_t price)
{
    cost += price;
    plan.push_back ({ job, a, b, cost });
}

void Slices::transform (int which)
{
    for (int i = 0; i < fft.parts(); ++i) add (Job::turn, which, i, 1);
}

void Slices::begin()
{
    plan.clear();
    done = cost = 0;
    for (size_t b = 0; b < bands; ++b)
    {
        moving[b] = wanted[b] != used[b];
        if (moving[b]) std::swap (now[b], old[b]);
        live[b] = wanted[b].on || used[b].on;
        if (! live[b]) std::fill (coming[b].begin(), coming[b].end(), Complex());
        used[b] = wanted[b];
    }
    for (int b = 0; b < bands; b += 2)
    {
        if (! moving[(size_t) b] && ! moving[(size_t) b + 1]) continue;
        add (Job::sample, b, 0, 2);
        transform (1);
        add (Job::window, b, 0, 1);
        transform (1);
        add (Job::keep, b, 0, 1);
    }
    transform (0);
    for (int b = 0; b < bands; ++b)
        for (int which = 0; live[(size_t) b] && which < (moving[(size_t) b] && ! fresh ? 2 : 1); ++which)
        {
            add (Job::multiply, b, which, 1);
            transform (2);
            add (Job::take, b, which, 1);
        }
    fresh = false;
    for (size_t i = 0; i < (size_t) size; ++i) spectrum[i] = { line[0][i], line[1][i] };
    for (auto& v : line) std::copy (v.begin() + hop, v.end(), v.begin());
}

void Slices::work (size_t until)
{
    for (; done < plan.size() && plan[done].due <= until; ++done) run (plan[done]);
}

void Slices::run (const Unit& u)
{
    const int half = size / 2;
    const auto b = (size_t) u.a;
    switch (u.job)
    {
        case Job::sample:
            for (int k = 0; k <= half; ++k)
            {
                const double hz = k * rate / size;
                kernel[(size_t) k] = kernel[wrap (-k)] = { used[b].weight (hz), used[b + 1].weight (hz) };
            }
            break;
        case Job::window:
            for (int i = 0; i <= half; ++i)
            {
                const double x = (double) i / reach, w = x >= 1 ? 0 : x < 0.5 ? 1 : 0.5 + 0.5 * std::cos (2 * std::numbers::pi * (x - 0.5));
                kernel[(size_t) i] *= w / size;
                if (i > 0 && i < half) kernel[wrap (-i)] *= w / size;
            }
            break;
        case Job::keep:
            for (size_t k = 0; k <= (size_t) half; ++k)
            {
                if (moving[b]) now[b][k] = kernel[k].real();
                if (moving[b + 1]) now[b + 1][k] = kernel[k].imag();
            }
            break;
        case Job::multiply:
        {
            const auto& gain = u.b == 0 ? now[b] : old[b];
            for (int k = 0; k <= half; ++k)
            {
                const auto i = (size_t) k, mirror = wrap (-k);
                buffer[i] = { spectrum[i].imag() * gain[i], spectrum[i].real() * gain[i] };
                if (mirror != i) buffer[mirror] = { spectrum[mirror].imag() * gain[i], spectrum[mirror].real() * gain[i] };
            }
            break;
        }
        case Job::turn:
            fft.part ((u.a == 0 ? spectrum : u.a == 1 ? kernel : buffer).data(), u.b);
            break;
        case Job::take:
            for (int i = 0; i < hop; ++i)
            {
                const auto& v = buffer[(size_t) (reach + i)];
                const Complex y { v.imag() / size, v.real() / size };
                if (u.b == 0) coming[b][(size_t) i] = y;
                else coming[b][(size_t) i] = y + (coming[b][(size_t) i] - y) * (0.5 - 0.5 * std::cos (std::numbers::pi * (i + 1) / hop));
            }
            break;
    }
}
}
