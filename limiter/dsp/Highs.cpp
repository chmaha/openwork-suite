#include "Highs.h"

namespace openwork::limiter
{
void Highs::prepare (double r)
{
    rate = r;
    reach = (int) std::ceil (0.001 * rate);
    pace = 1 - std::exp (-1 / (0.01 * rate));
    kernel.assign ((size_t) reach, 0);
    Limiter::shape (kernel, reach, 1);
    for (auto& s : sides)
    {
        s.line.assign ((size_t) reach + 2, 0);
        s.held.assign (2 * kernel.size(), 0);
        s.highest.prepare (reach + 2);
    }
    set (settings);
    reset();
}

void Highs::reset()
{
    for (auto& s : sides)
    {
        for (auto* v : { &s.line, &s.held }) std::fill (v->begin(), v->end(), 0);
        s.highest.reset();
        s.state = s.all = s.top = s.away = 0;
    }
    mix = settings.mix;
    head = at = 0;
    deepest = 0;
}

void Highs::set (const Settings::Highs& s)
{
    settings = s;
    const double edge = 2 * std::numbers::pi * std::clamp (s.hertz, 200.0, 0.45 * rate) / rate;
    pole = std::exp (-edge);
    steep = std::numbers::pi / edge;
    upper = steep / std::hypot (1, steep) * (1 + pole) / 2;
    threshold = std::pow (10, s.threshold / 20);
}

double Highs::wanted (const Side& s, double peak) const
{
    if (settings.relative)
    {
        if (s.all < 1e-12 || s.top <= 0) return 0;
        const double share = 10 * std::log10 (s.top / s.all);
        return 1 - std::pow (10, -settings.range * std::clamp ((share + 12) / 12, 0.0, 1.0) / 20);
    }
    if (peak <= threshold * 0.7) return 0;
    const double over = 20 * std::log10 (peak / threshold);
    return over <= -3 ? 0 : 1 - std::pow (10, -(over < 3 ? (over + 3) * (over + 3) / 12 : over) / 20);
}

void Highs::tick (Highs* const* all, const Crew& crew, double (*sound)[channels])
{
    for (size_t g = 0; g < crew.size; ++g) all[g]->measure (sound[g], crew.channels[g]);
    for (size_t g = 0; g < crew.size; ++g)
        if (auto& a = all[g]->away; crew.channels[g] == 2 && ! all[g]->turned)
        {
            const double top = std::max (a[0], a[1]);
            for (double& v : a) v += crew.pairs * (top - v);
        }
    if (crew.ties())
        for (size_t c = 0; c < channels; ++c)
        {
            auto some = crew;
            for (size_t g = 0; g < crew.size; ++g) some.joins[g] = crew.joins[g] && c < (size_t) crew.channels[g];
            if (c > 0) some.centre = -1;
            some.share ([&] (size_t g) -> double& { return all[g]->away[c]; });
            if (c > 0 && crew.centre >= 0 && ! all[0]->turned && crew.front >= 0)
            {
                auto& a = all[(size_t) crew.front]->away;
                a[1] += crew.pairs * (std::max (a[0], a[1]) - a[1]);
            }
        }
    for (size_t g = 0; g < crew.size; ++g) all[g]->act (sound[g], crew.channels[g]);
}

void Highs::measure (double* sound, int count)
{
    turned = settings.apart && count == 2;
    if (turned)
    {
        const double l = sound[0], r = sound[1];
        sound[0] = (l + r) / 2;
        sound[1] = (l - r) / 2;
    }
    mix += (settings.mix - mix) * pace;
    away = {};
    for (int c = 0; c < count; ++c)
    {
        auto& s = sides[(size_t) c];
        const double before = s.state;
        s.state = sound[c] + pole * before;
        s.line[(size_t) head] = s.state;
        const double high = upper * (s.state - before);
        s.all += (sound[c] * sound[c] - s.all) * pace;
        s.top += (high * high - s.top) * pace;
        away[(size_t) c] = wanted (s, std::abs (high));
    }
}

void Highs::act (double* sound, int count)
{
    const int size = reach + 2, now = (head + 2) % size, earlier = (head + 1) % size;
    head = earlier;
    deepest = 0;
    for (int c = 0; c < count; ++c)
    {
        auto& s = sides[(size_t) c];
        s.held[(size_t) at] = s.held[(size_t) at + kernel.size()] = s.highest.next (away[(size_t) c], reach + 1);
    }
    at = at + 1 == reach ? 0 : at + 1;
    for (int c = 0; c < count; ++c)
    {
        auto& s = sides[(size_t) c];
        const double* x = s.held.data() + at;
        double sum = 0;
        for (int i = 0; i < reach; ++i) sum += x[i] * kernel[(size_t) i];
        deepest = std::max (deepest, sum * mix);
        const double kept = (1 - sum * mix) * steep, nyquist = std::sqrt ((1 + kept * kept) / (1 + steep * steep)) * (1 + pole);
        sound[c] = ((1 - pole + nyquist) * s.line[(size_t) now] + (1 - pole - nyquist) * s.line[(size_t) earlier]) / 2;
    }
    deepest = deepest > 1e-6 ? -20 * std::log10 (std::max (1e-6, 1 - deepest)) : 0;
    if (turned)
    {
        const double m = sound[0], s = sound[1];
        sound[0] = m + s;
        sound[1] = m - s;
    }
}
}
