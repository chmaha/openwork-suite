#include "Editor.h"

using namespace openwork::deesser;

static juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    Controls c;
    c.number ("input", "Input", { -36, 36 }, 0, 1, "dB");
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
    c.flag ("caught", "Hear Caught");
    c.flag ("removed", "Hear Removed");
    c.common();
    return std::move (c.all);
}

static std::vector<Preset> factory()
{
    return { { "Default", {} },
             { "Higher voice", { { "low", 6500 }, { "high", 16000 }, { "threshold", -38 }, { "range", 7 } } },
             { "Deeper voice", { { "low", 4500 }, { "high", 11000 }, { "threshold", -36 }, { "range", 7 } } },
             { "Spoken word", { { "low", 5000 }, { "high", 12000 }, { "threshold", -40 }, { "range", 6 } } },
             { "Barely there", { { "threshold", -34 }, { "range", 4 } } },
             { "Strong, highs only", { { "cut", 1 }, { "threshold", -44 }, { "range", 14 } } },
             { "Cymbals, tamed", { { "mode", 1 }, { "cut", 1 }, { "low", 7000 }, { "high", 20000 }, { "threshold", -40 }, { "range", 6 } } },
             { "Mix, highs in the middle", { { "mode", 1 }, { "cut", 1 }, { "target", 1 }, { "low", 6000 }, { "high", 16000 }, { "threshold", -38 }, { "range", 5 } } } };
}

DeEsserProcessor::DeEsserProcessor() : Base ("De-Esser", layout(), factory(), true) {}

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
    s.caught = on ("caught");
    return s;
}

void DeEsserProcessor::begin (double rate, int)
{
    engine.set (settings());
    engine.prepare (rate);
    ease = 1 - std::exp (-1 / (0.005 * rate));
    gainIn = level ("input");
    gainOut = level ("output");
}

void DeEsserProcessor::work (const Block& b)
{
    const bool external = on ("external");
    const double wantedIn = level ("input"), wantedOut = level ("output");
    for (int n = 0; n < b.count; ++n)
    {
        double x[2] {}, k[2] {};
        gainIn += ease * (wantedIn - gainIn);
        gainOut += ease * (wantedOut - gainOut);
        for (int c = 0; c < b.channels; ++c) { x[c] = b.audio[c][n] * gainIn; k[c] = external ? b.side[c][n] : x[c]; }
        const auto seen = engine.next (x, k, b.channels);
        for (int c = 0; c < b.channels; ++c) b.audio[c][n] = x[c] * gainOut;
        b.level[n] = seen.down;
        b.extra[n] = seen.level;
    }
}

juce::AudioProcessorEditor* DeEsserProcessor::createEditor() { return new DeEsserEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DeEsserProcessor(); }
