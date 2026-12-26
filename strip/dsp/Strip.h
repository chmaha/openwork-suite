#pragma once
#include "Compressor.h"
#include "Console.h"
#include "Engine.h"
#include "Expander.h"
#include "Vintage.h"
#include <array>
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
    double taken (Module m) { return std::exchange (deep[(size_t) m], 0.0); }
    double heat() const { return now.on[0] ? console.heat() : 0; }

private:
    static constexpr int chunk = 64;
    static bool alike (const Settings& a, const Settings& b) { return a.order == b.order && a.console.circuit == b.console.circuit && a.comp.way == b.comp.way && a.finish.stage == b.finish.stage; }
    void apply (const Settings&);
    void run (Module, double* const* audio, const double* const* beside, int channels, int count, double* down);
    void act (Module, double* const* audio, const double* const* beside, int channels, int count, double* down);
    void clear (Module);
    using Line = std::array<std::array<double, 8>, 2>;
    void late (Line&, int& head, double* const* audio, int channels, int count);

    Settings now, wanted;
    Expander gate;
    Console console, last;
    Vintage vintage;
    eq::Engine eq;
    compressor::Compressor comp;
    std::array<double, modules> wet {}, deep {};
    std::array<std::array<double, chunk>, 2> kept {};
    std::array<double, chunk> single {}, change {};
    Line line {}, final {};
    double step = 0.004, fade = 1, width = 1, pace = 0.01;
    int head = 0, tail = 0, hush = 0, calm = 480;
    bool waiting = false, ready = false;
};
}
