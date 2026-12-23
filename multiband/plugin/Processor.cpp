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
        c.choice (id (P::slope), name + "Slopes", { "12 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct" }, 1);
        c.number (id (P::level), name + "Level", { -30, 30 }, 0, 1, "dB");
        c.number (id (P::threshold), name + "Threshold", { -60, 0 }, -24, 1, "dB");
        c.number (id (P::range), name + "Range", { -30, 30 }, -9, 1, "dB");
        c.number (id (P::ratio), name + "Ratio", Controls::even (1, 100), 3, 2, ":1");
        c.number (id (P::knee), name + "Knee", { 0, 24 }, 12, 1, "dB");
        c.number (id (P::attack), name + "Attack", Controls::even (0.1f, 250), 12, 1, "ms");
        c.number (id (P::release), name + "Release", Controls::even (10, 2500), 120, 1, "ms");
        c.number (id (P::look), name + "Lookahead", Controls::curved (0, 20, 3), 0, 1, "ms");
        c.number (id (P::link), name + "Stereo Link", { 0, 100 }, 100, 0, "%");
        c.choice (id (P::mode), name + "Mode", { "Compress", "Expand" });
        c.flag (id (P::external), name + "Sidechain Input");
        c.flag (id (P::ranged), name + "Free Range");
        c.flag (id (P::hear), name + "Hear Sidechain");
        c.number (id (P::sideLow), name + "Hears From", Controls::even (20, 20000), 200, 1, "Hz");
        c.number (id (P::sideHigh), name + "Hears To", Controls::even (20, 20000), 2000, 1, "Hz");
        c.choice (id (P::place), name + "Works On", { "Stereo", "Mid only", "Side only" });
    }
    c.choice ("phase", "Phase", { "Dynamic phase", "Minimum phase", "Linear phase" });
    c.number ("mix", "Mix", { 0, 200 }, 100, 0, "%");
    c.common();
    return std::move (c.all);
}

juce::String P::id (int band, Field f)
{
    static const char* names[] { "used", "on", "solo", "mute", "low", "high", "slope", "level", "threshold", "range", "ratio", "knee", "attack", "release", "look", "link", "mode", "external", "ranged", "hear", "sidelow", "sidehigh", "place" };
    return prefix (band) + names[f];
}

P::MultibandProcessor() : Base ("Multiband", layout(), { true, false }), phase (tree.getRawParameterValue ("phase")), mix (tree.getRawParameterValue ("mix")), output (tree.getRawParameterValue ("output"))
{
    for (int b = 0; b < bands; ++b)
    {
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
    b.slope = 1 + (int) value (i, slope);
    b.level = value (i, level);
    b.threshold = value (i, threshold);
    b.range = value (i, range);
    b.ratio = value (i, ratio);
    b.knee = value (i, knee);
    b.attack = value (i, attack);
    b.release = value (i, release);
    b.look = value (i, look);
    b.link = value (i, link) / 100;
    b.expand = is (i, mode);
    b.external = is (i, external);
    b.ranged = is (i, ranged);
    b.hear = is (i, hear);
    b.sideLow = juce::jmin (19000.0f, value (i, sideLow));
    b.sideHigh = juce::jmax ((float) b.sideLow * 1.05f, value (i, sideHigh));
    b.place = (multiband::Place) juce::jlimit (0, 2, (int) value (i, place));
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
    engine.set (settings());
    engine.prepare (rate);
}

int P::update()
{
    engine.set (settings());
    return engine.latency();
}

void P::work (const Block& b)
{
    const double out = juce::Decibels::decibelsToGain ((double) output->load());
    multiband::Multiband::Seen seen;
    std::array<float, bands> top;
    top.fill (-140);
    for (int i = 0; i < b.count; ++i)
    {
        double io[2] { b.audio[0][i], b.channels > 1 ? b.audio[1][i] : 0 };
        const double key[2] { b.side[0][i], b.channels > 1 ? b.side[1][i] : 0 };
        engine.next (io, key, b.channels, seen);
        double most = 0;
        for (size_t k = 0; k < bands; ++k)
        {
            top[k] = juce::jmax (top[k], (float) seen.level[k]);
            if (std::abs (seen.moved[k]) > std::abs (most)) most = seen.moved[k];
        }
        for (int c = 0; c < b.channels; ++c) b.audio[c][i] = io[c] * out;
        b.level[i] = -most;
    }
    for (size_t k = 0; k < bands; ++k)
    {
        loud[k].store (juce::jmax (top[k], loud[k].load (std::memory_order_relaxed) - (float) (50 * b.count / speed)), std::memory_order_relaxed);
        moved[k].store ((float) seen.moved[k], std::memory_order_relaxed);
    }
}

juce::AudioProcessorEditor* P::createEditor() { return new MultibandEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new P(); }
