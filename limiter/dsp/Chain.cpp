#include "Chain.h"
#include <cstddef>

namespace openwork::limiter
{
// Change of rate

void Resample::prepare (int f)
{
    factor = f;
    const double pi = std::numbers::pi, beta = 10.06;
    const auto bessel = [] (double x) { double sum = 1, term = 1; for (int k = 1; k < 40; ++k) { term *= x * x / (4.0 * k * k); sum += term; } return sum; };
    filter.assign ((size_t) (2 * half * factor + 1), 0);
    double sum = 0;
    for (size_t i = 0; i < filter.size(); ++i)
    {
        const double t = (double) i / factor - half, w = t / half;
        filter[i] = (std::abs (t) < 1e-12 ? 1 : std::sin (pi * t) / (pi * t)) * bessel (beta * std::sqrt (std::max (0.0, 1 - w * w))) / bessel (beta);
        sum += filter[i];
    }
    for (auto& v : filter) v *= factor / sum;
    low.assign (2 * (2 * half + 1), 0);
    high.assign (2 * filter.size(), 0);
    reset();
}

void Resample::reset()
{
    std::fill (low.begin(), low.end(), 0);
    std::fill (high.begin(), high.end(), 0);
    atLow = atHigh = 0;
}

void Resample::up (double x, double* to)
{
    constexpr int size = 2 * half + 1;
    low[(size_t) atLow] = low[(size_t) (atLow + size)] = x;
    atLow = (atLow + 1) % size;
    const double* newest = low.data() + atLow + size - 1;
    for (int p = 0; p < factor; ++p)
    {
        double y = 0;
        for (int i = 0; i * factor + p < (int) filter.size(); ++i) y += filter[(size_t) (i * factor + p)] * newest[-i];
        to[p] = y;
    }
}

double Resample::down (const double* from)
{
    const auto size = filter.size();
    const auto put = [&] (double x)
    {
        high[(size_t) atHigh] = high[(size_t) atHigh + size] = x;
        atHigh = (atHigh + 1) % (int) size;
    };
    put (from[0]);
    const double* oldest = high.data() + atHigh;
    double y = 0;
    for (size_t i = 0; i < size; ++i) y += filter[i] * oldest[i];
    for (int p = 1; p < factor; ++p) put (from[p]);
    return y / factor;
}

// Second look at the peaks between samples

void Trim::prepare (double r)
{
    rate = r;
    reach = (int) std::ceil (0.001 * rate);
    kernel.assign ((size_t) reach, 0);
    held.assign (2 * kernel.size(), 0);
    highest.prepare (2 * reach + 2);
    for (auto& l : line) l.assign ((size_t) latency() + 1, 0);
    taps = 0;
    reset();
}

void Trim::reset()
{
    for (auto& p : peaks) p.reset();
    for (auto& l : line) std::fill (l.begin(), l.end(), 0);
    std::fill (held.begin(), held.end(), 0);
    highest.reset();
    head = at = quiet = 0;
}

void Trim::set (double look, double top)
{
    ceiling = top;
    const int wanted = std::clamp ((int) std::ceil (look * rate / 1000 - 1e-6), std::max (4, (int) (0.0002 * rate)), reach - 1);
    if (wanted == std::exchange (taps, wanted)) return;
    Limiter::shape (kernel, taps, 1);
}

double Trim::tick (double* sound, int count, bool between)
{
    const int size = latency() + 1, hold = taps + 2, wait = reach - taps;
    double most = 0;
    for (int c = 0; c < count; ++c)
    {
        line[(size_t) c][(size_t) head] = sound[c];
        const double found = peaks[(size_t) c].next (sound[c]), exact = std::abs (line[(size_t) c][(size_t) ((head - Peaks::delay + size) % size)]);
        most = std::max (most, (between ? std::max (found, exact) : exact) / ceiling);
    }
    head = (head + 1) % size;
    const double away = highest.next (most > 1 ? 1 - 1 / most : 0, hold);
    quiet = away > 0 ? 0 : std::min (quiet + 1, (int) kernel.size());
    held[(size_t) at] = held[(size_t) at + kernel.size()] = away;
    at = (at + 1) % (int) kernel.size();
    double gain = 1;
    if (quiet < (int) kernel.size())
    {
        const double* x = held.data() + at + (int) kernel.size() - taps - wait;
        for (int i = 0; i < taps; ++i) gain -= x[i] * kernel[(size_t) i];
    }
    for (int c = 0; c < count; ++c) sound[c] = line[(size_t) c][(size_t) head] * gain;
    return gain;
}

// Works out the gain at a higher rate and applies it once to the original sound

void Chain::prepare (double rate)
{
    plain.prepare (rate);
    bands.prepare (rate);
    trim.prepare (rate);
    glide = 1 - std::exp (-1 / (0.02 * rate));
    top = 0;
    while (top < most && rate * (2 << top) <= fastest) ++top;
    for (size_t i = 0; i < (size_t) top; ++i)
    {
        auto& s = stages[i];
        s.factor = 2 << i;
        s.inner.prepare (rate * s.factor, s.factor);
        for (auto& r : s.sound) r.prepare (s.factor);
        for (auto& r : s.beside) r.prepare (s.factor);
        follow (s);
    }
    for (auto& l : line) l.assign ((size_t) longest() + 1, 0);
    set (settings, std::exchange (over, 0));
    reset();
}

void Chain::follow (Stage& s)
{
    const int late = s.inner.latency();
    s.pick = late % s.factor;
    s.latency = Resample::half + late / s.factor;
}

int Chain::latency (int doublings) const
{
    const int d = std::clamp (doublings, 0, top);
    if (banded) return latency();
    const int own = d == 0 ? plain.latency (settings.style) : Resample::half + stages[(size_t) d - 1].inner.latency (settings.style) / stages[(size_t) d - 1].factor;
    return own + latency() - main();
}

int Chain::longest() const
{
    int most = std::max (plain.longest(), bands.longest());
    for (int i = 0; i < top; ++i) most = std::max (most, Resample::half + stages[(size_t) i].inner.longest() / stages[(size_t) i].factor + 1);
    return most + trim.latency();
}

void Chain::reset()
{
    plain.reset();
    bands.reset();
    trim.reset();
    for (int i = 0; i < top; ++i)
    {
        auto& s = stages[(size_t) i];
        s.inner.reset();
        for (auto* all : { &s.sound, &s.beside })
            for (auto& r : *all) r.reset();
    }
    for (auto& l : line) std::fill (l.begin(), l.end(), 0);
    head = 0;
    level = target;
}

void Chain::set (const Settings& s, int doublings)
{
    const int was = latency();
    const bool before = std::exchange (settings, s).truePeak;
    target = std::pow (10, s.gain / 20);
    ceiling = std::pow (10, s.ceiling / 20);
    trim.set (s.look, ceiling);
    const int wanted = std::clamp (doublings, 0, top);
    const bool split = banded != (s.share > 0 || s.apart);
    banded = s.share > 0 || s.apart;
    const bool moved = wanted != std::exchange (over, wanted) || before != s.truePeak || split;
    auto inner = s;
    inner.drive = s.gain;
    inner.gain = 0;
    inner.unity = inner.removed = false;
    if (banded) bands.set (inner);
    else if (over == 0) plain.set (inner);
    else { stages[(size_t) over - 1].inner.set (inner); follow (stages[(size_t) over - 1]); }
    if (moved || latency() != was) reset();
}

double Chain::cut (int c)
{
    if (banded) return bands.cut (c);
    if (over == 0) return plain.cut (c);
    return stages[(size_t) over - 1].inner.cut (c);
}

double Chain::higher (const std::array<double, channels>& x, const double* const* key, int count, int n, std::array<double, channels>& gain)
{
    auto& s = stages[(size_t) over - 1];
    std::array<std::array<double, 1 << most>, channels> many, others;
    double* inner[channels];
    const double* keys[channels];
    for (int c = 0; c < count; ++c)
    {
        const auto k = (size_t) c;
        s.sound[k].up (x[k], many[k].data());
        if (key != nullptr) s.beside[k].up (key[c][n] * level, others[k].data());
        inner[c] = many[k].data();
        keys[c] = others[k].data();
    }
    double deepest = 0;
    s.inner.process (inner, key != nullptr ? keys : nullptr, count, s.factor, [&] (int i, double d)
    {
        deepest = std::max (deepest, d);
        if (i == s.pick) for (int c = 0; c < count; ++c) gain[(size_t) c] = s.inner.gain (c);
    });
    return deepest;
}

double Chain::tick (double* const* audio, const double* const* key, int count, int n)
{
    std::array<double, channels> x {}, y {}, gain { 1, 1 };
    level += (target - level) * glide;
    const int size = (int) line[0].size();
    for (int c = 0; c < count; ++c) line[(size_t) c][(size_t) head] = x[(size_t) c] = audio[c][n] * level;
    double most = 0;
    if (banded)
    {
        std::array<double, channels> beside {};
        if (key != nullptr) for (int c = 0; c < count; ++c) beside[(size_t) c] = key[c][n] * level;
        y = x;
        most = bands.tick (y, key != nullptr ? &beside : nullptr, count);
    }
    else if (over == 0)
    {
        y = x;
        std::array<double, channels> beside {};
        double* sound[channels];
        const double* keys[channels];
        for (int c = 0; c < count; ++c)
        {
            sound[c] = &y[(size_t) c];
            if (key != nullptr) beside[(size_t) c] = key[c][n] * level;
            keys[c] = &beside[(size_t) c];
        }
        plain.process (sound, key != nullptr ? keys : nullptr, count, 1, [&] (int, double d) { most = d; });
    }
    else
    {
        most = higher (x, key, count, n, gain);
        const auto then = (size_t) ((head - main() + size) % size);
        for (size_t c = 0; c < (size_t) count; ++c) y[c] = line[c][then] * gain[c];
    }
    if (settings.truePeak || banded) trim.tick (y.data(), count, settings.truePeak);
    const auto late = (size_t) ((head - latency() + size) % size);
    head = (head + 1) % size;
    for (int c = 0; c < count; ++c)
    {
        const double original = line[(size_t) c][late], kept = std::clamp (y[(size_t) c], -ceiling, ceiling);
        audio[c][n] = (settings.removed ? original - kept : kept) / (settings.unity ? level : 1);
    }
    return most;
}
}
