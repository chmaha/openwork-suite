#pragma once
#include "Compressor.h"
#include "Console.h"
#include "Engine.h"
#include "Expander.h"
#include "Vintage.h"
#include <array>
#include <span>
#include <vector>

namespace openwork::strip
{
enum class Module { console, gate, eq, comp };
inline constexpr int modules = 4;
using Order = std::array<Module, modules>;
enum class Way { peak, average, loop };

struct Settings
{
    Order order { Module::console, Module::gate, Module::eq, Module::comp };
    std::array<bool, modules> on {};
    Expander::Settings gate;
    Console::Settings console;
    struct { Stage stage = Stage::clean; double push = 0; } finish;
    Equaliser eq;
    struct { Way way = Way::peak; double threshold = -18, ratio = 4, knee = 6, attack = 10, release = 120, low = 20, mix = 1, makeup = 0; bool automatic = false; } comp;
    bool gateBeside = false, compBeside = false;
    double width = 1;
};

compressor::Settings compressing (const Settings&);

class Strip
{
public:
    void prepare (double rate);
    void reset();
    void set (const Settings&);
    int latency() const { return 2 * console.latency(); }
    void process (double* const* audio, const double* const* beside, int channels, int count, double* down);

    // Several pairs of speakers. A pair that is idle passes unchanged, with the same delay

    using Pointers = compressor::Compressor::Pointers;
    using Readers = compressor::Compressor::Readers;
    static constexpr size_t most = 16;
    static void process (std::span<Strip>, const Pointers* audio, const Readers* beside, const int* counts, const Bond&, int count, double* down);
    void play (Bond::Part p) { role = p; }
    void seat (int pair);
    double fell() const { return lately; }
    void follow (const Strip& other) { gate = other.gate; }
    double taken (Module m) { return std::exchange (deep[(size_t) m], 0.0); }
    double heat() const { return now.on[0] ? console.heat() : 0; }

private:
    static constexpr int chunk = 64;

    // A new circuit warms up unheard, then takes over while the old one fades

    struct Swap
    {
        Console old;
        double share = 1;
        int warm = 0;
        bool busy() const { return share < 1; }
        void begin (Console& now, int rest) { old = now; now.reset(); share = 0; warm = rest; }
        double next (double pace)
        {
            if (warm > 0) { --warm; return 0; }
            share = std::min (1.0, share + pace);
            return share * share * (3 - 2 * share);
        }
    };
    template <typename Old, typename New> void blend (Swap&, double* const* audio, int channels, int count, Old&&, New&&);
    void apply (const Settings&);
    bool enter (Module, double* const* audio, int channels, int count);
    void act (Module, double* const* audio, const double* const* beside, int channels, int count);
    void leave (Module, double* const* audio, int channels, int count);
    void colour (double* const* audio, int channels, int count);
    void finish (Console&, Stage, double* const* audio, int channels, int count);
    void close (double* const* audio, int channels, int count);
    void take (Module m, int n, double v) { change[(size_t) n] = v; deep[(size_t) m] = std::max (deep[(size_t) m], v); }
    static void gates (std::span<Strip>, const bool* busy, const Pointers* audio, const Readers* beside, const int* counts, const Bond&, int count);
    void clear (Module);
    using Line = std::array<std::array<double, 8>, 2>;
    void late (Line&, int& head, double* const* audio, int channels, int count);

    Settings now, wanted;
    std::array<Expander, 2> gate;
    Console console, last;
    Swap circuits, stages;
    Stage before = Stage::clean;
    Vintage vintage;
    eq::Engine eq;
    compressor::Compressor comp;
    std::array<double, modules> wet {}, deep {};
    std::array<std::array<double, chunk>, 2> kept {};
    std::array<double, chunk> single {}, change {}, total {};
    Line line {}, final {};
    std::array<std::array<double, chunk>, 2> other {};
    double step = 0.004, turn = 0.0005, width = 1, pace = 0.01;
    int head = 0, tail = 0, place = 0;
    double lately = 0;
    Bond::Part role = Bond::Part::joins;
    bool ready = false, playing = false;
};
}
