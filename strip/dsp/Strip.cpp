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
    gate.prepare (rate);
    console.prepare (rate);
    last.prepare (rate);
    eq.prepare (rate);
    vintage.prepare (rate);
    comp.prepare (rate);
    step = 1 / (0.005 * rate);
    calm = (int) (0.01 * rate);
    pace = 1 - std::exp (-1 / (0.01 * rate));
    ready = true;
    apply (wanted);
    reset();
}

void Strip::reset()
{
    if (std::exchange (waiting, false)) apply (wanted);
    for (int m = 0; m < modules; ++m)
    {
        clear ((Module) m);
        wet[(size_t) m] = now.on[(size_t) m] ? 1 : 0;
    }
    line = final = {};
    last.reset();
    deep = {};
    fade = 1;
    hush = 0;
    width = now.width;
}

void Strip::clear (Module m)
{
    switch (m)
    {
        case Module::gate: gate.reset(); break;
        case Module::console: console.reset(); break;
        case Module::eq: eq.reset(); vintage.reset(); break;
        case Module::comp: comp.reset(); break;
    }
}

// A new order or another curve starts from silence, so nothing clicks

void Strip::set (const Settings& s)
{
    wanted = s;
    if (! ready) return;
    if (waiting || ! alike (s, now))
    {
        waiting = true;
        auto rest = s;
        rest.order = now.order;
        rest.console.circuit = now.console.circuit;
        rest.comp.way = now.comp.way;
        rest.finish.stage = now.finish.stage;
        return apply (rest);
    }
    apply (s);
}

void Strip::apply (const Settings& s)
{
    now = s;
    gate.set (s.gate);
    console.set (s.console);
    last.set (Console::finish (s.finish.stage, s.finish.push));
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

void Strip::act (Module m, double* const* audio, const double* const* beside, int channels, int count, double* down)
{
    const auto take = [&] (int n, double v)
    {
        down[n] = v;
        deep[(size_t) m] = std::max (deep[(size_t) m], v);
    };
    switch (m)
    {
        case Module::gate:
        {
            const double* const* key = now.gateBeside ? beside : audio;
            for (int n = 0; n < count; ++n)
            {
                double loudest = 0;
                for (int c = 0; c < channels; ++c) loudest = std::max (loudest, std::abs (key[c][n]));
                const double v = gate.next (loudest), g = Expander::gain (v);
                for (int c = 0; c < channels; ++c) audio[c][n] *= g;
                take (n, v);
            }
            break;
        }
        case Module::console: console.process (audio, channels, count); break;
        case Module::eq:
            if (channels == 1) std::copy_n (audio[0], count, single.data());
            if (! vintage.rests()) vintage.process (audio, channels, count);
            eq.process (audio[0], channels > 1 ? audio[1] : single.data(), count);
            break;
        case Module::comp:
            comp.process (audio, now.compBeside ? beside : audio, channels, count, [&] (int n, const auto& seen) { take (n, seen.down); });
            break;
    }
}

void Strip::run (Module m, double* const* audio, const double* const* beside, int channels, int count, double* down)
{
    auto& share = wet[(size_t) m];
    const double aim = now.on[(size_t) m] ? 1 : 0;
    if (share == 0 && aim == 0)
    {
        if (m == Module::console) late (line, head, audio, channels, count);
        return;
    }
    if (share == 0) clear (m);
    for (int c = 0; c < channels; ++c) std::copy_n (audio[c], count, kept[(size_t) c].data());
    double* dry[] { kept[0].data(), kept[1].data() };
    if (m == Module::console) late (line, head, dry, channels, count);
    act (m, audio, beside, channels, count, down);
    if (share == 1 && aim == 1) return;
    for (int n = 0; n < count; ++n)
    {
        share = std::clamp (share + (aim > 0 ? step : -step), 0.0, 1.0);
        for (int c = 0; c < channels; ++c) audio[c][n] = dry[c][n] + share * (audio[c][n] - dry[c][n]);
        down[n] *= share;
    }
}

void Strip::process (double* const* audio, const double* const* beside, int channels, int count, double* down)
{
    for (int at = 0; at < count; at += chunk)
    {
        const int part = std::min (chunk, count - at);
        double* sound[] { audio[0] + at, channels > 1 ? audio[1] + at : nullptr };
        const double* key[] { beside[0] + at, channels > 1 ? beside[1] + at : nullptr };
        std::fill_n (down + at, part, 0.0);
        for (auto m : now.order)
        {
            change.fill (0);
            run (m, sound, key, channels, part, change.data());
            for (int n = 0; n < part; ++n) down[at + n] += change[(size_t) n];
        }
        for (int n = 0; n < part; ++n)
        {
            width += pace * (now.width - width);
            if (channels > 1 && width != 1)
            {
                const double middle = (sound[0][n] + sound[1][n]) / 2, side = (sound[0][n] - sound[1][n]) / 2 * width;
                sound[0][n] = middle + side;
                sound[1][n] = middle - side;
            }
        }
        if (now.finish.stage == Stage::clean) late (final, tail, sound, channels, part);
        else last.process (sound, channels, part);
        for (int n = 0; n < part; ++n)
        {
            if (! waiting && fade >= 1) continue;
            if (! waiting && hush > 0) --hush;
            else fade = std::clamp (fade + (waiting ? -step : step), 0.0, 1.0);
            for (int c = 0; c < channels; ++c) sound[c][n] *= fade;
        }
        if (waiting && fade <= 0)
        {
            waiting = false;
            apply (wanted);
            for (int m = 0; m < modules; ++m) clear ((Module) m);
            last.reset();
            hush = calm;
        }
    }
}
}
