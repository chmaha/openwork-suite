#include "Bands.h"

namespace openwork::limiter
{
static double bessel (double x)
{
    double sum = 1, term = 1;
    for (int k = 1; k < 30; ++k) { term *= x * x / (4.0 * k * k); sum += term; }
    return sum;
}

static double sinc (double x) { return std::abs (x) < 1e-12 ? 1 : std::sin (std::numbers::pi * x) / (std::numbers::pi * x); }

// Low pass with even delay: a short filter with spaced taps, then one that removes its repeats

void LowPass::prepare (int d)
{
    delay = d;
    most = std::max (1, delay / 51);
    smooth.assign ((size_t) (4 * most + 1), 0);
    line.assign (2 * (size_t) (2 * delay + 2), 0);
    inner.assign (line.size(), 0);
    reset();
}

void LowPass::reset()
{
    std::fill (line.begin(), line.end(), 0);
    std::fill (inner.begin(), inner.end(), 0);
    at = 0;
}

void LowPass::set (double hertz, double rate)
{
    constexpr double beta = 7.5;
    apart = std::clamp ((int) (rate / (16 * hertz)), 1, most);
    reach = apart == 1 ? 0 : 4 * apart;
    wait = delay - half * apart - reach;
    const double middle = 2 * hertz * apart / rate, scale = 1 / bessel (beta);
    double sum = 0;
    for (int i = 0; i <= half; ++i)
    {
        const double w = (double) i / (half + 1);
        model[(size_t) i] = sinc (middle * i) * bessel (beta * std::sqrt (1 - w * w)) * scale;
        sum += (i == 0 ? 1 : 2) * model[(size_t) i];
    }
    for (auto& v : model) v /= sum;
    sum = 0;
    for (int i = 0; i <= reach; ++i)
    {
        const double w = (double) i / (reach + 1);
        smooth[(size_t) i] = sinc ((double) i / apart) * bessel (beta * std::sqrt (1 - w * w)) * scale;
        sum += (i == 0 ? 1 : 2) * smooth[(size_t) i];
    }
    for (int i = 0; i <= reach; ++i) smooth[(size_t) i] /= sum;
}

double LowPass::next (double x)
{
    const int size = (int) line.size() / 2;
    line[(size_t) at] = line[(size_t) (at + size)] = x;
    const double* a = line.data() + at + size - wait - half * apart;
    double y = model[0] * a[0];
    for (int i = 1, k = apart; i <= half; ++i, k += apart) y += model[(size_t) i] * (a[k] + a[-k]);
    inner[(size_t) at] = inner[(size_t) (at + size)] = y;
    const double* b = inner.data() + at + size - reach;
    at = at + 1 == size ? 0 : at + 1;
    double z = smooth[0] * b[0];
    for (int i = 1; i <= reach; ++i) z += smooth[(size_t) i] * (b[i] + b[-i]);
    return z;
}

// Bands

void Bands::prepare (double r)
{
    rate = r;
    delay = (int) std::round (1024 * rate / 48000);
    look = std::max (8, (int) (0.0015 * rate));
    repeat = std::max (1, (int) (0.014 * rate));
    glide = 1 - std::exp (-1 / (0.05 * rate));
    release = 1 - std::exp (-1 / (0.06 * rate));
    for (size_t c = 0; c < channels; ++c)
    {
        for (auto& f : filters[c]) f.prepare (delay);
        line[c].assign ((size_t) delay + 1, 0);
        for (auto& p : parts[c]) p.assign ((size_t) (2 * look) + 1, 0);
    }
    for (auto& b : band)
    {
        b.highest.prepare (2 * look + 1);
        b.recent.prepare (repeat);
        b.earlier.assign ((size_t) repeat, 0);
        for (auto& s : b.smooth) s.prepare (look + 1);
    }
    edges = {};
    reset();
}

void Bands::reset()
{
    for (size_t c = 0; c < channels; ++c)
    {
        for (auto& f : filters[c]) f.reset();
        std::fill (line[c].begin(), line[c].end(), 0);
        for (auto& p : parts[c]) std::fill (p.begin(), p.end(), 0);
    }
    for (auto& b : band)
    {
        b.highest.reset();
        b.recent.reset();
        std::fill (b.earlier.begin(), b.earlier.end(), 0);
        for (auto& s : b.smooth) s.reset (look, 1);
        b.fall = 0;
    }
    lowest.fill (1);
    head = spot = turn = 0;
    share = wanted;
}

void Bands::set (const Settings& s)
{
    wanted = std::clamp (s.share, 0.0, 1.0);
    top = std::pow (10, s.ceiling / 20);
    steady = s.steady;
    solo = s.solo;
    double least = 60;
    for (size_t i = 0; i < edges.size(); ++i)
    {
        const double hz = std::clamp (s.edges[i], least, 0.42 * rate);
        least = hz * 1.25;
        if (std::exchange (edges[i], hz) == hz) continue;
        for (auto& f : filters) f[i].set (hz, rate);
    }
}

double Bands::tick (std::array<double, channels>& x, int used)
{
    const int size = delay + 1, late = 2 * look, room = late + 1;
    share += (wanted - share) * glide;
    std::array<double, count> need {};
    for (int c = 0; c < used; ++c)
    {
        const auto k = (size_t) c;
        line[k][(size_t) head] = x[k];
        const double whole = line[k][(size_t) ((head + 1) % size)];
        double below = 0, power = 0;
        std::array<double, count> part {};
        const double side = whole < 0 ? -1 : 1;
        for (size_t b = 0; b < count; ++b)
        {
            const double low = b + 1 < count ? filters[k][b].next (x[k]) : whole, v = low - below;
            below = low;
            parts[k][b][(size_t) spot] = v;
            part[b] = std::max (0.0, v * side);
            power += part[b] * part[b];
        }
        const double over = (std::abs (whole) - top) * share;
        if (over <= 0 || power <= 0) continue;
        for (size_t b = 0; b < count; ++b) need[b] = std::max (need[b], std::min ({ 0.95, 1.1 * over / std::abs (whole), over * part[b] / power }));
    }
    std::array<double, count> gain;
    double least = 1;
    for (size_t i = 0; i < count; ++i)
    {
        auto& b = band[i];
        double held = b.highest.next (need[i], late + 1);
        const double now = b.recent.next (need[i], repeat), before = std::exchange (b.earlier[(size_t) turn], now);
        if (steady) held = std::max (held, std::min (now, before));
        b.fall = held > b.fall ? held : b.fall + (held - b.fall) * release;
        double g = 1 - b.fall;
        for (auto& s : b.smooth) g = s.next (g);
        gain[i] = g;
        least = std::min (least, g);
        lowest[i] = std::min (lowest[i], g);
    }
    head = (head + 1) % size;
    spot = (spot + 1) % room;
    turn = (turn + 1) % repeat;
    for (int c = 0; c < used; ++c)
    {
        double y = 0;
        for (size_t b = 0; b < count; ++b)
            if (solo < 0 || solo == (int) b) y += parts[(size_t) c][b][(size_t) spot] * gain[b];
        x[(size_t) c] = y;
    }
    return least < 1 ? -20 * std::log10 (least) : 0;
}

// Bands first, the limiter for the whole sound last

void Master::prepare (double rate)
{
    bands.prepare (rate);
    chain.prepare (rate);
    glide = 1 - std::exp (-1 / (0.02 * rate));
    const auto room = (size_t) (bands.latency() + chain.latency() + (int) (0.05 * rate));
    for (auto& l : line) l.assign (room, 0);
    ahead.assign (room, 0);
    for (auto& l : beside) l.assign ((size_t) bands.latency() + 1, 0);
    set (settings, 0);
    reset();
}

void Master::reset()
{
    bands.reset();
    chain.reset();
    for (auto* all : { &line, &beside })
        for (auto& l : *all) std::fill (l.begin(), l.end(), 0);
    std::fill (ahead.begin(), ahead.end(), 0);
    deepest = {};
    head = 0;
    level = target;
}

void Master::set (const Settings& s, int doublings)
{
    settings = s;
    target = std::pow (10, s.gain / 20);
    const bool moved = std::exchange (on, s.share > 0 || s.solo >= 0) != on;
    if (on)
    {
        bands.set (s);
        auto last = s;
        last.gain = 0;
        last.unity = last.removed = false;
        chain.set (last, doublings);
    }
    else chain.set (s, doublings);
    if (moved) reset();
}

double Master::tick (double* const* audio, const double* const* key, int count, int n)
{
    std::array<double, channels> x {}, k {};
    double* out[channels];
    const double* in[channels];
    const int size = (int) line[0].size(), room = (int) beside[0].size();
    level += (target - level) * glide;
    for (int c = 0; c < count; ++c)
    {
        const auto i = (size_t) c;
        x[i] = audio[c][n] * level;
        line[i][(size_t) (head % size)] = x[i];
        beside[i][(size_t) (head % room)] = key != nullptr ? key[c][n] * level : 0;
        k[i] = beside[i][(size_t) ((head + 1) % room)];
        out[c] = &x[i];
        in[c] = &k[i];
    }
    ahead[(size_t) (head % size)] = bands.tick (x, count);
    const int soon = head - chain.latency();
    const double first = ahead[(size_t) ((soon % size + size) % size)];
    double last = 0;
    chain.process (out, key != nullptr ? in : nullptr, count, 1, [&] (int, double d) { last = d; });
    together = std::max (together, last);
    const int then = head - latency();
    for (int c = 0; c < count; ++c)
    {
        const auto i = (size_t) c;
        deepest[i] = std::max (deepest[i], first);
        const double before = line[i][(size_t) ((then % size + size) % size)];
        audio[c][n] = (settings.removed ? before - x[i] : x[i]) / (settings.unity ? level : 1);
    }
    if (++head >= size * room) head -= size * room;
    return first + last;
}
}
