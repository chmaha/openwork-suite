#include "Editor.h"

using namespace openwork::gate;

static juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    Controls c;
    juce::StringArray names;
    for (const auto& s : styles) names.add (s.name);
    c.choice ("style", "Style", names);
    c.number ("threshold", "Threshold", { -60, 0 }, -36, 1, "dB");
    c.number ("ratio", "Ratio", Controls::even (1, 100), 8, 2, ":1");
    c.number ("range", "Range", Controls::curved (0, 100, 24), 60, 1, "dB");
    c.number ("knee", "Knee", { 0, 30 }, 0, 1, "dB");
    c.number ("attack", "Attack", Controls::curved (0, 1000, 20), 0.5f, 2, "ms");
    c.number ("hold", "Hold", Controls::curved (0, 500, 50), 20, 1, "ms");
    c.number ("release", "Release", Controls::curved (0, 5000, 200), 120, 1, "ms");
    c.number ("look", "Lookahead", { 0, 10 }, 0, 2, "ms");
    c.choice ("target", "Works On", { "Stereo", "Mid only", "Side only" });
    c.flag ("external", "Sidechain Input");
    c.number ("side", "Sidechain Level", { -36, 36 }, 0, 1, "dB");
    c.number ("lowcut", "Sidechain Low Cut", Controls::even (10, 20000), 10, 1, "Hz");
    c.number ("highcut", "Sidechain High Cut", Controls::even (20, 22000), 22000, 1, "Hz");
    c.number ("link", "Stereo Link", { 0, 100 }, 100, 0, "%");
    c.flag ("listen", "Hear Sidechain");
    c.number ("input", "Input", { -36, 36 }, 0, 1, "dB");
    c.number ("dry", "Dry", { -60, 0 }, -60, 1, "dB");
    c.flag ("removed", "Hear Removed");
    c.common();
    return std::move (c.all);
}

static std::vector<Preset> factory()
{
    return { { "Default", {} },
             { "Kick, tight", { { "threshold", -26 }, { "range", 40 }, { "attack", 0.2f }, { "hold", 60 }, { "release", 90 }, { "lowcut", 40 }, { "highcut", 400 } } },
             { "Snare, less bleed", { { "threshold", -24 }, { "range", 24 }, { "attack", 0.1f }, { "hold", 50 }, { "release", 110 }, { "lowcut", 180 }, { "highcut", 6000 }, { "look", 1 } } },
             { "Toms ring out", { { "style", 1 }, { "threshold", -28 }, { "range", 30 }, { "hold", 120 }, { "release", 400 }, { "lowcut", 60 }, { "highcut", 1000 } } },
             { "Voice, quieter pauses", { { "style", 2 }, { "threshold", -42 }, { "ratio", 3 }, { "range", 12 }, { "hold", 80 }, { "release", 200 } } },
             { "Spoken word, room noise", { { "style", 1 }, { "threshold", -44 }, { "ratio", 2 }, { "range", 10 }, { "knee", 6 }, { "hold", 100 }, { "release", 250 } } },
             { "Guitar amp hiss", { { "style", 3 }, { "threshold", -50 }, { "ratio", 4 }, { "range", 50 }, { "attack", 1 }, { "release", 150 } } },
             { "More punch on drums", { { "style", 4 }, { "threshold", -18 }, { "ratio", 1.4f }, { "range", 6 }, { "attack", 1 }, { "release", 40 } } },
             { "Duck to the sidechain", { { "style", 5 }, { "external", 1 }, { "threshold", -30 }, { "ratio", 2 }, { "range", 10 }, { "attack", 5 }, { "hold", 40 }, { "release", 250 } } } };
}

GateProcessor::GateProcessor() : Base ("Gate", layout(), factory(), true) {}

Settings GateProcessor::settings() const
{
    Settings s;
    s.style = pick ("style");
    s.threshold = value ("threshold");
    s.ratio = value ("ratio");
    s.range = value ("range");
    if (kind() == Kind::raise)
    {
        s.ratio = std::min (s.ratio, 3.0);
        s.range = std::min (s.range, 24.0);
    }
    s.knee = value ("knee");
    s.attack = value ("attack");
    s.hold = value ("hold");
    s.release = value ("release");
    s.look = value ("look");
    s.target = (Target) pick ("target");
    s.side = value ("side");
    s.lowCut = value ("lowcut");
    s.highCut = value ("highcut");
    s.link = value ("link") / 100;
    s.listen = on ("listen");
    s.dry = value ("dry");
    s.removed = on ("removed");
    return s;
}

void GateProcessor::begin (double rate, int)
{
    engine.set (settings());
    engine.prepare (rate);
    ease = 1 - std::exp (-1 / (0.005 * rate));
    gainIn = level ("input");
    gainOut = level ("output");
}

void GateProcessor::work (const Block& b)
{
    const bool external = on ("external");
    const double wantedIn = level ("input"), wantedOut = level ("output");
    double top = -100;
    bool opened = false;
    for (int n = 0; n < b.count; ++n)
    {
        double x[2] {}, k[2] {};
        gainIn += ease * (wantedIn - gainIn);
        gainOut += ease * (wantedOut - gainOut);
        for (int c = 0; c < b.channels; ++c) { x[c] = b.audio[c][n] * gainIn; k[c] = external ? b.side[c][n] : x[c]; }
        const auto seen = engine.next (x, k, b.channels);
        for (int c = 0; c < b.channels; ++c) b.audio[c][n] = x[c] * gainOut;
        b.level[n] = seen.down;
        top = std::max (top, seen.level);
        opened = seen.open;
    }
    heard.store ((float) top, std::memory_order_relaxed);
    open.store (opened, std::memory_order_relaxed);
}

juce::AudioProcessorEditor* GateProcessor::createEditor() { return new GateEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GateProcessor(); }
