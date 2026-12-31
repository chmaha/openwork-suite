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

void Master::limit (Master* const* all, const Crew& crew, const Pointers* audio, const Readers* key, int samples, bool adds)
{
    Chain* chains[Crew::most];
    double* const* sound[Crew::most];
    const double* const* side[Crew::most];
    for (size_t g = 0; g < crew.size; ++g) { chains[g] = &all[g]->chain; sound[g] = audio[g].data(); side[g] = key != nullptr ? key[g].data() : nullptr; }
    bool rests = true;
    for (size_t g = 0; g < crew.size; ++g) rests = chains[g]->rests (sound[g], side[g], crew.channels[g], samples) && rests;
    if (rests)
    {
        for (size_t g = 0; g < crew.size; ++g) chains[g]->idle (samples);
        return;
    }
    for (int n = 0; n < samples; ++n)
    {
        double d[Crew::most];
        Chain::tick (chains, crew, sound, side, n, d);
        for (size_t g = 0; g < crew.size; ++g)
        {
            auto& down = all[g]->down[(size_t) n];
            down = adds ? down + d[g] : d[g];
            all[g]->deep[1] = std::max (all[g]->deep[1], d[g]);
        }
    }
}

void Master::act (Kind k, Master* const* all, const Crew& crew, const Pointers* audio, const Readers* key, int samples, int passed)
{
    const auto& settings = all[0]->settings;
    if (k == Kind::limiter)
    {
        if (settings.limit)
        {
            double side[Crew::most][channels][chunk];
            Readers from[Crew::most] {};
            for (size_t g = 0; g < crew.size && key != nullptr; ++g)
                for (int c = 0; c < crew.channels[g]; ++c)
                {
                    from[g][(size_t) c] = side[g][c];
                    for (int n = 0; n < samples; ++n) side[g][c][n] = all[g]->beside.at (c, all[g]->clock + n - passed);
                }
            limit (all, crew, audio, key != nullptr ? from : nullptr, samples, true);
        }
        else
            for (size_t g = 0; g < crew.size; ++g)
                for (size_t c = 0; c < (size_t) crew.channels[g]; ++c) for (int n = 0; n < samples; ++n) audio[g][c][n] *= all[g]->levels[(size_t) n];
        return;
    }
    if (! all[0]->runs (k)) return;
    const bool hears = settings.hear == (int) k;
    const auto each = [&] (auto&& what)
    {
        for (size_t g = 0; g < crew.size; ++g)
            for (int c = 0; c < crew.channels[g]; ++c)
                for (int n = 0; n < samples; ++n) what (*all[g], c, all[g]->clock + n, audio[g][(size_t) c][n]);
    };
    if (hears) each ([] (Master& one, int c, long long at, double x) { one.dry.at (c, at) = x; });
    double push = 1;
    if (k == Kind::compressor)
    {
        push = std::pow (10, settings.body.drive / 20);
        if (crew.size == 1)
        {
            auto& one = *all[0];
            const double* own[channels] { audio[0][0], audio[0][1] };
            one.body.process (audio[0].data(), own, crew.channels[0], samples, [&] (int n, const compressor::Compressor::Seen& s) { const double d = std::max (0.0, s.down); one.down[(size_t) n] += d; one.deep[0] = std::max (one.deep[0], d); });
        }
        else
        {
            compressor::Compressor* list[Crew::most];
            Readers own[Crew::most];
            for (size_t g = 0; g < crew.size; ++g)
            {
                list[g] = &all[g]->body;
                list[g]->play (crew.joins[g] ? Bond::Part::joins : Bond::Part::alone);
                own[g] = { audio[g][0], audio[g][1] };
            }
            compressor::Compressor::process ({ list, crew.size }, audio, own, crew.channels.data(), Bond { crew.all > 0 ? 0.5 + crew.all / 2 : crew.pairs / 2, crew.front, crew.centre }, samples, [&] (int n, const compressor::Compressor::Seen&)
            {
                for (size_t g = 0; g < crew.size; ++g)
                {
                    const double d = std::max (0.0, list[g]->fell());
                    all[g]->down[(size_t) n] += d;
                    all[g]->deep[0] = std::max (all[g]->deep[0], d);
                }
            });
        }
    }
    else if (k == Kind::high)
    {
        Highs* list[Crew::most];
        for (size_t g = 0; g < crew.size; ++g) list[g] = &all[g]->highs;
        for (int n = 0; n < samples; ++n)
        {
            double sound[Crew::most][channels] {};
            for (size_t g = 0; g < crew.size; ++g) for (size_t c = 0; c < (size_t) crew.channels[g]; ++c) sound[g][c] = audio[g][c][n];
            Highs::tick (list, crew, sound);
            for (size_t g = 0; g < crew.size; ++g)
            {
                for (size_t c = 0; c < (size_t) crew.channels[g]; ++c) audio[g][c][n] = sound[g][c];
                all[g]->deep[2] = std::max (all[g]->deep[2], list[g]->down());
            }
        }
    }
    else
    {
        push = std::pow (10, settings.clipDrive / 20);
        std::array<double, channels> gone {};
        for (size_t g = 0; g < crew.size; ++g)
            for (int n = 0; n < samples; ++n) all[g]->clipper.tick (audio[g].data(), crew.channels[g], n, gone);
    }
    if (hears) each ([&] (Master& one, int c, long long at, double x) { one.aside.at (c, at) = one.dry.at (c, at - one.late (k)) * push - x; });
}

void Master::begin (const double* const* audio, const double* const* key, int count, int samples)
{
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
}

// A speaker that is left alone only keeps in time and in level with the others

void Master::pass (double* const* audio, int count, int samples)
{
    begin (audio, nullptr, count, samples);
    const bool quiet = settings.removed || settings.hear >= 0;
    for (int c = 0; c < count; ++c)
        for (int n = 0; n < samples; ++n) audio[c][n] = quiet ? 0 : start.at (c, clock + n - whole) * (settings.unity ? 1 : levels[(size_t) n]);
    clock += samples;
}

void Master::work (Master* const* all, const Crew& crew, const Pointers* audio, const Readers* key, int samples)
{
    const auto& settings = all[0]->settings;
    for (size_t g = 0; g < crew.size; ++g) std::fill_n (all[g]->down.begin(), samples, 0.0);
    if (all[0]->simple) return limit (all, crew, audio, key, samples, false);
    for (size_t g = 0; g < crew.size; ++g) all[g]->begin (audio[g].data(), key != nullptr ? key[g].data() : nullptr, crew.channels[g], samples);
    int passed = 0, rest = 0;
    bool raised = false, louder = false;
    for (auto k : settings.order)
    {
        act (k, all, crew, audio, key, samples, passed);
        passed += all[0]->late (k);
        raised = raised || k == Kind::limiter;
        if (settings.hear == (int) k) { rest = all[0]->whole - passed; louder = raised; }
    }
    if (all[0]->guard)
        for (int n = 0; n < samples; ++n)
        {
            double pair[Crew::most][channels] {};
            for (size_t g = 0; g < crew.size; ++g)
            {
                for (size_t c = 0; c < (size_t) crew.channels[g]; ++c) pair[g][c] = audio[g][c][n];
                all[g]->last.measure (pair[g], crew.channels[g], settings.truePeak);
            }
            crew.share ([&] (size_t g) -> double& { return all[g]->last.most; });
            for (size_t g = 0; g < crew.size; ++g)
            {
                const double gain = all[g]->last.act (pair[g], crew.channels[g]);
                for (size_t c = 0; c < (size_t) crew.channels[g]; ++c) audio[g][c][n] = pair[g][c];
                if (gain >= 1) continue;
                const double d = -20 * std::log10 (std::max (1e-6, gain));
                all[g]->down[(size_t) n] += d;
                all[g]->deep[4] = std::max (all[g]->deep[4], d);
            }
        }
    for (size_t g = 0; g < crew.size; ++g) all[g]->finish (audio[g].data(), crew.channels[g], samples, rest, louder);
}

void Master::finish (double* const* audio, int count, int samples, int rest, bool louder)
{
    const bool listens = settings.hear >= 0 && settings.hear != (int) Kind::limiter && runs ((Kind) settings.hear);
    for (int n = 0; n < samples; ++n)
    {
        const double raise = levels[(size_t) n];
        for (int c = 0; c < count; ++c)
        {
            const double kept = std::clamp (audio[c][n], -ceiling, ceiling);
            double y = settings.removed ? start.at (c, clock + n - whole) * raise - kept : kept;
            if (listens) y = std::clamp (aside.at (c, clock + n - rest) * (louder ? 1 : raise), -ceiling, ceiling);
            audio[c][n] = y / (settings.unity ? raise : 1);
        }
    }
    clock += samples;
}
}
