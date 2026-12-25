#include "Editor.h"

using namespace openwork;
using P = MultibandProcessor;

static juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    Controls c;
    for (int b = 0; b < P::bands; ++b)
    {
        const auto id = [b] (P::Field f) { return P::id (b, f); };
        const auto name = "Band " + juce::String (b + 1) + " ";
        c.flag (id (P::used), name + "Used");
        c.flag (id (P::on), name + "On", true);
        c.flag (id (P::solo), name + "Solo");
        c.flag (id (P::mute), name + "Mute");
        c.number (id (P::low), name + "From", Controls::even (20, 20000), 200, 1, "Hz");
        c.number (id (P::high), name + "To", Controls::even (20, 20000), 2000, 1, "Hz");
        c.choice (id (P::lowSlope), name + "Lower Slope", { "6 dB/oct", "12 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct" }, 2);
        c.choice (id (P::highSlope), name + "Upper Slope", { "6 dB/oct", "12 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct" }, 2);
        c.number (id (P::level), name + "Level", { -30, 30 }, 0, 1, "dB");
        c.number (id (P::threshold), name + "Threshold", { (float) -multiband::deepest, 0 }, -24, 1, "dB");
        c.number (id (P::range), name + "Range", { -30, 30 }, -9, 1, "dB");
        c.number (id (P::ratio), name + "Ratio", Controls::even (1, 100), 3, 2, ":1");
        c.number (id (P::knee), name + "Knee", { 0, 24 }, 12, 1, "dB");
        c.number (id (P::attack), name + "Attack", Controls::even (0.1f, 600), 12, 1, "ms");
        c.number (id (P::release), name + "Release", Controls::even (10, 5500), 120, 1, "ms");
        c.number (id (P::look), name + "Lookahead", Controls::curved (0, 20, 3), 0, 1, "ms");
        c.number (id (P::link), name + "Stereo Link", { 0, 100 }, 100, 0, "%");
        c.choice (id (P::mode), name + "Mode", { "Compress", "Expand" });
        c.flag (id (P::external), name + "Sidechain Input");
        c.flag (id (P::ranged), name + "Free Range");
        c.flag (id (P::hear), name + "Hear Sidechain");
        c.number (id (P::sideLow), name + "Hears From", Controls::even (20, 20000), 200, 1, "Hz");
        c.number (id (P::sideHigh), name + "Hears To", Controls::even (20, 20000), 2000, 1, "Hz");
        c.choice (id (P::place), name + "Works On", { "Stereo", "Mid only", "Side only", "Mid and sides" });
        c.number (id (P::balance), name + "Balance", { -100, 100 }, 0, 0, "%");
        c.number (id (P::only), name + "Only That Part", { 0, 100 }, 100, 0, "%");
    }
    c.choice ("phase", "Phase", { "Dynamic phase", "Minimum phase", "Linear phase" });
    c.flag ("ahead", "Lookahead", true);
    c.number ("input", "Input", { -36, 36 }, 0, 1, "dB");
    c.number ("inputbalance", "Input Balance", { -100, 100 }, 0, 0, "%");
    c.number ("inputsides", "Input Middle or Sides", { -100, 100 }, 0, 0, "%");
    c.number ("outputbalance", "Output Balance", { -100, 100 }, 0, 0, "%");
    c.number ("outputsides", "Output Middle or Sides", { -100, 100 }, 0, 0, "%");
    c.number ("mix", "Mix", { 0, 200 }, 100, 0, "%");
    c.surround();
    c.common();
    return std::move (c.all);
}

juce::String P::id (int band, Field f)
{
    static const char* names[] { "used", "on", "solo", "mute", "low", "high", "lowslope", "highslope", "level", "threshold", "range", "ratio", "knee", "attack", "release", "look", "link", "mode", "external", "ranged", "hear", "sidelow", "sidehigh", "place", "balance", "only" };
    return prefix (band) + names[f];
}

// Presets

namespace
{
struct Start { int band; float low, high; std::vector<std::pair<P::Field, float>> more; };

Preset preset (const char* name, std::vector<Start> starts, std::vector<std::pair<juce::String, float>> rest = {})
{
    Preset p { name, std::move (rest) };
    for (const auto& s : starts)
    {
        const auto put = [&] (P::Field f, float v) { p.values.push_back ({ P::id (s.band, f), v }); };
        put (P::used, 1);
        put (P::low, s.low);
        put (P::high, s.high);
        if (std::none_of (s.more.begin(), s.more.end(), [] (const auto& m) { return m.first == P::ranged; }))
        {
            put (P::sideLow, s.low);
            put (P::sideHigh, s.high);
        }
        for (const auto& [f, v] : s.more) put (f, v);
    }
    return p;
}

std::vector<Preset> factory()
{
    using F = P;
    return {
        { "Default", {} },
        preset ("Gentle glue, three bands", { { 0, 20, 150, { { F::threshold, -24 }, { F::ratio, 2 }, { F::range, -4 }, { F::attack, 40 }, { F::release, 200 } } }, { 1, 150, 4000, { { F::threshold, -26 }, { F::ratio, 1.6f }, { F::range, -3 }, { F::attack, 25 }, { F::release, 160 } } }, { 2, 4000, 20000, { { F::threshold, -34 }, { F::ratio, 1.6f }, { F::range, -3 }, { F::attack, 10 }, { F::release, 100 } } } }),
        preset ("Master, four bands, linear", { { 0, 20, 100, { { F::threshold, -22 }, { F::ratio, 2 }, { F::range, -3 }, { F::attack, 60 }, { F::release, 300 } } }, { 1, 100, 600, { { F::threshold, -26 }, { F::ratio, 1.5f }, { F::range, -2.5f }, { F::attack, 40 }, { F::release, 220 } } }, { 2, 600, 5000, { { F::threshold, -28 }, { F::ratio, 1.5f }, { F::range, -2.5f }, { F::attack, 25 }, { F::release, 160 } } }, { 3, 5000, 20000, { { F::threshold, -36 }, { F::ratio, 1.5f }, { F::range, -2.5f }, { F::attack, 12 }, { F::release, 110 } } } }, { { "phase", 2 } }),
        preset ("Steady bass", { { 0, 20, 220, { { F::threshold, -26 }, { F::ratio, 4 }, { F::range, -9 }, { F::attack, 20 }, { F::release, 180 } } } }),
        preset ("Tame a boomy room", { { 0, 80, 280, { { F::threshold, -28 }, { F::ratio, 4 }, { F::range, -8 }, { F::attack, 12 }, { F::release, 220 } } } }),
        preset ("Voice, less mud and harshness", { { 0, 160, 420, { { F::threshold, -28 }, { F::ratio, 3 }, { F::range, -5 }, { F::attack, 15 }, { F::release, 160 } } }, { 1, 2200, 5200, { { F::threshold, -34 }, { F::ratio, 3 }, { F::range, -5 }, { F::attack, 4 }, { F::release, 90 } } } }),
        preset ("Voice, close microphone", { { 0, 20, 260, { { F::threshold, -28 }, { F::ratio, 5 }, { F::range, -10 }, { F::attack, 15 }, { F::release, 200 } } } }),
        preset ("Soften harsh cymbals", { { 0, 3500, 9000, { { F::threshold, -36 }, { F::ratio, 4 }, { F::range, -7 }, { F::attack, 2 }, { F::release, 80 } } } }),
        preset ("Strings, less bite", { { 0, 1800, 4500, { { F::threshold, -34 }, { F::ratio, 2.5f }, { F::range, -5 }, { F::attack, 20 }, { F::release, 180 } } } }),
        preset ("More snap on drums", { { 0, 1500, 9000, { { F::mode, 1 }, { F::threshold, -30 }, { F::ratio, 1.45f }, { F::range, 5 }, { F::attack, 0.5f }, { F::release, 60 } } } }),
        preset ("More kick, only on hits", { { 0, 35, 120, { { F::mode, 1 }, { F::threshold, -20 }, { F::ratio, 1.5f }, { F::range, 5 }, { F::attack, 2 }, { F::release, 90 } } } }),
        preset ("Lift quiet air", { { 0, 7000, 20000, { { F::threshold, -44 }, { F::ratio, 2 }, { F::range, 5 }, { F::attack, 10 }, { F::release, 250 } } } }),
        preset ("Quieter hum between notes", { { 0, 20, 180, { { F::mode, 1 }, { F::threshold, -42 }, { F::ratio, 2 }, { F::range, -14 }, { F::attack, 5 }, { F::release, 250 } } } }),
        preset ("Make room for a voice (sidechain)", { { 0, 900, 4500, { { F::external, 1 }, { F::threshold, -36 }, { F::ratio, 3 }, { F::range, -5 }, { F::attack, 15 }, { F::release, 250 } } } }),
        preset ("Bass makes way for the kick (sidechain)", { { 0, 20, 160, { { F::external, 1 }, { F::threshold, -30 }, { F::ratio, 6 }, { F::range, -9 }, { F::attack, 2 }, { F::release, 110 } } } }) };
}
}

P::MultibandProcessor() : Base ("Multiband", layout(), factory(), true), phase (tree.getRawParameterValue ("phase")), mix (tree.getRawParameterValue ("mix")), output (tree.getRawParameterValue ("output")), input (tree.getRawParameterValue ("input")), ahead (tree.getRawParameterValue ("ahead"))
{
    bandsAre (prefix (0), prefix (1));
    for (int b = 0; b < bands; ++b)
    {
        library.hang (prefix (b), id (b, used));
        for (int f = 0; f < fields; ++f) raw[(size_t) b][(size_t) f] = tree.getRawParameterValue (id (b, (Field) f));
        loud[(size_t) b] = -140;
        moved[(size_t) b] = 0;
    }
}

multiband::Band P::band (int i) const
{
    multiband::Band b;
    b.used = is (i, used);
    b.on = is (i, Field::on);
    b.solo = is (i, solo);
    b.mute = is (i, mute);
    b.low = juce::jmin (19000.0f, value (i, low));
    b.high = juce::jmax ((float) b.low * 1.05f, value (i, high));
    constexpr std::array orders { 1, 2, 4, 6, 8 };
    b.lowSlope = orders[(size_t) value (i, lowSlope)];
    b.highSlope = orders[(size_t) value (i, highSlope)];
    b.level = value (i, level);
    b.threshold = value (i, threshold);
    b.range = value (i, range);
    b.ratio = value (i, ratio);
    b.knee = value (i, knee);
    b.attack = value (i, attack);
    b.release = value (i, release);
    b.look = ahead->load() > 0.5f ? value (i, look) : 0;
    b.link = value (i, link) / 100;
    b.expand = is (i, mode);
    b.external = is (i, external);
    b.ranged = is (i, ranged);
    b.hear = is (i, hear);
    b.sideLow = juce::jmin (19000.0f, value (i, sideLow));
    b.sideHigh = juce::jmax ((float) b.sideLow * 1.05f, value (i, sideHigh));
    b.place = (multiband::Place) juce::jlimit (0, 3, (int) value (i, place));
    b.balance = value (i, balance) / 100;
    b.only = value (i, only) / 100;
    return b;
}

multiband::Settings P::settings() const
{
    multiband::Settings s;
    for (int i = 0; i < bands; ++i) s.band[(size_t) i] = band (i);
    s.phase = (multiband::Phase) juce::jlimit (0, 2, (int) phase->load());
    s.mix = mix->load() / 100;
    return s;
}

bool P::soloed() const
{
    for (int i = 0; i < bands; ++i)
        if (is (i, used) && is (i, Field::on) && (is (i, solo) || is (i, hear))) return true;
    return false;
}

void P::begin (double rate, int)
{
    engines.resize (std::max ((size_t) 1, speakers().pairs.size()));
    update();
    for (auto& e : engines) e.prepare (rate);
    caught.prepare (rate);
    aside.prepare (rate);
    ease = 1 - std::exp (-1 / (0.005 * rate));
    field.begin (speakers(), ease);
    entering.begin (ease);
    leaving.begin (ease);
    gainIn = juce::Decibels::decibelsToGain ((double) input->load());
    gainOut = juce::Decibels::decibelsToGain ((double) output->load());
}

int P::update()
{
    const auto s = settings();
    for (auto& e : engines) e.set (s);
    return engines[0].latency();
}

void P::work (const Block& b)
{
    const double wantedOut = juce::Decibels::decibelsToGain ((double) output->load()), wantedIn = juce::Decibels::decibelsToGain ((double) input->load());
    lift = wantedIn;
    entering.set (Base::value ("inputbalance") / 100, Base::value ("inputsides") / 100);
    leaving.set (Base::value ("outputbalance") / 100, Base::value ("outputsides") / 100);
    entering.pass (speakers(), b.audio, b.count);
    multiband::Multiband::Seen seen;
    const bool around = b.channels > 2;
    const auto together = bond();
    for (size_t g = 0; g < engines.size(); ++g) engines[g].play (around ? part (speakers().pairs[g]) : openwork::Bond::Part::joins);
    field.set (wantedIn, wantedOut);
    std::array<float, bands> top;
    top.fill (-140);
    for (int i = 0; i < b.count; ++i)
    {
        gainIn += ease * (wantedIn - gainIn);
        gainOut += ease * (wantedOut - gainOut);
        double io[2] { b.audio[0][i] * gainIn, b.channels > 1 ? b.audio[1][i] * gainIn : 0 };
        const double key[2] { b.side[0][i], b.channels > 1 ? b.side[1][i] : 0 };
        if (around) { field.gather (b, i, { gainIn, gainIn }, true); field.hear (io, true); }
        const double *mine[] { io, io + 1 }, *theirs[] { key, key + 1 };
        caught.add (mine, juce::jmin (2, b.channels), 1);
        aside.add (theirs, juce::jmin (2, b.channels), 1);
        if (around) multiband::Multiband::next (engines, field.io.data(), field.key.data(), field.counts.data(), together, seen);
        else engines[0].next (io, key, b.channels, seen);
        double most = 0;
        for (size_t k = 0; k < bands; ++k)
        {
            top[k] = juce::jmax (top[k], (float) seen.level[k]);
            if (std::abs (seen.moved[k]) > std::abs (most)) most = seen.moved[k];
        }
        if (around) field.scatter (b, i, { gainOut, gainOut });
        for (int c = 0; c < b.channels && ! around; ++c) b.audio[c][i] = io[c] * gainOut;
        b.level[i] = -most;
    }
    leaving.pass (speakers(), b.audio, b.count);
    if (around) fell (engines);
    for (size_t k = 0; k < bands; ++k)
    {
        loud[k].store (juce::jmax (top[k], loud[k].load (std::memory_order_relaxed) - (float) (50 * b.count / speed)), std::memory_order_relaxed);
        moved[k].store ((float) seen.moved[k], std::memory_order_relaxed);
    }
}

juce::AudioProcessorEditor* P::createEditor() { return new MultibandEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new P(); }
