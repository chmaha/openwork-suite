#include "Linear.h"
#include <cmath>
#include <numbers>
#include <utility>

namespace openwork::eq
{
void Linear::prepare (double sampleRate)
{
    rate = sampleRate;
    const auto most = (size_t) sizeFor (resolutions - 1);
    for (int i = 0; i < resolutions; ++i) ffts[(size_t) i] = Fft (sizeFor (i));
    for (auto* set : { &input, &output, &next })
        for (auto& v : *set) v.assign (most, 0);
    for (auto& v : level) v.assign (most / 2 + 1, 1);
    for (auto& v : matrix) v.assign (most / 2 + 1, 0);
    for (auto& v : buffers) v.assign (most, {});
    plan.reserve ((size_t) maxBands * (most / 2 / chunk + 1) + most / 2 / chunk + 400);
    for (auto* k : { &now, &old })
        for (auto& v : *k) v.assign (most / 2 + 1, {});
    window.assign (most, 0);
    const auto bins = (size_t) (4096 * (rate > 100000 ? 4 : rate > 50000 ? 2 : 1) + 1);
    for (auto& s : spectra)
        for (auto& v : s) v.assign (bins, 0);
    choose (chosen);
}

void Linear::choose (int resolution)
{
    chosen = std::clamp (resolution, 0, resolutions - 1);
    size = sizeFor (chosen);
    delay = chosen < spread ? 4 : 8;
    hop = size / (2 * delay);
    length = size - hop;
    for (int i = 0; i < length; ++i)
    {
        const double x = std::abs (i - length / 2) / (length / 2.0);
        window[(size_t) i] = x < 0.5 ? 1 : 0.5 + 0.5 * std::cos (2 * std::numbers::pi * (x - 0.5));
    }
    reset();
}

void Linear::reset()
{
    for (auto* set : { &input, &output, &next })
        for (auto& v : *set) std::fill (v.begin(), v.end(), 0);
    for (auto& h : history) h.fill (0);
    for (auto& s : spectra)
        for (auto& v : s) std::fill (v.begin(), v.end(), 0);
    filled = turn = 0;
    plan.clear();
    done = cost = 0;
    stale = true;
}

bool Linear::refresh()
{
    bool changed = stale || lowMono != usedMono;
    usedMono = lowMono;
    const auto& offsets = history[(size_t) turn];
    for (size_t i = 0; i < bands.size(); ++i)
    {
        const auto& b = bands[i];
        if (! stale && b == used[i] && std::abs (offsets[i] - usedOffset[i]) < 1e-4) continue;
        if (! b.on && ! used[i].on && ! stale) { used[i] = b; continue; }
        used[i] = b;
        usedOffset[i] = offsets[i];
        changed = true;
        if (! b.on) continue;
        designs[i] = prototype (b.shape, b.order, b.frequency, b.gain + offsets[i], b.q, rate);
        for (int k = 0; k <= size / 2; k += chunk) add (Job::level, (int) i, k, 1);
    }
    for (const auto& c : spectra[(size_t) turn])
        for (double g : c) changed = changed || g != 0;
    for (const auto& c : spectra[(size_t) ((turn + delay - 1) % delay)])
        for (double g : c) changed = changed || g != 0;
    stale = false;
    return changed;
}

void Linear::blend (int from, int to)
{
    const int half = size / 2;
    auto &ll = matrix[0], &lr = matrix[1], &rl = matrix[2], &rr = matrix[3];
    for (int k = from; k < to; ++k)
    {
        ll[(size_t) k] = rr[(size_t) k] = 1;
        lr[(size_t) k] = rl[(size_t) k] = 0;
    }
    const auto middle = [&] (size_t k, double m, double s)
    {
        const double p = (m + s) / 2, q = (m - s) / 2, a = ll[k], b = lr[k], c = rl[k], d = rr[k];
        ll[k] = p * a + q * c;
        lr[k] = p * b + q * d;
        rl[k] = q * a + p * c;
        rr[k] = q * b + p * d;
    };
    for (size_t i = 0; i < used.size(); ++i)
    {
        if (! used[i].on) continue;
        const auto place = used[i].place;
        for (auto k = (size_t) from; k < (size_t) to; ++k)
        {
            const double g = level[i][k];
            if (place == Place::stereo || place == Place::left) { ll[k] *= g; lr[k] *= g; }
            if (place == Place::stereo || place == Place::right) { rl[k] *= g; rr[k] *= g; }
            if (place == Place::mid) middle (k, g, 1);
            if (place == Place::side) middle (k, 1, g);
        }
    }
    if (usedMono > 0)
        for (int k = from; k < to; ++k) middle ((size_t) k, 1, lowMonoGain (k * rate / size, usedMono));
    const auto& extra = spectra[(size_t) turn];
    bool any = false;
    for (const auto& c : extra)
        for (double g : c) any = any || g != 0;
    if (any)
        for (int k = from; k < to; ++k)
        {
            const double at = (double) k / half * (double) (extra[0].size() - 1);
            const auto low = std::min ((size_t) at, extra[0].size() - 2);
            double g[4];
            for (size_t c = 0; c < 4; ++c) g[c] = std::pow (10, (extra[c][low] + (at - (double) low) * (extra[c][low + 1] - extra[c][low])) / 20);
            ll[(size_t) k] *= g[0];
            lr[(size_t) k] *= g[0];
            rl[(size_t) k] *= g[1];
            rr[(size_t) k] *= g[1];
            middle ((size_t) k, g[2], g[3]);
        }
}

void Linear::add (Job job, int a, int b, size_t price)
{
    cost += price;
    plan.push_back ({ job, a, b, cost });
}

void Linear::transform (int buffer)
{
    const auto heavy = (size_t) (size / 4096);
    for (int i = 0; i < ffts[(size_t) chosen].parts(); ++i) add (Job::turn, buffer, i, heavy);
}

void Linear::begin()
{
    const bool start = stale;
    const auto heavy = (size_t) (size / 4096);
    plan.clear();
    done = cost = 0;
    moving = refresh();
    if (moving)
    {
        std::swap (now, old);
        for (int k = 0; k <= size / 2; k += chunk) add (Job::blend, k, 0, 3);
        for (int pair = 0; pair < 2; ++pair)
        {
            add (Job::fold, pair, 0, heavy);
            transform (1);
            add (Job::window, pair, 0, heavy);
            transform (2);
            add (Job::split, pair, 0, heavy);
        }
        if (start) add (Job::prime, 0, 0, heavy);
    }
    transform (0);
    for (int which = 0; which < (moving ? 2 : 1); ++which)
    {
        add (Job::multiply, which, 0, heavy);
        transform (2 + which);
    }
    add (Job::finish, 0, 0, heavy);
    for (int i = 0; i < size; ++i) buffers[0][(size_t) i] = { input[0][(size_t) i], input[1][(size_t) i] };
    for (auto& c : input) std::copy (c.begin() + hop, c.begin() + size, c.begin());
}

void Linear::deliver()
{
    work (cost);
    std::swap (output, next);
}

void Linear::work (size_t until)
{
    for (; done < plan.size() && plan[done].due <= until; ++done) run (plan[done]);
}

void Linear::run (const Unit& unit)
{
    const int half = size / 2;
    const auto& fft = ffts[(size_t) chosen];
    const auto wrap = [this] (int i) { return (size_t) ((i + size) % size); };
    auto &folded = buffers[1], &first = buffers[2], &second = buffers[3];
    switch (unit.job)
    {
        case Job::level:
            for (int k = unit.b; k < std::min (unit.b + chunk, half + 1); ++k) level[(size_t) unit.a][(size_t) k] = std::sqrt (analoguePower (designs[(size_t) unit.a], 2 * std::numbers::pi * k / size));
            break;
        case Job::blend:
            blend (unit.a, std::min (unit.a + chunk, half + 1));
            break;
        case Job::fold:
        {
            const auto &a = matrix[(size_t) unit.a * 3], &b = matrix[unit.a == 0 ? 1 : 2];
            for (int k = 0; k <= half; ++k) folded[(size_t) k] = folded[wrap (-k)] = { b[(size_t) k], a[(size_t) k] };
            break;
        }
        case Job::window:
            for (int i = 0; i < size; ++i)
            {
                const auto v = i < length ? folded[wrap (i - length / 2)] * (window[(size_t) i] / size) : Complex();
                first[(size_t) i] = { v.imag(), v.real() };
            }
            break;
        case Job::split:
            for (int k = 0; k <= half; ++k)
            {
                const auto [x, y] = Fft::split (first[(size_t) k], first[wrap (-k)]);
                now[(size_t) unit.a * 3][(size_t) k] = x;
                now[unit.a == 0 ? 1 : 2][(size_t) k] = y;
            }
            break;
        case Job::prime:
            for (size_t i = 0; i < 4; ++i) std::copy_n (now[i].begin(), half + 1, old[i].begin());
            break;
        case Job::multiply:
        {
            const auto& k = unit.a == 0 ? now : old;
            auto& out = buffers[(size_t) unit.a + 2];
            for (int i = 0; i <= half; ++i)
            {
                const auto at = (size_t) i, mirror = wrap (-i);
                const auto [l, r] = Fft::split (buffers[0][at], buffers[0][mirror]);
                const Complex x = times (k[0][at], l) + times (k[1][at], r), y = times (k[2][at], l) + times (k[3][at], r);
                out[at] = { x.imag() + y.real(), x.real() - y.imag() };
                if (mirror != at) out[mirror] = { y.real() - x.imag(), x.real() + y.imag() };
            }
            break;
        }
        case Job::turn:
            fft.part (buffers[(size_t) unit.a].data(), unit.b);
            break;
        case Job::finish:
            for (int i = 0; i < hop; ++i)
            {
                const auto at = (size_t) (size - hop + i);
                auto v = first[at];
                if (moving) v = second[at] + (v - second[at]) * ((i + 1.0) / hop);
                next[0][(size_t) i] = v.imag() / size;
                next[1][(size_t) i] = v.real() / size;
            }
            break;
    }
}
}
