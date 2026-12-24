#include "Stages.h"
#include <bit>
#include <tuple>

namespace openwork::limiter
{
void Master::prepare (double rate)
{
    body.prepare (rate);
    highs.prepare (rate);
    clipper.prepare (rate);
    chain.prepare (rate);
    last.prepare (rate);
    glide = 1 - std::exp (-1 / (0.02 * rate));
    const auto room = std::bit_ceil ((size_t) (chain.longest() + 0.05 * rate) + 1024);
    for (auto* r : { &start, &beside, &dry, &aside }) r->prepare (room);
    step = 1 / (0.005 * rate);
    apply (settings, doublings);
    reset();
}

void Master::reset()
{
    if (std::exchange (waiting, false)) apply (wanted, next);
    clear();
    fade = 1;
    silent = 0;
}

void Master::clear()
{
    body.reset();
    highs.reset();
    clipper.reset();
    chain.reset();
    last.reset();
    for (auto* r : { &start, &beside, &dry, &aside }) r->reset();
    deep.fill (0);
    clock = 0;
    level = target;
}

bool Master::runs (Kind k) const
{
    switch (k)
    {
        case Kind::compressor: return settings.body.on;
        case Kind::limiter: return settings.limit;
        case Kind::high: return settings.highs.on;
        default: return settings.clip;
    }
}

int Master::late (Kind k) const
{
    if (! runs (k)) return 0;
    switch (k)
    {
        case Kind::compressor: return body.latency();
        case Kind::limiter: return chain.latency();
        case Kind::high: return highs.latency();
        default: return clipper.latency();
    }
}

int Master::latency() const
{
    int sum = guard ? last.latency() : 0;
    for (auto k : settings.order) sum += late (k);
    return sum;
}

bool Master::alike (const Settings& a, int x, const Settings& b, int y)
{
    const auto shape = [] (const Settings& s, int d) { return std::tuple (s.order, s.limit, s.body.on, s.highs.on, s.clip, s.clip ? s.clipWhere : 0, s.limit && s.share <= 0 && ! s.apart ? d : 0, s.limit && (s.share > 0 || s.apart), s.limit && s.apart, s.truePeak, s.style.draw, s.style.draw == Style::Draw::none ? 0.0 : s.style.extra); };
    return shape (a, x) == shape (b, y);
}

void Master::set (const Settings& s, int d)
{
    if (! waiting && alike (s, d, settings, doublings)) return apply (s, d);
    wanted = s;
    next = d;
    waiting = true;
}

// A new chain needs a fresh start, so the sound dips to silence around it

void Master::soften (double* const* audio, int count, int samples)
{
    for (int n = 0; n < samples; ++n)
    {
        if (waiting) fade = std::max (0.0, fade - step);
        else if (silent > 0) --silent;
        else fade = std::min (1.0, fade + step);
        for (int c = 0; c < count; ++c) audio[c][n] *= fade;
    }
    if (! waiting || fade > 0) return;
    waiting = false;
    apply (wanted, next);
    clear();
    silent = whole;
}

void Master::apply (const Settings& s, int d)
{
    const bool pressed = settings.body.on;
    settings = s;
    doublings = d;
    target = std::pow (10, s.gain / 20);
    ceiling = std::pow (10, s.ceiling / 20);
    bool after = false;
    guard = ! s.limit;
    simple = s.limit && ! s.body.on && ! s.highs.on && ! s.clip;
    for (auto k : s.order)
    {
        if (k == Kind::clipper) clipper.set (s, after);
        if (after && runs (k)) guard = true;
        after = after || k == Kind::limiter;
    }
    auto inner = s;
    if (! simple) inner.removed = inner.unity = false;
    chain.set (inner, doublings);
    highs.set (s.highs);
    last.set (s.look, ceiling);
    if (s.body.on || pressed)
    {
        compressor::Settings c;
        c.style = s.body.way == 0 ? compressor::Style { .still = 6 } : s.body.way == 1 ? compressor::Style { .average = 10, .knee = 12, .share = 0.7, .slow = 5, .charge = 2, .poles = 2, .still = 12, .least = 60 } : compressor::Style { .knee = 6, .lift = 0.5, .still = 6, .split = true };
        c.style.lift = 0;
        c.threshold = s.body.threshold;
        c.widthThreshold = s.body.threshold;
        c.ratio = s.body.ratio;
        c.attack = s.body.attack;
        c.release = s.body.release;
        c.input = s.body.drive;
        c.mix = s.body.mix;
        if (s.body.apart) c.target = compressor::Target::apart;
        body.set (c);
    }
    whole = latency();
}

void Master::act (Kind k, double* const* audio, const double* const* key, int count, int samples, int passed)
{
    if (k == Kind::limiter)
    {
        double side[channels][chunk];
        const double* from[channels] { side[0], side[1] };
        if (key != nullptr)
            for (int c = 0; c < count; ++c)
                for (int n = 0; n < samples; ++n) side[c][n] = beside.at (c, clock + n - passed);
        if (settings.limit) chain.process (audio, key != nullptr ? from : nullptr, count, samples, [&] (int n, double d) { down[(size_t) n] += d; deep[1] = std::max (deep[1], d); });
        else for (int c = 0; c < count; ++c) for (int n = 0; n < samples; ++n) audio[c][n] *= levels[(size_t) n];
        return;
    }
    if (! runs (k)) return;
    const bool hears = settings.hear == (int) k;
    if (hears)
        for (int c = 0; c < count; ++c)
            for (int n = 0; n < samples; ++n) dry.at (c, clock + n) = audio[c][n];
    double push = 1;
    if (k == Kind::compressor)
    {
        push = std::pow (10, settings.body.drive / 20);
        const double* own[channels] { audio[0], count > 1 ? audio[1] : nullptr };
        body.process (audio, own, count, samples, [&] (int n, const compressor::Compressor::Seen& s) { const double d = std::max (0.0, s.down); down[(size_t) n] += d; deep[0] = std::max (deep[0], d); });
    }
    else if (k == Kind::high)
        for (int n = 0; n < samples; ++n)
        {
            double pair[channels] { audio[0][n], count > 1 ? audio[1][n] : 0 };
            highs.tick (pair, count);
            for (int c = 0; c < count; ++c) audio[c][n] = pair[c];
            deep[2] = std::max (deep[2], highs.down());
        }
    else
    {
        push = std::pow (10, settings.clipDrive / 20);
        std::array<double, channels> gone {};
        for (int n = 0; n < samples; ++n) clipper.tick (audio, count, n, gone);
    }
    if (hears)
        for (int c = 0; c < count; ++c)
            for (int n = 0; n < samples; ++n) aside.at (c, clock + n) = dry.at (c, clock + n - late (k)) * push - audio[c][n];
}

void Master::work (double* const* audio, const double* const* key, int count, int samples)
{
    std::fill_n (down.begin(), samples, 0.0);
    if (simple)
    {
        chain.process (audio, key, count, samples, [&] (int n, double d) { down[(size_t) n] = d; deep[1] = std::max (deep[1], d); });
        return;
    }
    for (int n = 0; n < samples; ++n)
    {
        level += (target - level) * glide;
        levels[(size_t) n] = level;
        for (int c = 0; c < count; ++c)
        {
            start.at (c, clock + n) = audio[c][n];
            beside.at (c, clock + n) = key != nullptr ? key[c][n] : 0;
        }
    }
    int passed = 0, rest = 0;
    bool raised = false, louder = false;
    for (auto k : settings.order)
    {
        act (k, audio, key, count, samples, passed);
        passed += late (k);
        raised = raised || k == Kind::limiter;
        if (settings.hear == (int) k) { rest = whole - passed; louder = raised; }
    }
    const bool listens = settings.hear >= 0 && settings.hear != (int) Kind::limiter && runs ((Kind) settings.hear);
    for (int n = 0; n < samples; ++n)
    {
        double pair[channels] { audio[0][n], count > 1 ? audio[1][n] : 0 };
        if (guard)
        {
            const double g = last.tick (pair, count, settings.truePeak);
            if (g < 1)
            {
                const double d = -20 * std::log10 (std::max (1e-6, g));
                down[(size_t) n] += d;
                deep[4] = std::max (deep[4], d);
            }
        }
        const double raise = levels[(size_t) n];
        for (int c = 0; c < count; ++c)
        {
            const double kept = std::clamp (pair[c], -ceiling, ceiling);
            double y = settings.removed ? start.at (c, clock + n - whole) * raise - kept : kept;
            if (listens) y = std::clamp (aside.at (c, clock + n - rest) * (louder ? 1 : raise), -ceiling, ceiling);
            audio[c][n] = y / (settings.unity ? raise : 1);
        }
    }
    clock += samples;
}
}
