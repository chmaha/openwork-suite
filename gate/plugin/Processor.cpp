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
    c.number ("upthreshold", "Upward Threshold", { -60, 0 }, -12, 1, "dB");
    c.number ("upratio", "Upward Ratio", Controls::even (1, 3), 1.5f, 2, ":1");
    c.number ("uprange", "Upward Range", { 0, 24 }, 8, 1, "dB");
    c.number ("knee", "Knee", { 0, 30 }, 0, 1, "dB");
    c.number ("attack", "Attack", Controls::curved (0, 1000, 20), 0.5f, 2, "ms");
    c.number ("hold", "Hold", Controls::curved (0, 500, 50), 20, 1, "ms");
    c.number ("release", "Release", Controls::curved (0, 5000, 200), 120, 1, "ms");
    c.number ("look", "Lookahead", Controls::curved (0, 10, 3), 1, 2, "ms");
    c.flag ("ahead", "Lookahead Switch");
    c.choice ("over", "Oversampling", { "No oversampling", "2x oversampling", "4x oversampling" });
    c.number ("lowshare", "Lows Gated", { 0, 100 }, 100, 0, "%");
    c.number ("lowedge", "Lows Below", Controls::even (20, 20000), 200, 0, "Hz");
    c.number ("highshare", "Highs Gated", { 0, 100 }, 100, 0, "%");
    c.number ("highedge", "Highs Above", Controls::even (20, 20000), 4000, 0, "Hz");
    c.choice ("target", "Works On", { "Stereo", "Mid only", "Side only", "Mid and sides apart" });
    c.flag ("external", "Sidechain Input");
    c.number ("side", "Sidechain Level", { -36, 36 }, 0, 1, "dB");
    c.number ("lowcut", "Sidechain Low Cut", Controls::even (10, 20000), 10, 1, "Hz");
    c.number ("highcut", "Sidechain High Cut", Controls::even (20, 22000), 22000, 1, "Hz");
    c.number ("hears1", "Left or Mid Hears", { -100, 100 }, 0, 0, "%");
    c.number ("hears2", "Right or Sides Hear", { -100, 100 }, 0, 0, "%");
    c.number ("side2", "Right or Sides Level", { -36, 36 }, 0, 1, "dB");
    c.flag ("notes", "Notes Open It");
    c.flag ("listen", "Hear Sidechain");
    c.number ("input", "Input", { -36, 36 }, 0, 1, "dB");
    c.number ("inputbalance", "Input Balance", { -100, 100 }, 0, 0, "%");
    c.number ("wet", "Gated", { -60, 36 }, 0, 1, "dB", "Off");
    c.number ("wetbalance", "Gated Balance", { -100, 100 }, 0, 0, "%");
    c.number ("dry", "Dry", { -60, 36 }, -60, 1, "dB", "Off");
    c.number ("drybalance", "Dry Balance", { -100, 100 }, 0, 0, "%");
    c.number ("outputbalance", "Output Balance", { -100, 100 }, 0, 0, "%");
    c.flag ("removed", "Hear Removed");
    c.surround();
    c.common();
    return std::move (c.all);
}

static std::vector<Preset> factory()
{
    return { { "Default", {} },
             { "Kick, tight", { { "threshold", -26 }, { "range", 40 }, { "attack", 0.2f }, { "hold", 60 }, { "release", 90 }, { "lowcut", 40 }, { "highcut", 400 } } },
             { "Snare, less bleed", { { "threshold", -24 }, { "range", 24 }, { "attack", 0.1f }, { "hold", 50 }, { "release", 110 }, { "lowcut", 180 }, { "highcut", 6000 }, { "ahead", 1 }, { "look", 1 } } },
             { "Toms ring out", { { "style", 1 }, { "threshold", -28 }, { "range", 30 }, { "hold", 120 }, { "release", 400 }, { "lowcut", 60 }, { "highcut", 1000 } } },
             { "Voice, quieter pauses", { { "style", 2 }, { "threshold", -42 }, { "ratio", 3 }, { "range", 12 }, { "hold", 80 }, { "release", 200 } } },
             { "Spoken word, room noise", { { "style", 1 }, { "threshold", -44 }, { "ratio", 2 }, { "range", 10 }, { "knee", 6 }, { "hold", 100 }, { "release", 250 } } },
             { "Guitar amp hiss", { { "style", 3 }, { "threshold", -50 }, { "ratio", 4 }, { "range", 50 }, { "attack", 1 }, { "release", 150 } } },
             { "More punch on drums", { { "style", 4 }, { "upthreshold", -18 }, { "upratio", 1.4f }, { "uprange", 6 }, { "attack", 1 }, { "release", 40 } } },
             { "Duck to the sidechain", { { "style", 5 }, { "external", 1 }, { "threshold", -30 }, { "ratio", 2 }, { "range", 10 }, { "attack", 5 }, { "hold", 40 }, { "release", 250 } } } };
}

GateProcessor::GateProcessor() : Base ("Gate", layout(), factory(), true) {}

Settings GateProcessor::settings() const
{
    Settings s;
    s.style = pick ("style");
    s.threshold = value (threshold());
    s.ratio = value (ratio());
    s.range = value (raises() ? "uprange" : "range");
    s.knee = value ("knee");
    s.attack = value ("attack");
    s.hold = value ("hold");
    s.release = value ("release");
    s.look = value ("look");
    s.ahead = on ("ahead");
    s.oversample = pick ("over");
    s.lowShare = value ("lowshare") / 100;
    s.highShare = value ("highshare") / 100;
    s.lowEdge = value ("lowedge");
    s.highEdge = value ("highedge");
    s.target = (Target) pick ("target");
    s.side = value ("side");
    s.lowCut = value ("lowcut");
    s.highCut = value ("highcut");
    s.listen = on ("listen");
    s.dry = value ("dry");
    s.wet = value ("wet");
    s.wetBalance = value ("wetbalance") / 100;
    s.dryBalance = value ("drybalance") / 100;
    s.second = value ("side2");
    s.firstHears = value ("hears1") / 100;
    s.secondHears = value ("hears2") / 100;
    s.removed = on ("removed");
    return s;
}

double GateProcessor::side (const char* id, const char* balance, int channel) const
{
    const double lean = getMainBusNumOutputChannels() > 1 ? value (balance) / 100 : 0;
    return level (id) * (1 + (channel == 0 ? -std::max (0.0, lean) : std::min (0.0, lean)));
}

void GateProcessor::begin (double rate, int)
{
    engines.resize (std::max ((size_t) 1, speakers().pairs.size()));
    const auto s = running();
    for (auto& e : engines) { e.set (s); e.prepare (rate); }
    caught.prepare (rate);
    ease = 1 - std::exp (-1 / (0.005 * rate));
    for (int c = 0; c < 2; ++c)
    {
        gainIn[(size_t) c] = side ("input", "inputbalance", c);
        gainOut[(size_t) c] = side ("output", "outputbalance", c);
    }
    held = {};
}

void GateProcessor::work (const Block& b)
{
    const bool external = on ("external"), notes = on ("notes");
    const double wantedIn[] { side ("input", "inputbalance", 0), side ("input", "inputbalance", 1) }, wantedOut[] { side ("output", "outputbalance", 0), side ("output", "outputbalance", 1) };
    auto note = b.midi.findNextSamplePosition (b.offset);
    bool sounding = std::find (held.begin(), held.end(), true) != held.end();
    lift = level ("input");
    const bool wide = b.channels > 2;
    const int front = juce::jmin (2, b.channels);
    for (size_t g = 0; g < engines.size(); ++g) engines[g].play (wide ? part (speakers().pairs[g]) : openwork::Bond::Part::joins);
    double top = -100;
    bool opened = false;
    for (int n = 0; n < b.count; ++n)
    {
        double x[2] {}, k[2] {};
        for (; note != b.midi.cend() && (*note).samplePosition <= b.offset + n; ++note)
        {
            const auto m = (*note).getMessage();
            if (m.isNoteOnOrOff()) held[(size_t) m.getNoteNumber()] = m.isNoteOn();
            else if (m.isAllNotesOff() || m.isAllSoundOff()) held = {};
            sounding = std::find (held.begin(), held.end(), true) != held.end();
        }
        for (size_t c = 0; c < 2; ++c)
        {
            gainIn[c] += ease * (wantedIn[c] - gainIn[c]);
            gainOut[c] += ease * (wantedOut[c] - gainOut[c]);
        }
        for (int c = 0; c < front; ++c) { x[c] = b.audio[c][n] * gainIn[(size_t) c]; k[c] = external ? b.side[c][n] : x[c]; }
        const double* heardNow[] { k, k + 1 };
        caught.add (heardNow, front, 1);
        const auto seen = wide ? around (b, n, external, notes && sounding) : engines[0].next (x, k, b.channels, notes && sounding);
        for (int c = 0; c < b.channels && ! wide; ++c) b.audio[c][n] = x[c] * gainOut[(size_t) c];
        b.level[n] = seen.down;
        ear.add ((float) seen.ear);
        top = std::max (top, seen.level);
        opened = seen.open;
    }
    heard.store ((float) top, std::memory_order_relaxed);
    open.store (opened, std::memory_order_relaxed);
}

Gate::Seen GateProcessor::around (const Block& b, int n, bool external, bool forced)
{
    double x[most][2] {}, k[most][2] {};
    double* io[most];
    const double* key[most];
    int counts[most];
    const auto& pairs = speakers().pairs;
    for (size_t g = 0; g < pairs.size(); ++g)
    {
        const auto& p = pairs[g];
        const bool single = p.single();
        counts[g] = p.count();
        io[g] = x[g];
        key[g] = k[g];
        x[g][0] = b.audio[p.a][n] * (single ? lift : gainIn[0]);
        if (! single) x[g][1] = b.audio[p.b][n] * gainIn[1];
        for (size_t c = 0; c < 2; ++c) k[g][c] = ! external ? x[g][c] : single ? (b.side[0][n] + b.side[1][n]) / 2 : b.side[c][n];
    }
    const auto seen = Gate::next (engines, io, key, counts, bond(), forced);
    const double plain = level ("output");
    for (size_t g = 0; g < pairs.size(); ++g)
    {
        const auto& p = pairs[g];
        b.audio[p.a][n] = x[g][0] * (p.single() ? plain : gainOut[0]);
        if (! p.single()) b.audio[p.b][n] = x[g][1] * gainOut[1];
        if (n < b.count - 1) continue;
        for (int c : { p.a, p.b }) if (c >= 0) downs[(size_t) c].store ((float) engines[g].fell(), std::memory_order_relaxed);
    }
    return seen;
}

juce::AudioProcessorEditor* GateProcessor::createEditor() { return new GateEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GateProcessor(); }
