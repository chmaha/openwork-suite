#include "Editor.h"

using namespace openwork::deesser;

static juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    Controls c;
    c.number ("input", "Input", { -36, 36 }, 0, 1, "dB");
    c.choice ("mode", "Mode", { "Voice", "Everything", "Voice, at any level" });
    c.choice ("cut", "Turns Down", { "The whole sound", "Only the highs", "Only the highs, no delay" });
    c.number ("threshold", "Threshold", { -72, 0 }, -36, 1, "dB", "Off");
    c.number ("contrast", "Stands Out", { -12, 18 }, 0, 1, "dB");
    c.number ("range", "Range", { 0, 24 }, 8, 1, "dB");
    c.number ("low", "Low Edge", Controls::even (2000, 20000), 5500, 2, "Hz");
    c.number ("high", "High Edge", Controls::even (2000, 20000), 14000, 2, "Hz");
    c.flag ("ahead", "Lookahead Switch", true);
    c.number ("look", "Lookahead", { 0, 15 }, 10, 1, "ms");
    c.number ("link", "Stereo Link", { 0, 100 }, 100, 0, "%");
    c.number ("only", "Sides or Middle Only", { -100, 100 }, 0, 0, "%");
    c.flag ("external", "Sidechain Input");
    c.number ("side", "Sidechain Level", { -36, 36 }, 0, 1, "dB");
    c.flag ("listen", "Hear Band");
    c.flag ("caught", "Hear Caught");
    c.flag ("removed", "Hear Removed");
    c.number ("inputbalance", "Input Balance", { -100, 100 }, 0, 0, "%");
    c.number ("outputbalance", "Output Balance", { -100, 100 }, 0, 0, "%");
    c.number ("thumps", "Thumps", { 0, 24 }, 0, 1, "dB");
    c.number ("thumpsbelow", "Thumps Below", Controls::even (50, 300), 120, 0, "Hz");
    c.number ("thumpsmargin", "Thumps Stand Out", { -12, 12 }, 0, 1, "dB");
    c.choice ("colour", "Colour of the S", { "Soft", "Balanced", "Sharp" }, 1);
    c.number ("shaping", "Shaping", { 0, 100 }, 0, 0, "%");
    c.surround();
    c.common();
    return std::move (c.all);
}

static std::vector<Preset> factory()
{
    return { { "Default", {} },
             { "Higher voice", { { "low", 6500 }, { "high", 16000 }, { "threshold", -38 }, { "range", 7 } } },
             { "Deeper voice", { { "low", 4500 }, { "high", 11000 }, { "threshold", -36 }, { "range", 7 } } },
             { "Spoken word", { { "low", 5000 }, { "high", 12000 }, { "threshold", -40 }, { "range", 6 } } },
             { "Close voice, P and S", { { "thumps", 15 }, { "range", 7 } } },
             { "Whispers and shouts", { { "mode", 2 }, { "low", 5000 }, { "high", 13000 }, { "range", 8 } } },
             { "Barely there", { { "threshold", -34 }, { "range", 4 } } },
             { "Strong, highs only", { { "cut", 1 }, { "threshold", -44 }, { "range", 14 } } },
             { "Cymbals, tamed", { { "mode", 1 }, { "cut", 1 }, { "low", 7000 }, { "high", 20000 }, { "threshold", -40 }, { "range", 6 } } },
             { "Mix, highs in the middle", { { "mode", 1 }, { "cut", 1 }, { "only", 100 }, { "low", 6000 }, { "high", 16000 }, { "threshold", -38 }, { "range", 5 } } } };
}

DeEsserProcessor::DeEsserProcessor() : Base ("De-Esser", layout(), factory(), true) {}

Settings DeEsserProcessor::settings() const
{
    Settings s;
    s.voice = pick ("mode") == 0;
    s.relative = pick ("mode") == 2;
    s.contrast = value ("contrast");
    s.cut = (Cut) pick ("cut");
    s.ahead = on ("ahead");
    s.only = getMainBusNumOutputChannels() > 1 ? value ("only") / 100 : 0;
    s.threshold = value ("threshold") > -71.95f ? value ("threshold") : -1000;
    s.range = value ("range");
    s.low = value ("low");
    s.high = value ("high");
    s.look = value ("look");
    s.link = value ("link") / 100;
    s.side = value ("side");
    s.listen = on ("listen");
    s.removed = on ("removed");
    s.caught = on ("caught");
    s.shaping = value ("shaping") / 100;
    s.colour = (Colour) pick ("colour");
    s.thumps = value ("thumps");
    s.thumpsBelow = value ("thumpsbelow");
    s.thumpsMargin = value ("thumpsmargin");
    return s;
}

double DeEsserProcessor::side (const char* id, const char* balance, int channel) const
{
    const double lean = getMainBusNumOutputChannels() > 1 ? value (balance) / 100 : 0;
    return level (id) * (1 + (channel == 0 ? -std::max (0.0, lean) : std::min (0.0, lean)));
}

// A single speaker has no sides, so it is left out as far as only the sides are worked on

Settings DeEsserProcessor::fit (Settings s, size_t pair) const
{
    const auto& pairs = speakers().pairs;
    if (pairs.size() > 1 && pairs[pair].single() && s.only < 0) s.range *= 1 + s.only;
    return s;
}

openwork::Bond::Part DeEsserProcessor::part (const Speakers::Pair& p) const
{
    const auto usual = Base::part (p);
    return p.single() && value ("only") < 0 && usual == openwork::Bond::Part::joins ? openwork::Bond::Part::alone : usual;
}

int DeEsserProcessor::update()
{
    const auto s = settings();
    for (size_t g = 0; g < engines.size(); ++g) engines[g].set (fit (s, g));
    return engines[0].latency();
}

void DeEsserProcessor::begin (double rate, int)
{
    engines.resize (std::max ((size_t) 1, speakers().pairs.size()));
    update();
    for (auto& e : engines) e.prepare (rate);
    field.begin (speakers(), 1 - std::exp (-1 / (0.005 * rate)));
    caught.prepare (rate);
    ease = 1 - std::exp (-1 / (0.005 * rate));
    for (int c = 0; c < 2; ++c)
    {
        gainIn[(size_t) c] = side ("input", "inputbalance", c);
        gainOut[(size_t) c] = side ("output", "outputbalance", c);
    }
}

void DeEsserProcessor::work (const Block& b)
{
    const bool external = on ("external");
    const double wantedIn[] { side ("input", "inputbalance", 0), side ("input", "inputbalance", 1) }, wantedOut[] { side ("output", "outputbalance", 0), side ("output", "outputbalance", 1) };
    const bool around = b.channels > 2;
    const auto together = bond();
    for (size_t g = 0; g < engines.size(); ++g) engines[g].play (around ? part (speakers().pairs[g]) : openwork::Bond::Part::joins);
    lift = level ("input");
    field.set (lift, level ("output"));
    double most = -100;
    for (int n = 0; n < b.count; ++n)
    {
        double x[2] {}, k[2] {};
        for (size_t c = 0; c < 2; ++c)
        {
            gainIn[c] += ease * (wantedIn[c] - gainIn[c]);
            gainOut[c] += ease * (wantedOut[c] - gainOut[c]);
        }
        if (around) { field.gather (b, n, gainIn, external); field.hear (k); }
        for (int c = 0; c < b.channels && ! around; ++c) { x[c] = b.audio[c][n] * gainIn[(size_t) c]; k[c] = external ? b.side[c][n] : x[c]; }
        const double* heardNow[] { k, k + 1 };
        caught.add (heardNow, juce::jmin (2, b.channels), 1);
        const auto seen = around ? DeEsser::next (engines, field.io.data(), field.key.data(), field.counts.data(), together) : engines[0].next (x, k, b.channels);
        if (around) field.scatter (b, n, gainOut);
        for (int c = 0; c < b.channels && ! around; ++c) b.audio[c][n] = x[c] * gainOut[(size_t) c];
        b.level[n] = std::max (seen.down, seen.thump);
        b.extra[n] = seen.level;
        most = juce::jmax (most, seen.level);
        ear.add ((float) seen.ear);
    }
    if (around) fell (engines);
    double even = 0;
    for (const auto& e : engines) even = std::max (even, e.evenly());
    evenly.store ((float) even, std::memory_order_relaxed);
    for (size_t i = 0; i < bandLevel.size(); ++i)
    {
        double loudest = -120, cut = 0;
        for (const auto& e : engines) { loudest = std::max (loudest, e.loud ((int) i)); cut = std::max (cut, e.sticks ((int) i)); }
        bandLevel[i].store ((float) loudest, std::memory_order_relaxed);
        bandCut[i].store ((float) cut, std::memory_order_relaxed);
    }
    loud.store (juce::jmax ((float) most, loud.load (std::memory_order_relaxed) - (float) (60.0 * b.count / speed)), std::memory_order_relaxed);
}

juce::AudioProcessorEditor* DeEsserProcessor::createEditor() { return new DeEsserEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DeEsserProcessor(); }
