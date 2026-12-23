#include "Editor.h"

using namespace openwork::deesser;

static juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    Controls c;
    c.choice ("mode", "Mode", { "Voice", "Everything" });
    c.choice ("cut", "Turns Down", { "The whole sound", "Only the highs" });
    c.choice ("target", "Works On", { "Stereo", "Mid only", "Side only" });
    c.number ("threshold", "Threshold", { -72, 0 }, -36, 1, "dB");
    c.number ("range", "Range", { 0, 24 }, 8, 1, "dB");
    c.number ("low", "Low Edge", Controls::even (2000, 20000), 5500, 2, "Hz");
    c.number ("high", "High Edge", Controls::even (2000, 20000), 14000, 2, "Hz");
    c.number ("look", "Lookahead", { 0, 15 }, 10, 1, "ms");
    c.number ("link", "Stereo Link", { 0, 100 }, 100, 0, "%");
    c.flag ("external", "Sidechain Input");
    c.number ("side", "Sidechain Level", { -36, 36 }, 0, 1, "dB");
    c.flag ("listen", "Hear Band");
    c.flag ("removed", "Hear Removed");
    c.common();
    return std::move (c.all);
}

DeEsserProcessor::DeEsserProcessor() : Base ("De-Esser", layout(), { true, false }) {}

Settings DeEsserProcessor::settings() const
{
    Settings s;
    s.voice = pick ("mode") == 0;
    s.band = pick ("cut") == 1;
    s.target = (Target) pick ("target");
    s.threshold = value ("threshold");
    s.range = value ("range");
    s.low = value ("low");
    s.high = value ("high");
    s.look = value ("look");
    s.link = value ("link") / 100;
    s.side = value ("side");
    s.listen = on ("listen");
    s.removed = on ("removed");
    return s;
}

void DeEsserProcessor::work (const Block& b)
{
    const auto* const* from = on ("external") ? b.side : b.audio;
    const double gain = juce::Decibels::decibelsToGain ((double) value ("output"));
    for (int n = 0; n < b.count; ++n)
    {
        double x[2] {}, k[2] {};
        for (int c = 0; c < b.channels; ++c) { x[c] = b.audio[c][n]; k[c] = from[c][n]; }
        const auto seen = engine.next (x, k, b.channels);
        for (int c = 0; c < b.channels; ++c) b.audio[c][n] = x[c] * gain;
        b.level[n] = seen.down;
        b.extra[n] = seen.level;
    }
}

juce::AudioProcessorEditor* DeEsserProcessor::createEditor() { return new DeEsserEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DeEsserProcessor(); }
