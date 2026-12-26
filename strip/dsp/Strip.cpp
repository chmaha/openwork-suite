#include "Strip.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace openwork::strip
{
compressor::Settings compressing (const Settings& s)
{
    const auto& from = s.comp;
    compressor::Settings c;
    c.style = {};
    c.style.still = 6;
    if (from.way == Way::average) c.style.average = 10;
    if (from.way == Way::loop) c.style.loop = true;
    c.threshold = from.threshold;
    c.ratio = from.ratio;
    c.knee = from.knee;
    c.attack = from.attack;
    c.release = from.release;
    c.autoAttack = c.autoRelease = from.automatic;
    c.mix = from.mix;
    c.makeup = from.makeup;
    c.bands[0] = { .on = from.low > 20.5, .shape = eq::Shape::lowCut, .order = 2, .frequency = from.low };
    return c;
}

void Strip::prepare (double rate)
{
    for (auto& g : gate) g.prepare (rate);
    console.prepare (rate);
    last.prepare (rate);
    eq.prepare (rate);
    vintage.prepare (rate);
    comp.prepare (rate);
    step = 1 / (0.005 * rate);
    turn = 1 / (0.04 * rate);
    pace = 1 - std::exp (-1 / (0.01 * rate));
    ready = true;
    reset();
}

void Strip::reset()
{
    playing = false;
    circuits.share = stages.share = 1;
    apply (wanted);
    for (int m = 0; m < modules; ++m)
    {
        clear ((Module) m);
        wet[(size_t) m] = now.on[(size_t) m] ? 1 : 0;
    }
    line = final = {};
    last.reset();
    deep = {};
    width = now.width;
}

void Strip::clear (Module m)
{
    switch (m)
    {
        case Module::gate: for (auto& g : gate) g.reset(); break;
        case Module::console: console.reset(); break;
        case Module::eq: eq.reset(); vintage.reset(); break;
        case Module::comp: comp.reset(); break;
    }
}

void Strip::set (const Settings& asked)
{
    auto s = asked;
    if (s.console.channel > 0) s.eq.channel = s.console.channel = (s.console.channel - 1 + place) % strip::channels + 1;
    if (role == Bond::Part::idle)
    {
        s.on = {};
        s.finish.stage = Stage::clean;
        s.width = 1;
    }
    wanted = s;
    if (ready) apply (s);
}

// The transformer sits after the circuit, so Drive reaches it too

static Console::Settings sound (Console::Settings c)
{
    c.load = c.drive + 18 * c.iron * (2 - c.iron);
    c.body = 0.3;
    return c;
}

void Strip::apply (const Settings& s)
{
    const auto was = now;
    now = s;
    for (auto& g : gate) g.set (s.gate);
    if (circuits.busy()) now.console.circuit = was.console.circuit;
    if (stages.busy()) now.finish.stage = was.finish.stage;
    const int rest = 2 * (int) (1 / turn);
    if (playing && wet[(size_t) Module::console] > 0 && now.console.circuit != was.console.circuit) circuits.begin (console, rest);
    if (playing && now.finish.stage != was.finish.stage)
    {
        stages.begin (last, rest);
        before = was.finish.stage;
    }
    console.set (sound (now.console));
    last.set (Console::finish (now.finish.stage, now.finish.push));
    const bool alike = s.eq.channel <= 0;
    const auto left = curves (s.eq, 0), right = curves (s.eq, 1);
    for (int i = 0; i < bands; ++i)
    {
        auto a = left[(size_t) i], b = right[(size_t) i];
        a.place = alike ? eq::Place::stereo : eq::Place::left;
        b.place = eq::Place::right;
        b.on = b.on && ! alike;
        eq.setBand (i, a);
        eq.setBand (i + bands, b);
    }
    vintage.set ({ s.eq.vintage && s.eq.lowOn, s.eq.vintage && s.eq.highOn, s.eq.low, s.eq.high, peakQ (s.eq) });
    comp.set (compressing (s));
}

void Strip::late (Line& line, int& head, double* const* audio, int channels, int count)
{
    const int by = console.latency();
    for (int n = 0; n < count; ++n, ++head)
        for (int c = 0; c < channels; ++c)
        {
            auto& l = line[(size_t) c];
            l[(size_t) (head & 7)] = audio[c][n];
            audio[c][n] = l[(size_t) ((head - by) & 7)];
        }
}

void Strip::seat (int pair)
{
    place = pair;
    console.grain (1 + 0x9e3779b9u * (std::uint32_t) pair);
}

bool Strip::enter (Module m, double* const* audio, int channels, int count)
{
    change.fill (0);
    const double share = wet[(size_t) m];
    if (share == 0 && ! now.on[(size_t) m])
    {
        if (m == Module::console) late (line, head, audio, channels, count);
        return false;
    }
    if (share == 0) clear (m);
    for (int c = 0; c < channels; ++c) std::copy_n (audio[c], count, kept[(size_t) c].data());
    double* dry[] { kept[0].data(), kept[1].data() };
    if (m == Module::console) late (line, head, dry, channels, count);
    return true;
}

void Strip::act (Module m, double* const* audio, const double* const* beside, int channels, int count)
{
    switch (m)
    {
        case Module::gate:
        {
            const double* const* key = now.gateBeside ? beside : audio;
            for (int n = 0; n < count; ++n)
            {
                double loudest = 0;
                for (int c = 0; c < channels; ++c) loudest = std::max (loudest, std::abs (key[c][n]));
                const double v = gate[0].next (loudest), g = Expander::gain (v);
                for (int c = 0; c < channels; ++c) audio[c][n] *= g;
                take (m, n, v);
            }
            break;
        }
        case Module::console: colour (audio, channels, count); break;
        case Module::eq:
            if (channels == 1) std::copy_n (audio[0], count, single.data());
            if (! vintage.rests()) vintage.process (audio, channels, count);
            eq.process (audio[0], channels > 1 ? audio[1] : single.data(), count);
            break;
        case Module::comp:
            comp.process (audio, now.compBeside ? beside : audio, channels, count, [&] (int n, const auto& seen) { take (m, n, seen.down); });
            break;
    }
}

void Strip::colour (double* const* audio, int channels, int count)
{
    if (! circuits.busy()) return console.process (audio, channels, count);
    blend (circuits, audio, channels, count, [&] (double* const* a) { circuits.old.process (a, channels, count); }, [&] (double* const* a) { console.process (a, channels, count); });
}

void Strip::finish (Console& c, Stage stage, double* const* audio, int channels, int count)
{
    if (stage == Stage::clean) late (final, tail, audio, channels, count);
    else c.process (audio, channels, count);
}

template <typename Old, typename New> void Strip::blend (Swap& swap, double* const* audio, int channels, int count, Old&& old, New&& fresh)
{
    double* aside[] { other[0].data(), other[1].data() };
    for (int c = 0; c < channels; ++c) std::copy_n (audio[c], count, aside[c]);
    old (aside);
    fresh (audio);
    for (int n = 0; n < count; ++n)
    {
        const double share = swap.next (turn);
        for (int c = 0; c < channels; ++c) audio[c][n] = aside[c][n] + share * (audio[c][n] - aside[c][n]);
    }
    if (! swap.busy()) apply (wanted);
}

void Strip::leave (Module m, double* const* audio, int channels, int count)
{
    auto& share = wet[(size_t) m];
    const bool wants = now.on[(size_t) m];
    if (share == 1 && wants) return;
    for (int n = 0; n < count; ++n)
    {
        share = std::clamp (share + (wants ? step : -step), 0.0, 1.0);
        for (int c = 0; c < channels; ++c) audio[c][n] = kept[(size_t) c][(size_t) n] + share * (audio[c][n] - kept[(size_t) c][(size_t) n]);
        change[(size_t) n] *= share;
    }
}

void Strip::close (double* const* sound, int channels, int count)
{
    for (int n = 0; n < count; ++n)
    {
        width += pace * (now.width - width);
        if (channels > 1 && width != 1)
        {
            const double middle = (sound[0][n] + sound[1][n]) / 2, side = (sound[0][n] - sound[1][n]) / 2 * width;
            sound[0][n] = middle + side;
            sound[1][n] = middle - side;
        }
    }
    if (! stages.busy()) finish (last, now.finish.stage, sound, channels, count);
    else blend (stages, sound, channels, count, [&] (double* const* a) { finish (stages.old, before, a, channels, count); }, [&] (double* const* a) { finish (last, now.finish.stage, a, channels, count); });
}

void Strip::process (double* const* audio, const double* const* beside, int channels, int count, double* down)
{
    const Pointers sound { audio[0], channels > 1 ? audio[1] : nullptr };
    const Readers key { beside[0], channels > 1 ? beside[1] : nullptr };
    process ({ this, 1 }, &sound, &key, &channels, {}, count, down);
}

void Strip::process (std::span<Strip> all, const Pointers* audio, const Readers* beside, const int* counts, const Bond& bond, int count, double* down)
{
    const size_t size = all.size();
    for (auto& s : all) s.playing = true;
    std::array<Pointers, most> sound {};
    std::array<Readers, most> key {}, heard {};
    std::array<compressor::Compressor*, most> comps {};
    std::array<bool, most> busy {};
    for (int at = 0; at < count; at += chunk)
    {
        const int part = std::min (chunk, count - at);
        for (size_t g = 0; g < size; ++g)
        {
            for (size_t c = 0; c < (size_t) counts[g]; ++c) { sound[g][c] = audio[g][c] + at; key[g][c] = beside[g][c] + at; }
            all[g].total.fill (0);
        }
        const auto order = all[0].now.order;
        for (auto m : order)
        {
            bool any = false;
            for (size_t g = 0; g < size; ++g) any = (busy[g] = all[g].enter (m, sound[g].data(), counts[g], part)) || any;
            if (! any) continue;
            if (size > 1 && m == Module::gate) gates (all, busy.data(), sound.data(), key.data(), counts, bond, part);
            else if (size > 1 && m == Module::comp)
            {
                for (size_t g = 0; g < size; ++g)
                {
                    auto& one = all[g];
                    comps[g] = &one.comp;
                    one.comp.play (! busy[g] ? Bond::Part::idle : one.role == Bond::Part::idle ? Bond::Part::alone : one.role);
                    heard[g] = one.now.compBeside ? key[g] : Readers { sound[g][0], sound[g][1] };
                }
                compressor::Compressor::process ({ comps.data(), size }, sound.data(), heard.data(), counts, bond, part, [&] (int n, const auto&)
                {
                    for (size_t g = 0; g < size; ++g) if (busy[g]) all[g].take (m, n, all[g].comp.fell());
                });
            }
            else for (size_t g = 0; g < size; ++g) if (busy[g]) all[g].act (m, sound[g].data(), key[g].data(), counts[g], part);
            for (size_t g = 0; g < size; ++g)
            {
                if (! busy[g]) continue;
                all[g].leave (m, sound[g].data(), counts[g], part);
                for (size_t n = 0; n < (size_t) part; ++n) all[g].total[n] += all[g].change[n];
            }
        }
        std::copy_n (all[0].total.data(), part, down + at);
        for (size_t g = 0; g < size; ++g)
        {
            for (int n = 0; n < part && g > 0; ++n) down[at + n] = std::max (down[at + n], all[g].total[(size_t) n]);
            all[g].lately = all[g].total[(size_t) part - 1];
            all[g].close (sound[g].data(), counts[g], part);
        }
    }
}

void Strip::gates (std::span<Strip> all, const bool* busy, const Pointers* audio, const Readers* beside, const int* counts, const Bond& bond, int count)
{
    std::array<std::array<double, 2>, most> level {};
    for (int n = 0; n < count; ++n)
    {
        for (size_t g = 0; g < all.size(); ++g)
        {
            if (! busy[g]) continue;
            auto& l = level[g];
            for (size_t c = 0; c < (size_t) counts[g]; ++c) l[c] = all[g].gate[c].sense (std::abs (all[g].now.gateBeside ? beside[g][c][n] : audio[g][c][n]));
            const double top = std::max (l[0], l[1]);
            if (counts[g] > 1) for (auto& v : l) v += bond.pairs() * (top - v);
        }
        for (int ring = 0; ring < 2; ++ring)
        {
            const double share = bond.amount (ring);
            if (share <= 0) continue;
            const auto each = [&] (auto&& what)
            {
                for (size_t g = 0; g < all.size(); ++g)
                    if (busy[g] && bond.member (ring, g, all[g].role == Bond::Part::joins))
                        for (size_t c = 0; c < (size_t) counts[g]; ++c) what (level[g][c]);
            };
            double top = -1000;
            each ([&] (double& v) { top = std::max (top, v); });
            each ([&] (double& v) { v += share * (top - v); });
        }
        for (size_t g = 0; g < all.size(); ++g)
        {
            if (! busy[g]) continue;
            double most = 0;
            for (size_t c = 0; c < (size_t) counts[g]; ++c)
            {
                const double v = all[g].gate[c].act (level[g][c]);
                audio[g][c][n] *= Expander::gain (v);
                most = std::max (most, v);
            }
            all[g].take (Module::gate, n, most);
        }
    }
}
}
