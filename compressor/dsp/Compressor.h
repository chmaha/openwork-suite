#pragma once
#include "Bond.h"
#include "Engine.h"
#include "Quadrature.h"
#include "Spread.h"
#include "Steps.h"
#include "Tone.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <span>
#include <tuple>
#include <vector>

namespace openwork::compressor
{
enum class Law { plain, clean, punch, opto, bus, master, pump, open, smooth, electro, vocal, lift, classic, valve, three };

struct Style
{
    double average = 0, knee = 0, rise = 0;
    double share = 0, slow = 1, charge = 1;
    int poles = 1;
    bool line = false;
    double lift = 0, press = 1, still = 0, least = 0;
    bool loop = false;
    double most = 0;
    bool dual = false, split = false;
    Law law = Law::plain;
};

struct NamedStyle { const char* name; const char* purpose; Style style; };

inline constexpr std::array<NamedStyle, 15> styles { {
    { "Clean", "Exact and neutral. Recovers quickly from single hits, slower after long loud parts.", { .law = Law::clean } },
    { "Open", "Springs back at once from hits, and lets go in a straight line after long parts.", { .law = Law::open } },
    { "Smooth", "Starts right at the threshold with a gentle ratio that grows with the level.", { .law = Law::smooth } },
    { "Punch", "One plain speed each way. Lets the front of each hit through and springs back evenly.", { .law = Law::punch } },
    { "Glue", "Keeps gripping for a moment after a hit, then lets go slowly after long parts. For buses.", { .law = Law::bus } },
    { "Opto", "Lets go slowly while it holds a lot, faster and faster as it nears rest.", { .law = Law::opto } },
    { "Electro", "Grips fast, settles slowly, and already leans in a little below the threshold.", { .law = Law::electro } },
    { "Vocal", "Only needs a threshold. Quick after single words, calm after long phrases.", { .law = Law::vocal } },
    { "Master", "Quick on hits, while a slow second path holds long parts still. For whole mixes.", { .law = Law::master } },
    { "Pump", "Holds on, then lets go in one swoop, for an audible bounce.", { .law = Law::pump } },
    { "Lift", "Turns up what is below the threshold and leaves peaks alone.", { .lift = 1, .press = 0, .law = Law::lift } },
    { "Classic", "Listens to its own output with a quick and a slow half, so long parts take their time.", { .loop = true, .law = Law::classic } },
    { "Valve", "Listens to its own output. The ratio grows as the sound gets louder.", { .loop = true, .law = Law::valve } },
    { "Two-speed", "One detector for short peaks, one for the steady level. Each lets go at its own speed.", { .average = 15, .still = 6, .dual = true } },
    { "Three-band", "Splits the sound in three, lifts what is quiet and holds down what is loud in each part.", { .lift = 0.5, .split = true, .law = Law::three } } } };

enum class Target { stereo, mid, side, midToSide, sideToMid, apart };
inline bool hearsMid (Target t) { return t == Target::mid || t == Target::midToSide; }
inline bool movesMid (Target t) { return t == Target::mid || t == Target::sideToMid || t == Target::apart; }
inline bool movesSide (Target t) { return t == Target::side || t == Target::midToSide || t == Target::apart; }
inline constexpr int sideBands = 6;

struct Settings
{
    double threshold = -18, ratio = 4, knee = 6, range = 60;
    double attack = 5, hold = 0, release = 100, look = 0, link = 1;
    bool follow = false, autoRelease = false, autoGain = false, removed = false, listen = false, colourFirst = false, filtered = true;
    double depth = 1, mix = 1, input = 0, makeup = 0, output = 0, side = 0;
    double difference = 1, linkBelow = 0, widthThreshold = -12;
    std::array<eq::Band, sideBands> bands;
    int colour = 0, oversample = 0, room = -1;
    double drive = 0;
    double dry = -100, inputBalance = 0, outputBalance = 0, wetBalance = 0;
    double margin = 5, steady = 300, inertia = 0;
    bool autoAttack = false, pauses = false, colourGrows = false;
    int attackShape = 0, relief = 0;
    double reliefHz = 120, reliefShare = 0;
    bool ride = false, rideKey = true;
    double rideMost = 4;
    double only = 1;
    double places = 0;
    bool linger = false;
    double build = 500, letGo = 1500;
    Target target = Target::stereo;
    Style style;
};

double knee (double over, double width);
double target (const Settings&, double level, double threshold);
double bandTarget (const Settings&, double level, double threshold, int band);
double automaticGain (const Settings&);
double total (const Settings&, double down);

class Envelope
{
public:
    void reset() { fast = slow = first = second = middle = turn = peak = age = lasting = 0; clear(); }
    struct Speeds { double attack, release, slow, charge, share, fall; int hold, poles; bool line; double inertia; bool present = false; Law law = Law::plain; double ms = 48, a = 0, r = 0, slope = 1, start = 0, ratio = 1; bool automatic = false; std::array<double, 4> valve {}; };
    double next (double wanted, Speeds, bool frozen);
    double loop (const Settings&, double level, double threshold, Speeds, bool frozen);
    double heard (double level, const Speeds&, bool frozen);
    double loudness (double level, const Speeds&, double rise, double fall, bool frozen);
    double take (double wanted, const Speeds& s) { first = wanted; return second = s.poles < 2 || first < second ? first : first + (second - first) * s.attack; }
    double reduction() const { return first; }
    double recovery (Speeds, bool loop, double goal) const;

private:
    static constexpr int slots = 32;
    static constexpr double nothing = -1e9;
    void clear() { recent.fill (nothing); older = newest = nothing; passed = slot = 0; }
    double keep (double, int hold);
    double follow (double wanted, const Speeds&, double pace);
    double listen (double level, const Speeds&, double pace);
    double ease (Speeds&);
    double fast = 0, slow = 0, first = 0, second = 0, older = nothing, newest = nothing;
    double middle = 0, turn = 0, peak = 0, age = 0, lasting = 0;
    std::array<double, slots> recent = [] { std::array<double, slots> a; a.fill (nothing); return a; }();
    int passed = 0, slot = 0;
};

class Compressor
{
public:
    static constexpr std::array<double, 4> rooms { 0, 1, 5, 20 };
    static int room (double look) { int i = 0; while (i < 3 && look > rooms[(size_t) i]) ++i; return i; }
    void prepare (double rate);
    void set (const Settings&);
    void reset();
    int latency() const { return latency (stages); }
    int latency (int oversample) const { return delays[(size_t) spot] / factor + Steps::delay[(size_t) std::clamp (oversample, 0, finest)] + (spreads ? spread.latency() : 0); }
    static bool spreadsOut (const Settings& s) { return s.places > 0 && s.filtered && ! s.style.split; }
    const Spread* places() const { return spreads ? &spread : nullptr; }
    static constexpr int finest = 5;
    static constexpr double usualCrest = 6;
    double programme() const { return heard > 0 ? 10 * std::log10 (heard) + 3.01 : -100; }
    double recovery() const;
    double effectiveThreshold() const { return now.threshold + (now.follow && heard > 0 ? std::max (-70.0, programme()) + reference : 0); }
    static constexpr double reference = 18;
    static constexpr double rest = 1;
    double ridden() const { return lifted; }

    template <typename Watch>
    void process (double* const* audio, const double* const* side, int channels, int count, Watch&& watch)
    {
        for (int at = 0; at < count; at += chunk)
        {
            const int part = std::min (chunk, count - at);
            carry (now.ride ? power (audio, channels, at, part) : 0, part);
            const double* from[] { side[0] + at, channels > 1 ? side[1] + at : nullptr };
            hear (from, channels, part);
            if (spreads)
            {
                Compressor* one[] { this };
                const Pointers sound { audio[0], channels > 1 ? audio[1] : nullptr };
                scatter (one, &sound, &channels, {}, at, part);
            }
            for (int n = 0; n < part; ++n)
            {
                double in[2], key[2] { heardKey[0][(size_t) n], heardKey[1][(size_t) n] };
                for (int c = 0; c < channels; ++c) in[c] = audio[c][at + n] * lift[(size_t) n];
                Seen seen;
                seen.lift = told[(size_t) n];
                pick (n);
                seen.raw = raw[(size_t) n];
                sample (in, key, channels, seen);
                for (int c = 0; c < channels; ++c) audio[c][at + n] = in[c];
                watch (at + n, seen);
            }
        }
    }
    struct Seen { double down = 0, level = -1000, in = 0, raw = 0, key = 0, width = -100, side = 0, lift = 1; };
    void play (Bond::Part p) { role = p; }
    double fell() const { return lately; }
    using Pointers = std::array<double*, 2>;
    using Readers = std::array<const double*, 2>;

    template <typename Watch>
    static void process (std::span<Compressor* const> all, const Pointers* audio, const Readers* side, const int* channels, const Bond& bond, int count, Watch&& watch)
    {
        for (int at = 0; at < count; at += chunk)
        {
            const int part = std::min (chunk, count - at);
            for (size_t g = 0; g < all.size(); ++g) all[g]->strength = all[g]->now.ride ? power (audio[g].data(), channels[g], at, part) : 0;
            together (all, bond, [] (Compressor& one) -> double& { return one.strength; });
            for (size_t g = 0; g < all.size(); ++g)
            {
                auto& one = *all[g];
                one.carry (one.strength, part);
                const double* from[] { side[g][0] + at, channels[g] > 1 ? side[g][1] + at : nullptr };
                one.hear (from, channels[g], part);
            }
            if (all[0]->spreads) scatter (all, audio, channels, bond, at, part);
            for (int n = 0; n < part; ++n) watch (at + n, sample (all, audio, channels, bond, at, n));
        }
    }

private:
    template <typename Get> static void together (std::span<Compressor* const> all, const Bond& bond, Get&& get)
    {
        for (int ring = 0; ring < 2; ++ring)
        {
            const double share = bond.amount (ring);
            double most = 0;
            for (size_t g = 0; g < all.size() && share > 0; ++g) if (bond.member (ring, g, all[g]->role == Bond::Part::joins)) most = std::max (most, get (*all[g]));
            for (size_t g = 0; g < all.size() && share > 0; ++g) if (bond.member (ring, g, all[g]->role == Bond::Part::joins)) get (*all[g]) += share * (most - get (*all[g]));
        }
    }
    static constexpr int chunk = 64;
    static double power (const double* const* audio, int channels, int at, int count);
    void carry (double power, int count);
    void hear (const double* const* side, int channels, int count);
    static void scatter (std::span<Compressor* const>, const Pointers* audio, const int* channels, const Bond&, int at, int count);
    void pick (int n) { if (spreads) for (size_t p = 0; p < extras; ++p) for (size_t c = 0; c < 2; ++c) piece[p][c] = pieces[p][c][(size_t) n]; }
    void clearPlaces();
    double moved (size_t slot, int stage, double reduction) const;
    void arrange (int oversample);
    void update();
    void sample (double* in, const double* key, int channels, Seen&);
    static Seen sample (std::span<Compressor* const>, const Pointers* audio, const int* channels, const Bond&, int at, int n);
    void open (double* in, const double* key, int channels, Seen&);
    void weigh (const double* in, int channels);
    void close (double* in, const double* key, int channels);
    void measure (int step, int channels, Seen&, double pairing);
    void act (int step, int channels, Seen&);
    bool parted (int channels) const { return channels == 2 && now.target == Target::apart; }
    int slots() const { return now.style.split ? 3 : now.style.dual && ! now.style.loop ? 2 : 1; }
    struct Step
    {
        double goal[3][2] {}, delayed[2] {}, floor[2] {}, soften = 1;
        std::array<std::array<double, 3>, 2> parts {};
    } step;
    double sense[6] {}, many[2][32] {}, manyKeys[6][32] {};
    double strength = 0, whole = 0, lately = 0;
    Bond::Part role = Bond::Part::joins;
    void relieve (double* pair, double reduction);
    struct Memory { double near = 0, kept = 0; };
    double linger (Memory&, double reduction) const;

    struct Glide { double input[2] { 1, 1 }, output[2] { 1, 1 }, middle = 1, sides = 1, dry = 0, mix = 1, depth = 1, only = 1; };
    static constexpr int glides = sizeof (Glide) / sizeof (double);
    struct Parts
    {
        std::array<Section, 12> state;
        std::array<double, 3> next (double, const std::array<Cook, 4>&, bool level);
    };

    Settings now;
    Envelope::Speeds speeds {}, steady {};
    double rate = 48000, inner = 48000, heard = 0, warm = 0, recent = 0;
    double widthPace = 1, crestPace = 0, pausePace = 0, tallest = 0, usual = 0;
    bool lows = false, frozen = false;
    int factor = 1, stages = 0, spot = 0, before = 0, mask = 0, head = 0, ahead = 0;
    double fade = 1, blend = 0, drift = 0, average = 0;
    Glide aim, glide;
    std::array<double, 4> square {};
    std::array<double, 2> widths {};
    std::array<std::array<double, chunk>, 2> heardKey {};
    std::array<double, chunk> raw {}, lift {}, told {};
    static constexpr size_t extras = Spread::parts - 1;
    static constexpr std::array<double, extras> multiples { Spread::steps[0], Spread::steps[1], Spread::steps[3], Spread::steps[4] };
    Spread spread;
    bool spreads = false;
    std::array<std::array<std::array<double, chunk>, 2>, extras> pieces {};
    std::array<std::array<double, 2>, extras> piece {};
    std::array<std::array<std::vector<double>, 2>, extras> pieceLine;
    std::array<std::array<Steps, 2>, extras> pieceSteps;
    double manyPieces[extras][2][32] {};
    std::array<std::vector<double>, 4> kept;
    int keptAt = 0, pieceHead = 0;
    double lifted = 0, near = 0, far = 0, known = 0;
    std::array<int, 4> delays {};
    std::array<std::vector<double>, 2> line;
    std::array<std::vector<double>, 6> keys;
    std::array<Envelope, 2> envelopes, steadies;
    std::array<std::array<Envelope, 2>, 3> partly;
    std::array<std::array<Memory, 2>, 3> lasting {};
    double buildPace = 0, letGoPace = 0;
    std::array<Tone, 2> tones;
    std::array<Parts, 2> audioParts, keyParts;
    std::array<Cook, 4> edges;
    std::array<std::array<double, 2>, 2> reliefState {};
    double reliefWarp = 0;
    Quadrature::Factors turn {};
    std::array<Quadrature, 6> quadrature;
    eq::Engine bands;
    std::array<Section, 2> lowSections;
    Cook below;
    std::array<Steps, 2> audioSteps;
    std::array<Steps, 6> keySteps;
};
}
