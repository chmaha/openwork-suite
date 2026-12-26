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
    c.flag ("picks", "Opens for Examples");
    c.number ("near", "Likeness Needed", { 1, 6 }, 3, 1, "dB");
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

GateProcessor::GateProcessor() : Base ("Gate", layout(), factory(), true) { tree.state.addListener (this); }

// Examples of the hits to open for

const juce::Identifier GateProcessor::lesson ("examples");

void GateProcessor::teach (const Examples& e)
{
    juce::StringArray words;
    for (int i = 0; i < e.count; ++i)
    {
        words.add (juce::String (e.print[(size_t) i].loud, 1));
        for (float v : e.print[(size_t) i].db) words.add (juce::String (v, 2));
    }
    tree.state.setProperty (lesson, words.joinIntoString (" "), &undo);
}

void GateProcessor::read()
{
    const auto words = juce::StringArray::fromTokens (tree.state.getProperty (lesson).toString(), " ", {});
    constexpr int each = 1 + (int) Print::bands;
    Examples e;
    for (; e.count < Examples::most && (e.count + 1) * each <= words.size(); ++e.count)
    {
        auto& p = e.print[(size_t) e.count];
        p.loud = words[e.count * each].getFloatValue();
        for (int b = 0; b < (int) Print::bands; ++b) p.db[(size_t) b] = words[e.count * each + 1 + b].getFloatValue();
    }
    const juce::SpinLock::ScopedLockType guard (desk);
    examples = e;
    lessonChanged = true;
}

int GateProcessor::update()
{
    const auto s = running();
    for (auto& e : engines) e.set (s);
    if (const juce::SpinLock::ScopedTryLockType guard (desk); guard.isLocked() && lessonChanged.exchange (false)) used = examples;
    finder.set (used, value ("near"));
    return engines[0].latency();
}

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
    s.picks = on ("picks");
    return s;
}

double GateProcessor::side (const char* id, const char* balance, int channel) const
{
    const double lean = getMainBusNumOutputChannels() > 1 && pick ("target") == 0 ? value (balance) / 100 : 0;
    return level (id) * (1 + (channel == 0 ? -std::max (0.0, lean) : std::min (0.0, lean)));
}

void GateProcessor::begin (double rate, int)
{
    engines.resize (std::max ((size_t) 1, speakers().pairs.size()));
    const auto s = running();
    for (auto& e : engines) { e.set (s); e.prepare (rate); }
    caught.prepare (rate);
    finder.prepare (rate);
    ease = 1 - std::exp (-1 / (0.005 * rate));
    field.begin (speakers(), ease);
    entering.begin (ease);
    leaving.begin (ease);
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
    const double coded = pick ("target") == 0 ? 0 : 0.01;
    entering.set (0, coded * value ("inputbalance"));
    leaving.set (0, coded * value ("outputbalance"));
    entering.pass (speakers(), b.audio, b.count);
    auto note = b.midi.findNextSamplePosition (b.offset);
    bool sounding = std::find (held.begin(), held.end(), true) != held.end();
    lift = level ("input");
    const bool wide = b.channels > 2;
    const int front = juce::jmin (2, b.channels);
    for (size_t g = 0; g < engines.size(); ++g) engines[g].play (wide ? part (speakers().pairs[g]) : openwork::Bond::Part::joins);
    const auto together = bond();
    field.set (lift, level ("output"));
    double top = -100;
    bool opened = false;
    const bool picks = on ("picks"), finds = picks || looks.load (std::memory_order_relaxed), sides = pick ("target") == (int) Target::side;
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
        if (wide) { field.gather (b, n, gainIn, external); field.hear (k); }
        for (int c = 0; c < front && ! wide; ++c) { x[c] = b.audio[c][n] * gainIn[(size_t) c]; k[c] = external ? b.side[c][n] : x[c]; }
        const double* heardNow[] { k, k + 1 };
        caught.add (heardNow, front, 1);
        if (finds && finder.next (front < 2 ? k[0] : (k[0] + (sides ? -k[1] : k[1])) / 2))
        {
            const auto& hit = finder.last();
            if (picks) for (auto& e : engines) e.judge (hit.passed);
            fifo.write (1).forEach ([&] (int i) { queue[(size_t) i] = hit.print; });
        }
        const auto seen = wide ? Gate::next (engines, field.io.data(), field.key.data(), field.counts.data(), together, notes && sounding) : engines[0].next (x, k, b.channels, notes && sounding);
        for (int c = 0; c < b.channels && ! wide; ++c) b.audio[c][n] = x[c] * gainOut[(size_t) c];
        if (wide) field.scatter (b, n, gainOut);
        b.level[n] = seen.down;
        ear.add ((float) seen.ear);
        top = std::max (top, seen.level);
        opened = seen.open;
    }
    leaving.pass (speakers(), b.audio, b.count);
    if (wide) fell (engines);
    heard.store ((float) top, std::memory_order_relaxed);
    open.store (opened, std::memory_order_relaxed);
}

openwork::Bond::Part GateProcessor::part (const Speakers::Pair& p) const
{
    return p.single() && settings().target == Target::side ? openwork::Bond::Part::idle : Base::part (p);
}

juce::AudioProcessorEditor* GateProcessor::createEditor() { return new GateEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GateProcessor(); }
