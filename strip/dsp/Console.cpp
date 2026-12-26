#include "Console.h"
#include <iterator>

namespace openwork::strip
{
void Console::prepare (double sampleRate)
{
    rate = sampleRate;
    stages = rate < 60000 ? 2 : rate < 120000 ? 1 : 0;
    const auto reach = [this] (double hz) { return 1 - std::exp (-2 * std::numbers::pi * hz / rate); };
    pace = 1 - std::exp (-1 / (0.01 * rate));
    floor = 1 - reach (4.5);
    core = reach (25);
    edge = reach (8000);
    fall = std::exp (-1 / (0.15 * rate));
    fit();
    reset();
}

void Console::set (const Settings& s)
{
    if (s == now) return;
    now = s;
    fit();
}

void Console::fit()
{
    wantedPush = std::pow (10, now.drive / 20);
    wantedLoad = std::pow (10, now.load / 20);
    switch (now.circuit)
    {
        case Circuit::tape: slope = Slope::of (1, 2.2, 5000, rate); break;
        case Circuit::soft: slope = Slope::of (1, 0.35, 900, rate); break;
        case Circuit::sweet: slope = Slope::of (1.6, 0.6, 180, rate); break;
        case Circuit::fine: case Circuit::straight: slope = {}; break;
        default: slope = Slope::of (0.5, 1, 85, rate);
    }
    for (int c = 0; c < 2; ++c)
    {
        bend[(size_t) c] = Bend::of (now.circuit, apart (now.channel, c, 20));
        gain[(size_t) c] = std::pow (10, 0.1 * apart (now.channel, c, 21) / 20);
        auto& m = memory[(size_t) c];
        m.area = bend[(size_t) c].area (m.at);
    }
}

void Console::reset()
{
    for (size_t c = 0; c < 2; ++c)
    {
        memory[c] = {};
        memory[c].area = bend[c].area (0);
    }
    push = wantedPush;
    iron = now.iron;
    steel = now.steel + 0.6 * now.iron;
    load = wantedLoad;
    hum = now.hum;
    hiss = now.hiss;
    hot = 0;
}

void Console::process (double* const* audio, int channels, int count)
{
    constexpr double turn = 2 * std::numbers::pi, spill = 0.0006, sticky = 0.1, grip = 0.11;
    const bool tape = now.circuit == Circuit::tape;
    for (int n = 0; n < count; ++n)
    {
        push += pace * (wantedPush - push);
        iron += pace * (now.iron - iron);
        steel += pace * (now.steel + 0.6 * now.iron - steel);
        load += pace * (wantedLoad - load);
        hum += pace * (now.hum - hum);
        hiss += pace * (now.hiss - hiss);
        hot *= fall;
        double out[2] {};
        for (int c = 0; c < channels; ++c)
        {
            auto& m = memory[(size_t) c];
            const auto& b = bend[(size_t) c];
            const double x = audio[c][n], sloped = slope.b0 * x + slope.b1 * m.x + slope.a1 * m.sloped;
            m.x = x;
            m.sloped = sloped;
            hot = std::max (hot, std::abs (sloped * push) * std::max (b.upper, b.lower));
            double many[16];
            m.steps.up (sloped * push, stages, many);
            for (int i = 0; i < (1 << stages); ++i)
            {
                if (tape) many[i] += sticky * m.tape.add (many[i]);
                many[i] += m.smooth (many[i], b);
            }
            const double bent = m.steps.down (many, stages) / push;
            double y = (bent - slope.b1 * m.flat - slope.a1 * m.bent) / slope.b0;
            m.bent = bent;
            m.flat = y;
            m.flux += core * (y - m.flux);
            y += now.body * iron * m.flux;
            const double flux = m.flux * load;
            y -= iron * 5 * flux * flux * flux / (1 + 5 * flux * flux) / load;
            if (steel > 1e-6)
            {
                const double kept = m.steel.add (flux);
                y -= steel * grip * (kept - m.held) / (core * load);
                m.held = kept;
            }
            m.still = y - m.last + floor * m.still;
            m.last = y;
            out[c] = m.still * gain[(size_t) c];
        }
        const auto size = [] (double share, double top) { return std::pow (10, (-96 + (96 + top) * share) / 20) * std::min (1.0, share * 50); };
        if (hum > 1e-6)
        {
            phase += 50 / rate;
            phase -= std::floor (phase);
            constexpr double parts[] { 0.5, 0.3, 0.35, 0.12, 0.14, 0.07, 0.09, 0.04, 0.05, 0.03, 0.03 };
            static const auto mains = [&]
            {
                std::array<std::array<double, 2>, std::size (parts)> all {};
                for (size_t k = 0; k < all.size(); ++k) all[k] = { parts[k] * std::cos (0.7 * (double) (k * k)), parts[k] * std::sin (0.7 * (double) (k * k)) };
                return all;
            }();
            const double up = std::sin (turn * phase), on = std::cos (turn * phase);
            double a = up, b = on, wave = 0;
            for (const auto& [own, shifted] : mains)
            {
                wave += own * a + shifted * b;
                const double next = a * on + b * up;
                b = b * on - a * up;
                a = next;
            }
            wave *= size (hum, -26);
            for (int c = 0; c < channels; ++c) out[c] += wave;
        }
        if (hiss > 1e-6)
        {
            const double grain = size (hiss, -36);
            for (int c = 0; c < channels; ++c) out[c] += grain * noise();
        }
        if (channels == 2 && now.channel > 0)
        {
            const double was[] { out[0], out[1] };
            for (size_t c = 0; c < 2; ++c)
            {
                auto& s = memory[c].spill;
                s += edge * (was[1 - c] - s);
                out[c] += spill * (was[1 - c] - s) + spill * 0.15 * was[1 - c];
            }
        }
        for (int c = 0; c < channels; ++c) audio[c][n] = out[c];
    }
}
}
