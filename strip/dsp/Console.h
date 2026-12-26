#pragma once
#include "Desk.h"
#include "Loop.h"
#include "Steps.h"
#include <numbers>

namespace openwork::strip
{
enum class Circuit { opamp, discrete, fet, valve, tape, straight, fine, soft, sweet };
enum class Stage { clean, fine, soft, sweet, tape, core, steel };

// What a circuit adds to the sound, and the area under it

struct Bend
{
    Circuit circuit = Circuit::discrete;
    double upper = 0.16, lower = 0.114;
    static constexpr double lean = 0.3, valve = 0.24, tape = 0.5;

    static Bend of (Circuit c, double off)
    {
        const double k = 1 + 0.06 * off;
        switch (c)
        {
            case Circuit::opamp: return { c, 0.10776 * k, 0.10633 };
            case Circuit::discrete: return { c, 0.16 * k, 0.114 };
            case Circuit::fet: return { c, 0.4 * k, 0.2 };
            case Circuit::valve: return { c, valve * k, 0 };
            case Circuit::fine: return { Circuit::discrete, 0.05, 0.04 };
            case Circuit::soft: return { Circuit::discrete, 0.14, 0.14 };
            case Circuit::sweet: return { Circuit::valve, 0.1, 0 };
            case Circuit::straight: return { c, 0, 0 };
            default: return { c, tape * k, 0 };
        }
    }

    double added (double x) const
    {
        if (circuit == Circuit::straight) return 0;
        if (circuit == Circuit::valve) { const double b = 1 + lean * lean; return (root (upper * x + lean) - root (lean)) * b * std::sqrt (b) / upper - x; }
        if (circuit == Circuit::tape)
        {
            const double u = upper * x, uu = u * u;
            return std::abs (u) < 0.05 ? x * uu * (-1.0 / 15 + uu * (2.0 / 315 - uu / 1575)) : 3 * (1 / std::tanh (u) - 1 / u) / upper - x;
        }
        const double a = x > 0 ? upper : lower;
        return std::tanh (a * x) / a - x;
    }

    double area (double x) const
    {
        if (circuit == Circuit::straight) return 0;
        const double half = x * x / 2;
        if (circuit == Circuit::valve) { const double b = 1 + lean * lean, u = upper * x + lean; return (std::sqrt (1 + u * u) / upper - x * root (lean)) * b * std::sqrt (b) / upper - half; }
        if (circuit == Circuit::tape)
        {
            const double u = std::abs (upper * x), uu = u * u;
            return 3 * (u < 0.05 ? uu * uu * (-1.0 / 180 + uu / 2835) : u + std::log (-std::expm1 (-2 * u) / (2 * u)) - uu / 6) / (upper * upper);
        }
        const double a = x > 0 ? upper : lower, u = std::abs (a * x);
        return (u + std::log1p (std::exp (-2 * u)) - std::numbers::ln2) / (a * a) - half;
    }

private:
    static double root (double x) { return x / std::sqrt (1 + x * x); }
};

// One slope from one level to another, and back

struct Slope
{
    double b0 = 1, b1 = 0, a1 = 0;
    static Slope of (double low, double high, double hertz, double rate)
    {
        const double t = std::tan (std::numbers::pi * std::min (0.3, hertz / rate)), d = 1 + t;
        return { (high + low * t) / d, (low * t - high) / d, (1 - t) / d };
    }
};

class Console
{
public:
    struct Settings { Circuit circuit = Circuit::discrete; double drive = 0, iron = 0, hum = 0, hiss = 0; int channel = 0; double steel = 0, load = 0, body = 0; bool operator== (const Settings&) const = default; };

    static Settings finish (Stage s, double push)
    {
        switch (s)
        {
            case Stage::fine: return { .circuit = Circuit::fine, .drive = push };
            case Stage::soft: return { .circuit = Circuit::soft, .drive = push };
            case Stage::sweet: return { .circuit = Circuit::sweet, .drive = push };
            case Stage::tape: return { .circuit = Circuit::tape, .drive = push };
            case Stage::core: return { .circuit = Circuit::straight, .iron = 0.7, .load = push };
            case Stage::steel: return { .circuit = Circuit::straight, .iron = 0.1, .steel = 1.5, .load = push };
            default: return { .circuit = Circuit::straight };
        }
    }

    void prepare (double rate);
    void set (const Settings&);
    void reset();
    void grain (std::uint32_t from) { seed = from; }
    int latency() const { return Steps::delay[(size_t) stages]; }
    void process (double* const* audio, int channels, int count);
    double heat() const { return hot; }

private:
    struct Memory
    {
        Steps steps;
        double x = 0, sloped = 0, bent = 0, flat = 0, last = 0, still = 0, at = 0, area = 0, flux = 0, spill = 0, held = 0;
        Loop tape, steel;
        double smooth (double x1, const Bend& bend)
        {
            const double area1 = bend.area (x1), step = x1 - at;
            const double y = std::abs (step) < 1e-3 ? bend.added ((x1 + at) / 2) : (area1 - area) / step;
            at = x1;
            area = area1;
            return y;
        }
    };
    void fit();
    double noise() { seed = seed * 1664525u + 1013904223u; return (double) (std::int32_t) seed / 2147483648.0; }

    Settings now;
    std::array<Bend, 2> bend;
    std::array<Memory, 2> memory;
    std::array<double, 2> gain { 1, 1 };
    Slope slope;
    double rate = 48000, pace = 0.01, floor = 0.999, core = 0.003, edge = 0.1, fall = 0;
    double push = 1, iron = 0, hum = 0, hiss = 0, wantedPush = 1, phase = 0, hot = 0;
    std::uint32_t seed = 1;
    double steel = 0, load = 1, wantedLoad = 1;
    int stages = 2;
};
}
