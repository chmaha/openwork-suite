#include "Editor.h"
#include "Presets.h"

using namespace openwork;

static juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    Controls c;
    const juce::StringArray notes { "1/32", "1/16", "1/8", "1/4", "1/2", "1/32 D", "1/16 D", "1/8 D", "1/4 D", "1/2 D", "1/32 T", "1/16 T", "1/8 T", "1/4 T", "1/2 T" };
    c.choice ("style", "Style", { "Clean", "Vintage", "Plate" });
    c.number ("decay", "Decay", Controls::even (0.2f, 20), 2.6f, 2, "s");
    c.number ("rate", "Decay Rate", Controls::even (25, 400), 100, 0, "%");
    c.number ("distance", "Distance", { 0, 100 }, 58, 0, "%");
    c.number ("build", "Build-up", { -100, 100 }, 0, 0, "%");
    c.number ("predelay", "Predelay", Controls::curved (0, 500, 60), 18, 1, "ms");
    c.flag ("sync", "Predelay Sync");
    c.choice ("beat", "Predelay Note", notes, 1);
    c.number ("brightness", "Brightness", { -100, 100 }, 0, 0, "%");
    c.number ("body", "Body", { -100, 100 }, 0, 0, "%");
    c.number ("movement", "Movement", { 0, 100 }, 30, 0, "%");
    c.number ("width", "Width", { 0, 120 }, 70, 0, "%");
    c.flag ("freeze", "Freeze");
    c.number ("ducking", "Ducking", { 0, 48 }, 0, 1, "dB");
    c.number ("focus", "Ducking Focus", { 0, 100 }, 0, 0, "%");
    c.flag ("gate", "Auto Gate");
    c.number ("hold", "Gate Time", Controls::curved (0, 1000, 250), 250, 0, "ms");
    c.flag ("gatesync", "Gate Sync");
    c.choice ("gatebeat", "Gate Note", notes, 2);
    c.number ("mix", "Mix", { 0, 100 }, 30, 0, "%");
    c.number ("level", "Reverb Level", { -36, 12 }, 0, 1, "dB");
    c.number ("input", "Input to Reverb", { -36, 36 }, 0, 1, "dB");
    c.number ("inputbalance", "Input Balance", { -100, 100 }, 0, 0, "%");
    c.number ("centre", "Mono Below", Controls::even (20, 500), 20, 0, "Hz", "Off");
    for (int g = 0; g < 2; ++g)
        for (int b = 0; b < ReverbProcessor::bands; ++b)
        {
            const auto id = [g, b] (ReverbProcessor::Field f) { return ReverbProcessor::id (g, b, f); };
            const auto name = (g == 0 ? "Decay Point " : "Tone Point ") + juce::String (b + 1) + " ";
            const bool time = g == 0;
            const bool bass = time && b == 0;
            c.flag (id (ReverbProcessor::on), name + "On", bass);
            c.choice (id (ReverbProcessor::shape), name + "Shape", time ? juce::StringArray { "Bell", "Low shelf", "High shelf", "Notch" } : juce::StringArray { "Bell", "Low shelf", "High shelf", "Low cut", "High cut", "Notch" }, bass ? 1 : 0);
            c.number (id (ReverbProcessor::frequency), name + "Frequency", Controls::even (20, 20000), bass ? 200 : 1000, 1, "Hz");
            if (time) c.number (id (ReverbProcessor::amount), name + "Decay", Controls::even (12.5f, 400), bass ? 118 : 100, 0, "%");
            else c.number (id (ReverbProcessor::amount), name + "Gain", { -30, 30 }, 0, 1, "dB");
            c.number (id (ReverbProcessor::q), name + "Q", Controls::even (0.1f, time ? 10.0f : 18.0f), 0.71f, 2, "");
            c.flag (id (ReverbProcessor::off), name + "Bypassed");
            if (! time) c.choice (id (ReverbProcessor::slope), name + "Slope", { "6 dB/oct", "12 dB/oct", "18 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct", "72 dB/oct", "96 dB/oct" }, 1);
            if (! time) c.choice (id (ReverbProcessor::place), name + "Works On", { "Stereo", "Left", "Right", "Mid", "Side" });
        }
    c.common();
    return std::move (c.all);
}

juce::String ReverbProcessor::id (int graph, int band, Field f)
{
    static const char* names[] { "on", "shape", "freq", "amount", "q", "off", "slope", "place" };
    return (graph == 0 ? "d" : "t") + juce::String (band + 1) + "_" + names[f];
}

ReverbProcessor::ReverbProcessor() : Base ("Reverb", layout(), reverbPresets(), false)
{
    for (int g = 0; g < 2; ++g)
        for (int b = 0; b < bands; ++b)
        {
            library.hang (id (g, b, on).upToFirstOccurrenceOf ("_", true, false), id (g, b, on));
            for (int f = 0; f < fields; ++f) raw[(size_t) g][(size_t) b][(size_t) f] = tree.getRawParameterValue (id (g, b, (Field) f));
        }
}

eq::Shape ReverbProcessor::shapeOf (int g, int i)
{
    if (g == time && i == 3) return eq::Shape::notch;
    constexpr eq::Shape shapes[] { eq::Shape::bell, eq::Shape::lowShelf, eq::Shape::highShelf, eq::Shape::lowCut, eq::Shape::highCut, eq::Shape::notch };
    return shapes[juce::jlimit (0, 5, i)];
}

eq::Band ReverbProcessor::band (int g, int i) const
{
    constexpr double orders[] { 1, 2, 3, 4, 6, 8, 12, 16 };
    eq::Band b;
    b.on = value (g, i, on) > 0.5f && value (g, i, off) < 0.5f;
    if (g == tone) b.place = (eq::Place) juce::jlimit (0, 4, (int) value (g, i, place));
    b.shape = shapeOf (g, (int) value (g, i, shape));
    b.frequency = value (g, i, frequency);
    b.gain = g == time ? 20 * std::log10 (value (g, i, amount) / 100) : value (g, i, amount);
    b.q = value (g, i, q);
    if (g == tone && (b.shape == eq::Shape::lowCut || b.shape == eq::Shape::highCut)) b.order = orders[juce::jlimit (0, 7, (int) value (g, i, slope))];
    return b;
}

reverb::Settings ReverbProcessor::settings() const
{
    reverb::Settings s;
    const auto length = [this] (const char* note) { return 60000 / tempo.load() * beats[(size_t) pick (note)]; };
    s.style = (reverb::Style) pick ("style");
    s.decay = value ("decay");
    s.pace = value ("rate") / 100;
    s.focus = value ("focus") / 100;
    s.distance = value ("distance") / 100;
    s.build = value ("build") / 100;
    s.predelay = Base::on ("sync") ? length ("beat") : value ("predelay");
    s.brightness = value ("brightness") / 100;
    s.body = value ("body") / 100;
    s.movement = value ("movement") / 100;
    s.width = value ("width") / 100;
    s.ducking = value ("ducking");
    s.gate = Base::on ("gate");
    s.hold = Base::on ("gatesync") ? length ("gatebeat") : value ("hold");
    s.freeze = Base::on ("freeze");
    s.mix = value ("mix") / 100;
    s.wet = value ("level");
    s.feed = value ("input");
    s.lean = value ("inputbalance") / 100;
    s.centre = value ("centre") > 20.5f ? value ("centre") : 0;
    for (int i = 0; i < bands; ++i)
    {
        s.times[(size_t) i] = band (time, i);
        s.tones[(size_t) i] = band (tone, i);
    }
    return s;
}

void ReverbProcessor::take (const reverb::Settings& s)
{
    undo.beginNewTransaction();
    Base::put ("style", (float) (int) s.style);
    Base::put ("decay", (float) s.decay);
    Base::put ("rate", (float) (100 * s.pace));
    Base::put ("distance", (float) (100 * s.distance));
    Base::put ("build", (float) (100 * s.build));
    Base::put ("sync", 0);
    Base::put ("predelay", (float) s.predelay);
    Base::put ("brightness", (float) (100 * s.brightness));
    Base::put ("body", (float) (100 * s.body));
    Base::put ("width", (float) (100 * s.width));
    Base::put ("centre", 20);
    Base::put ("freeze", 0);
    for (int g = 0; g < 2; ++g) draw (g, g == time ? s.times : s.tones);
}

void ReverbProcessor::suggest (const reverb::Settings& s, bool keepMix)
{
    Base::put ("decay", (float) s.decay);
    Base::put ("rate", 100);
    Base::put ("sync", 0);
    Base::put ("predelay", (float) s.predelay);
    if (! keepMix) Base::put ("mix", (float) (100 * s.mix));
    draw (time, s.times);
}

void ReverbProcessor::draw (int g, const std::array<eq::Band, bands>& all)
{
    for (int i = 0; i < bands; ++i)
    {
        const auto& b = all[(size_t) i];
        put (g, i, on, b.on ? 1 : 0);
        put (g, i, off, 0);
        if (! b.on) continue;
        put (g, i, shape, b.shape == eq::Shape::lowShelf ? 1 : b.shape == eq::Shape::highShelf ? 2 : 0);
        put (g, i, frequency, (float) b.frequency);
        put (g, i, amount, (float) (g == time ? 100 * std::pow (10, b.gain / 20) : b.gain));
        put (g, i, q, (float) b.q);
        if (g == tone) put (g, i, place, 0);
    }
}

double ReverbProcessor::getTailLengthSeconds() const
{
    const auto s = settings();
    if (s.freeze) return 3600;
    reverb::Shape shape;
    shape.set (s, speed);
    double longest = 0;
    for (double hz = 20; hz < 20000; hz *= 1.15) longest = std::max (longest, shape.seconds (hz));
    return s.predelay / 1000 + 1.5 * longest;
}

void ReverbProcessor::begin (double rate, int block)
{
    seen.assign ((size_t) block, 0);
    twin.assign ((size_t) block, 0);
    engine.set (settings());
    engine.prepare (rate);
    caught.prepare (rate);
}

void ReverbProcessor::work (const Block& b)
{
    tempo = b.clock.tempo;
    caught.add (b.audio, b.channels, b.count);
    engine.set (settings());
    if (b.channels == 1) std::copy_n (b.audio[0], b.count, twin.data());
    auto* right = b.channels > 1 ? b.audio[1] : twin.data();
    engine.process (b.audio[0], right, b.count, seen.data());
    const double out = juce::Decibels::decibelsToGain ((double) value ("output"));
    for (int i = 0; i < b.count; ++i)
    {
        for (int c = 0; c < b.channels; ++c) b.audio[c][i] *= out;
        tail.add (seen[(size_t) i]);
        b.level[i] = -engine.ducked();
    }
}

juce::AudioProcessorEditor* ReverbProcessor::createEditor() { return new ReverbEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ReverbProcessor(); }
