#include "Stereo.h"

namespace openwork::stereo
{
static double gain (double db) { return db == 0 ? 1 : std::pow (10, db / 20); }

// One side later, by any part of a sample, without losing treble

void Late::prepare (double rate)
{
    size_t size = 64;
    while (size < (size_t) (rate * 0.021) + 80) size *= 2;
    line.assign (size, 0);
    mask = size - 1;
    step = 1 / (0.01 * rate);
    clear();
}

void Late::clear()
{
    std::fill (line.begin(), line.end(), 0.0);
    for (auto& t : taps) { t.x.fill (0); t.y.fill (0); }
    spot = 0;
}

void Late::set (Tap& t, double samples)
{
    t = {};
    t.samples = samples;
    if (samples == std::floor (samples)) { t.whole = (int) samples; return; }
    t.order = std::clamp ((int) std::lround (samples), 1, 4);
    t.whole = std::max (0, (int) std::lround (samples) - t.order);
    const double d = samples - t.whole;
    double choose = 1;
    for (int k = 0; k <= t.order; ++k)
    {
        double p = choose * (k % 2 ? -1 : 1);
        for (int n = 0; n <= t.order; ++n) p *= (d - t.order + n) / (d - t.order + k + n);
        t.a[(size_t) k] = p;
        choose = choose * (t.order - k) / (k + 1);
    }
}

void Late::want (double samples, bool now)
{
    wanted = samples;
    if (now) { set (taps[(size_t) active], samples); fade = 1; }
}

double Late::read (Tap& t)
{
    const double in = line[(spot - (size_t) t.whole) & mask];
    if (t.order == 0) return in;
    const auto n = (size_t) t.order;
    double y = t.a[n] * in;
    for (size_t k = 1; k <= n; ++k) y += t.a[n - k] * t.x[k - 1] - t.a[k] * t.y[k - 1];
    for (size_t k = n - 1; k > 0; --k) { t.x[k] = t.x[k - 1]; t.y[k] = t.y[k - 1]; }
    t.x[0] = in;
    t.y[0] = y;
    return y;
}

double Late::next (double x)
{
    spot = (spot + 1) & mask;
    line[spot] = x;
    if (fade >= 1 && taps[(size_t) active].samples != wanted)
    {
        active = 1 - active;
        auto& t = taps[(size_t) active];
        set (t, wanted);
        const size_t here = spot;
        for (size_t back = 64; back > 0; --back) { spot = (here - back) & mask; read (t); }
        spot = here;
        fade = 0;
    }
    const double y = read (taps[(size_t) active]);
    if (fade >= 1) return y;
    fade = std::min (1.0, fade + step);
    return y * fade + read (taps[(size_t) (1 - active)]) * (1 - fade);
}

void Stereo::prepare (double r)
{
    rate = r;
    smooth = 1 - std::exp (-1 / (0.005 * rate));
    blendStep = 1 / (0.03 * rate);
    for (auto& l : late) l.prepare (rate);
    shares.prepare (rate);
    velvet.prepare (rate);
    monitor::Paths longest;
    int length = 8192;
    while (length < rate * 0.17) length *= 2;
    for (auto& p : longest) p.assign ((size_t) length, 0);
    const Kernel k (longest);
    convolver.fit (k);
    second.fit (k);
    kernels = {};
    clear();
    want (s, true);
}

void Stereo::clear()
{
    for (auto& l : late) l.clear();
    convolver.clear();
    second.clear();
    shares.clear();
    velvet.clear();
}

std::shared_ptr<const Kernel> Stereo::take (std::shared_ptr<const Kernel> k, bool instant)
{
    active = 1 - active;
    std::swap (kernels[(size_t) active], k);
    blend = instant ? 1 : 0;
    return k;
}

void Stereo::want (const Settings& w, bool instant)
{
    if (w.shares && ! s.shares) shares.clear();
    s = w;
    const auto place = [] (double pan, double& a, double& b)
    {
        const double angle = (pan + 1) * 0.25 * std::numbers::pi;
        a = pan >= 1 ? 0 : std::cos (angle);
        b = pan <= -1 ? 0 : std::sin (angle);
    };
    double a, b;
    const double l = s.muteLeft ? 0 : gain (s.gainLeft) * (s.flipLeft ? -1 : 1), r = s.muteRight ? 0 : gain (s.gainRight) * (s.flipRight ? -1 : 1);
    place (s.panLeft, a, b);
    to[ll] = l * a; to[lr] = l * b;
    place (s.panRight, a, b);
    to[rl] = r * a; to[rr] = r * b;
    if (s.swap) { std::swap (to[ll], to[rl]); std::swap (to[lr], to[rr]); }
    const auto lean = [] (double p, double& x, double& y)
    {
        x = p > 0 ? std::cos (p * 0.5 * std::numbers::pi) : 1;
        y = p < 0 ? std::cos (p * 0.5 * std::numbers::pi) : 1;
    };
    const double m = s.muteMiddle ? 0 : gain (s.middle), side = s.muteSides ? 0 : gain (s.sides) * s.width;
    lean (s.middlePan, a, b);
    to[middleLeft] = m * a; to[middleRight] = m * b;
    lean (s.sidesBalance, a, b);
    to[sideLeft] = side * a; to[sideRight] = side * b;
    to[cosine] = std::cos (s.turn);
    to[sine] = std::sin (s.turn);
    to[out] = gain (s.output);
    to[monoOut] = s.hear == Hear::mono;
    to[sidesOut] = s.hear == Hear::sides;
    to[centre] = gain (s.centre);
    to[around] = gain (s.around);
    to[spread] = s.spread;
    const double samples = std::min (std::abs (s.delay), 20.0) * 0.001 * rate;
    late[0].want (s.delay < 0 ? samples : 0, instant);
    late[1].want (s.delay > 0 ? samples : 0, instant);
    if (instant) now = to;
}

double Stereo::shape (double side)
{
    const auto &a = kernels[(size_t) active], &b = kernels[(size_t) (1 - active)];
    static const Kernel none { monitor::Paths { std::vector<float> (1), std::vector<float> (1), std::vector<float> (1), std::vector<float> (1) } };
    auto &first = active == 0 ? convolver : second, &other = active == 0 ? second : convolver;
    const double x = first.next (side, 0, a ? *a : none)[0], y = other.next (side, 0, b ? *b : none)[0];
    const double fresh = a ? x : side;
    if (blend >= 1) return fresh;
    blend = std::min (1.0, blend + blendStep);
    return fresh * blend + (b ? y : side) * (1 - blend);
}

void Stereo::process (double* left, double* right, int count, float* middle, float* sides)
{
    for (int i = 0; i < count; ++i)
    {
        for (size_t g = 0; g < gains; ++g)
        {
            now[g] += (to[g] - now[g]) * smooth;
            if (std::abs (to[g] - now[g]) < 1e-9) now[g] = to[g];
        }
        const double x = left[i], y = right[i];
        double l = late[0].next (x * now[ll] + y * now[rl]), r = late[1].next (x * now[lr] + y * now[rr]);
        if (s.convert == Convert::fromMiddle) { const double m = l; l = m + r; r = m - r; }
        if (s.shares)
        {
            const Complex v = shares.next ({ l, r }, now[centre], now[around]);
            l = v.real();
            r = v.imag();
        }
        const double m = 0.5 * (l + r);
        velvet.push (m);
        const double side = shape (0.5 * (l - r) + (now[spread] > 0 ? now[spread] * velvet.read() : 0));
        l = m * now[middleLeft] + side * now[sideLeft];
        r = m * now[middleRight] - side * now[sideRight];
        const double tl = l * now[cosine] - r * now[sine], tr = l * now[sine] + r * now[cosine];
        l = tl * now[out];
        r = tr * now[out];
        if (middle != nullptr) { middle[i] = (float) (0.5 * (l + r)); sides[i] = (float) (0.5 * (l - r)); }
        if (s.convert == Convert::toMiddle) { const double a = 0.5 * (l + r); r = 0.5 * (l - r); l = a; }
        const double mono = 0.5 * (l + r), apart = 0.5 * (l - r), all = 1 - now[monoOut] - now[sidesOut];
        left[i] = l * all + mono * now[monoOut] + apart * now[sidesOut];
        right[i] = r * all + mono * now[monoOut] + apart * now[sidesOut];
    }
}
}
