#include "Editor.h"

using namespace openwork;
using namespace openwork::compressor;

static juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    Controls c;
    juce::StringArray names, colours;
    for (const auto& s : styles) names.add (s.name);
    for (const auto* t : openwork::Tone::names) colours.add (t);
    c.choice ("style", "Style", names);
    c.number ("threshold", "Threshold", { -60, 0 }, -18, 1, "dB");
    c.flag ("follow", "Follow Level");
    c.number ("ratio", "Ratio", Controls::even (1, 100), 3, 2, ":1", {}, "Inf:1");
    c.number ("knee", "Knee", { 0, 72 }, 6, 1, "dB");
    c.number ("range", "Range", { 0, 60 }, 60, 1, "dB");
    c.number ("attack", "Attack", Controls::even (0.005f, 250), 5, 2, "ms");
    c.number ("hold", "Hold", Controls::curved (0, 500, 50), 0, 1, "ms");
    c.number ("release", "Release", Controls::even (10, 2500), 100, 1, "ms");
    c.flag ("autorelease", "Auto Release");
    c.flag ("autoattack", "Auto Attack");
    c.choice ("attackshape", "Attack Shape", { "Attack as the style", "Attack straight in", "Attack rounded" });
    c.flag ("pauses", "Hold in Pauses");
    c.number ("inertia", "Inertia", { -100, 100 }, 0, 0, "%");
    c.flag ("ride", "Ride Level");
    c.number ("ridemost", "Ride At Most", { 1, 12 }, 4, 1, "dB");
    c.number ("margin", "Peak Margin", { 0, 24 }, 5, 1, "dB");
    c.number ("steady", "Steady Release", Controls::even (10, 5000), 300, 1, "ms");
    c.flag ("linger", "Long Parts Linger");
    c.number ("build", "Builds Up", Controls::even (10, 5000), 500, 0, "ms");
    c.number ("letgo", "Slow Release", Controls::even (50, 10000), 1500, 0, "ms");
    c.number ("look", "Lookahead", Controls::curved (0, 20, 3), 0, 2, "ms");
    c.choice ("source", "Listens To", { "This track", "Sidechain input", "The beat", "MIDI notes" });
    c.choice ("target", "Works On", { "Stereo", "Mid only", "Side only", "Mid turns down sides", "Sides turn down mid", "Mid and sides apart" });
    c.number ("link", "Stereo Link", { 0, 100 }, 100, 0, "%");
    c.number ("side", "Sidechain Level", { -36, 36 }, 0, 1, "dB");
    c.number ("difference", "Left Right Difference", { 0, 100 }, 100, 0, "%");
    c.number ("linkbelow", "Link Below", Controls::even (20, 2000), 20, 1, "Hz", "Off");
    c.number ("width", "Width Threshold", { -48, 12 }, -12, 1, "dB");
    juce::StringArray steps;
    for (float s : CompressorProcessor::slopes) steps.add (s > 96 ? juce::String ("Brickwall") : juce::String ((int) s) + " dB/oct");
    for (int b = 0; b < CompressorProcessor::bands; ++b)
    {
        using P = CompressorProcessor;
        const auto name = "Sidechain Band " + juce::String (b + 1) + " ";
        c.flag (P::id (b, P::used), name + "Used");
        c.flag (P::id (b, P::active), name + "On", true);
        c.choice (P::id (b, P::shape), name + "Shape", { "Bell", "Low shelf", "High shelf", "Low cut", "High cut", "Notch", "Band pass", "Tilt", "Flat tilt", "All pass" });
        c.choice (P::id (b, P::slope), name + "Slope", steps, 2);
        c.choice (P::id (b, P::place), name + "Hears", { "Stereo", "Mid", "Side" });
        c.number (P::id (b, P::frequency), name + "Frequency", Controls::even (20, 20000), 1000, 1, "Hz");
        c.number (P::id (b, P::gain), name + "Gain", { -30, 30 }, 0, 1, "dB");
        c.number (P::id (b, P::q), name + "Q", Controls::even (0.1f, 20), 1, 2, "");
        juce::StringArray groups;
        for (int g = 0; g < Speakers::groups; ++g) groups.add (Speakers::groupName (g));
        c.choice (P::id (b, P::reach), name + "Speakers", groups);
    }
    c.flag ("listen", "Hear Sidechain");
    c.choice ("beat", "Beat Interval", { "4 beats", "2 beats", "1 beat", "1/2 beat", "1/4 beat" }, 2);
    c.number ("only", "Only That Part", { 0, 100 }, 100, 0, "%");
    c.number ("speed", "Beat Speed", Controls::even (50, 200), 100, 0, "%");
    c.number ("shift", "Beat Shift", { -50, 50 }, 0, 0, "%");
    c.number ("length", "Beat Length", { 1, 100 }, 10, 0, "%");
    c.choice ("colour", "Colour", colours);
    c.number ("drive", "Drive", { -12, 24 }, 0, 1, "dB");
    c.flag ("first", "Colour First");
    c.flag ("grows", "Colour Grows");
    c.choice ("relief", "Spare", { "Spares nothing", "Spares the lows", "Spares around a pitch", "Spares the highs" });
    c.number ("reliefhz", "Spare Frequency", Controls::even (20, 20000), 120, 1, "Hz");
    c.number ("reliefshare", "Spare Amount", { 0, 100 }, 50, 0, "%");
    c.number ("places", "By Frequency", { 0, 100 }, 0, 0, "%");
    c.choice ("room", "Lookahead Delay", { "Delay as needed", "No lookahead", "1 ms of delay", "5 ms of delay", "20 ms of delay" });
    c.choice ("over", "Oversampling", { "No oversampling", "2x oversampling", "4x oversampling", "8x oversampling", "16x oversampling", "32x oversampling" });
    c.number ("input", "Input", { -36, 36 }, 0, 1, "dB");
    c.number ("depth", "Depth", { 0, 200 }, 100, 0, "%");
    c.number ("makeup", "Makeup", { -36, 36 }, 0, 1, "dB");
    c.flag ("autogain", "Auto Gain");
    c.number ("mix", "Mix", { 0, 100 }, 100, 0, "%");
    c.number ("dry", "Dry", { -36, 12 }, -36, 1, "dB", "Off");
    c.number ("inputbalance", "Input Balance", { -100, 100 }, 0, 0, "%");
    c.number ("wetbalance", "Mid Side Balance", { -100, 100 }, 0, 0, "%");
    c.number ("output", "Output", { -36, 36 }, 0, 1, "dB");
    c.number ("outputbalance", "Output Balance", { -100, 100 }, 0, 0, "%");
    c.flag ("removed", "Hear Removed");
    c.surround();
    c.flag ("bypass", "Bypass");
    return std::move (c.all);
}

juce::String CompressorProcessor::id (int band, Field f)
{
    static const char* names[] { "used", "active", "shape", "slope", "place", "hz", "gain", "q", "reach" };
    return prefix (band) + names[f];
}

static std::vector<std::pair<juce::String, float>> bandOf (int band, eq::Shape shape, float hz, float gain, float q)
{
    using P = CompressorProcessor;
    return { { P::id (band, P::used), 1 }, { P::id (band, P::shape), (float) shape }, { P::id (band, P::frequency), hz }, { P::id (band, P::gain), gain }, { P::id (band, P::q), q } };
}

static void renew (juce::ValueTree& t)
{
    const auto take = [&t] (const char* id, float otherwise)
    {
        auto child = t.getChildWithProperty ("id", id);
        if (! child.isValid()) return otherwise;
        const float v = child.getProperty ("value", otherwise);
        t.removeChild (child, nullptr);
        return v;
    };
    const float low = take ("lowcut", 10), high = take ("highcut", 22000), hz = take ("bellhz", 1000), gain = take ("bellgain", 0), q = take ("bellq", 1);
    int band = 0;
    const auto add = [&] (eq::Shape shape, float at, float by, float width)
    {
        for (const auto& [id, v] : bandOf (band, shape, juce::jlimit (20.0f, 20000.0f, at), by, width))
        {
            auto child = t.getChildWithProperty ("id", id);
            if (! child.isValid())
            {
                child = juce::ValueTree ("PARAM");
                child.setProperty ("id", id, nullptr);
                t.appendChild (child, nullptr);
            }
            child.setProperty ("value", v, nullptr);
        }
        ++band;
    };
    if (low > 10.5f) add (eq::Shape::lowCut, low, 0, 0.7071f);
    if (std::abs (gain) > 0.05f) add (eq::Shape::bell, hz, gain, q);
    if (high < 21000) add (eq::Shape::highCut, high, 0, 0.7071f);
}

static Preset filtered (const char* name, float lowCut, std::vector<std::pair<juce::String, float>> values)
{
    for (auto& v : bandOf (0, eq::Shape::lowCut, lowCut, 0, 0.7071f)) values.push_back (std::move (v));
    return { name, std::move (values) };
}

static std::vector<Preset> factory()
{
    return { { "Default", {} },
             filtered ("Lead vocal", 90, { { "style", 7 }, { "threshold", -26 }, { "ratio", 3 }, { "attack", 6 }, { "release", 90 }, { "autorelease", 1 }, { "autogain", 1 } }),
             filtered ("Spoken word", 100, { { "style", 2 }, { "threshold", -24 }, { "ratio", 4 }, { "knee", 12 }, { "attack", 8 }, { "release", 180 }, { "follow", 1 }, { "autogain", 1 } }),
             { "Drum bus punch", { { "style", 3 }, { "threshold", -20 }, { "ratio", 4 }, { "attack", 25 }, { "release", 120 }, { "autogain", 1 } } },
             { "Crushed drums in parallel", { { "style", 0 }, { "threshold", -36 }, { "ratio", 10 }, { "attack", 1 }, { "release", 60 }, { "mix", 40 }, { "makeup", 10 }, { "colour", 1 }, { "drive", 6 }, { "over", 2 } } },
             { "Snare snap", { { "style", 3 }, { "threshold", -18 }, { "ratio", 5 }, { "attack", 12 }, { "release", 80 }, { "range", 10 }, { "autogain", 1 } } },
             { "Bass, steady", { { "style", 5 }, { "threshold", -26 }, { "ratio", 4 }, { "attack", 15 }, { "release", 150 }, { "colour", 2 }, { "over", 1 }, { "autogain", 1 } } },
             filtered ("Acoustic guitar", 120, { { "style", 1 }, { "threshold", -22 }, { "ratio", 2.5f }, { "knee", 12 }, { "attack", 12 }, { "release", 140 }, { "autogain", 1 } }),
             filtered ("Mix bus glue", 100, { { "style", 4 }, { "threshold", -18 }, { "ratio", 2 }, { "attack", 30 }, { "release", 150 }, { "autorelease", 1 }, { "autogain", 1 } }),
             filtered ("Master, barely there", 80, { { "style", 8 }, { "threshold", -24 }, { "ratio", 1.4f }, { "knee", 24 }, { "attack", 40 }, { "release", 250 }, { "look", 1 } }),
             { "Bring up the quiet parts", { { "style", 10 }, { "threshold", -28 }, { "ratio", 2 }, { "range", 8 }, { "attack", 10 }, { "release", 200 } } },
             { "Duck to the beat", { { "style", 0 }, { "source", 2 }, { "threshold", -18 }, { "ratio", 4 }, { "attack", 1 }, { "release", 220 }, { "length", 8 } } },
             { "Duck to the sidechain", { { "style", 0 }, { "source", 1 }, { "threshold", -30 }, { "ratio", 4 }, { "attack", 2 }, { "release", 180 }, { "range", 12 } } } };
}

CompressorProcessor::CompressorProcessor() : Base ("Compressor", layout(), factory(), true, renew)
{
    bandsAre (prefix (0), prefix (1));
    for (int b = 0; b < bands; ++b)
    {
        library.hang (prefix (b), id (b, used));
        for (int f = 0; f < fields; ++f) raw[(size_t) b][(size_t) f] = tree.getRawParameterValue (id (b, (Field) f));
    }
}

eq::Band CompressorProcessor::band (int i) const
{
    eq::Band b;
    b.on = value (i, used) > 0.5f && value (i, active) > 0.5f;
    b.shape = (eq::Shape) juce::jlimit (0, 9, (int) value (i, shape));
    constexpr eq::Place places[] { eq::Place::stereo, eq::Place::mid, eq::Place::side };
    b.place = places[juce::jlimit (0, 2, (int) value (i, place))];
    if (getMainBusNumOutputChannels() == 1)
    {
        b.on = b.on && b.place != eq::Place::side;
        b.place = eq::Place::stereo;
    }
    const float step = slopes[(size_t) juce::jlimit (0, (int) slopes.size() - 1, (int) value (i, slope))];
    b.order = step > 96 ? eq::brickwall : step / 6;
    b.frequency = value (i, frequency);
    b.gain = value (i, gain);
    b.q = value (i, q);
    return b;
}

Settings CompressorProcessor::settings() const
{
    Settings s;
    s.style = styles[(size_t) juce::jlimit (0, (int) styles.size() - 1, (int) value ("style"))].style;
    s.threshold = value ("threshold");
    s.follow = on ("follow") && value ("source") < 1.5f;
    s.ratio = value ("ratio");
    s.knee = value ("knee");
    s.range = value ("range");
    s.attack = value ("attack");
    s.hold = value ("hold");
    s.release = value ("release");
    s.autoRelease = on ("autorelease");
    s.look = value ("look");
    s.target = (Target) juce::jlimit (0, 5, (int) value ("target"));
    s.link = value ("link") / 100;
    s.side = value ("side");
    s.filtered = value ("source") < 1.5f;
    s.difference = value ("difference") / 100;
    s.linkBelow = value ("linkbelow") > 20.5f ? value ("linkbelow") : 0;
    s.widthThreshold = value ("width");
    for (int i = 0; i < bands; ++i) s.bands[(size_t) i] = band (i);
    s.listen = on ("listen") && s.filtered;
    s.colour = (int) value ("colour");
    s.drive = value ("drive");
    s.colourFirst = on ("first");
    s.oversample = (int) value ("over");
    s.room = (int) value ("room") - 1;
    s.input = value ("input");
    s.depth = value ("depth") / 100;
    s.makeup = value ("makeup");
    s.autoGain = on ("autogain");
    s.mix = value ("mix") / 100;
    s.output = value ("output");
    s.removed = on ("removed");
    s.dry = value ("dry") > -35.95f ? value ("dry") : -100;
    s.inputBalance = value ("inputbalance") / 100;
    s.wetBalance = value ("wetbalance") / 100;
    s.outputBalance = value ("outputbalance") / 100;
    s.autoAttack = on ("autoattack");
    s.attackShape = pick ("attackshape");
    s.pauses = on ("pauses");
    s.inertia = value ("inertia") / 100;
    s.ride = on ("ride");
    s.rideMost = value ("ridemost");
    s.rideKey = pick ("source") == own;
    s.margin = value ("margin");
    s.steady = value ("steady");
    s.colourGrows = on ("grows");
    s.only = value ("only") / 100;
    s.linger = on ("linger");
    s.build = value ("build");
    s.letGo = value ("letgo");
    s.relief = pick ("relief");
    s.reliefHz = value ("reliefhz");
    s.reliefShare = value ("reliefshare") / 100;
    s.places = value ("places") / 100;
    return s;
}

// A single speaker has no sides and no balance

static bool sidesOnly (Target t) { return t == Target::side || t == Target::midToSide; }

Settings CompressorProcessor::fit (Settings s, size_t pair) const
{
    const auto& pairs = speakers().pairs;
    if (pairs.size() < 2) return s;
    for (int i = 0; i < bands; ++i) s.bands[(size_t) i].on = s.bands[(size_t) i].on && Speakers::covers ((int) value (i, reach), pairs[pair]);
    if (! pairs[pair].single()) return s;
    s.inputBalance = s.outputBalance = s.wetBalance = 0;
    if (sidesOnly (s.target)) { s.depth *= 1 - s.only; s.makeup *= 1 - s.only; }
    return s;
}

openwork::Bond::Part CompressorProcessor::part (const Speakers::Pair& p) const
{
    const auto usual = Base::part (p);
    return p.single() && usual == openwork::Bond::Part::joins && sidesOnly ((Target) pick ("target")) ? openwork::Bond::Part::alone : usual;
}

int CompressorProcessor::update()
{
    const auto s = running();
    for (size_t g = 0; g < engines.size(); ++g) engines[g].set (fit (s, g));
    return engines[0].latency();
}

void CompressorProcessor::begin (double rate, int block)
{
    if (const auto wanted = std::max ((size_t) 1, speakers().pairs.size()); engines.size() != wanted) engines = std::vector<openwork::compressor::Compressor> (wanted);
    middle.assign ((size_t) block, 0);
    for (auto& v : key) v.assign ((size_t) block, 0);
    update();
    for (auto& e : engines) e.prepare (rate);
    caught.prepare (rate);
    held = {};
    loudest = 0;
}

void CompressorProcessor::work (const Block& b)
{
    const bool around = b.channels > 2;
    if (! around) caught.add (b.audio, b.channels, b.count);
    else
    {
        for (int c = 0; c < 2; ++c) std::copy_n (b.audio[c], b.count, key[(size_t) c].begin());
        for (const auto& p : speakers().pairs)
            if (p.row == Speakers::centre)
                for (auto& k : key) for (int i = 0; i < b.count; ++i) k[(size_t) i] += b.audio[p.a][i];
        const double* heardNow[] { key[0].data(), key[1].data() };
        caught.add (heardNow, 2, b.count);
    }
    constexpr double beats[] { 4, 2, 1, 0.5, 0.25 };
    const int source = pick ("source");
    const double each = beats[juce::jlimit (0, 4, pick ("beat"))] * 100 / value ("speed"), from = b.clock.beat / each - value ("shift") / 100, step = b.clock.step / each, length = value ("length") / 100;
    if (source == own && ! around)
        for (int c = 0; c < b.channels; ++c) std::copy_n (b.audio[c], b.count, key[(size_t) c].begin());
    if (source == beat || source == notes)
    {
        auto note = b.midi.findNextSamplePosition (b.offset);
        for (int i = 0; i < b.count; ++i)
        {
            double trigger = 0;
            if (source == beat && b.clock.running) trigger = (from + step * i) - std::floor (from + step * i) < length ? 1 : 0;
            if (source == notes)
            {
                for (; note != b.midi.cend() && (*note).samplePosition <= b.offset + i; ++note)
                {
                    const auto m = (*note).getMessage();
                    if (m.isNoteOn()) held[(size_t) m.getNoteNumber()] = m.getFloatVelocity();
                    else if (m.isNoteOff()) held[(size_t) m.getNoteNumber()] = 0;
                    else if (m.isAllNotesOff() || m.isAllSoundOff()) held = {};
                    loudest = *std::max_element (held.begin(), held.end());
                }
                trigger = loudest;
            }
            for (auto& k : key) k[(size_t) i] = trigger;
        }
    }
    const double* inner[] { key[0].data(), key[1].data() };
    double top = -100, wide = -100, sides = 0;
    const double fall = 200 / speed;
    const auto watch = [&] (int i, const Compressor::Seen& seen)
    {
        b.level[i] = seen.down;
        b.extra[i] = trigger = juce::jmax (-100.0, seen.level, trigger - fall);
        top = juce::jmax (top, (double) seen.level);
        wide = juce::jmax (wide, seen.width);
        if (std::abs (seen.side) > std::abs (sides)) sides = seen.side;
        keyBefore.add ((float) seen.raw);
        keyAfter.add ((float) seen.key);
    };
    if (! around) engines[0].process (b.audio, source == input ? b.side : inner, b.channels, b.count, watch);
    else
    {
        const auto& pairs = speakers().pairs;
        std::array<Compressor::Pointers, Speakers::most> audio {};
        std::array<Compressor::Readers, Speakers::most> from {};
        std::array<int, Speakers::most> counts {};
        std::array<Compressor*, Speakers::most> list {};
        const double* const* outer = source == input ? b.side : inner;
        for (int i = 0; i < b.count; ++i) middle[(size_t) i] = (outer[0][i] + outer[1][i]) / 2;
        for (size_t g = 0; g < pairs.size(); ++g)
        {
            const auto& p = pairs[g];
            engines[g].play (part (p));
            list[g] = &engines[g];
            counts[g] = p.count();
            audio[g] = { b.audio[p.a], p.single() ? nullptr : b.audio[p.b] };
            from[g] = source == own ? Compressor::Readers { audio[g][0], audio[g][1] } : p.single() ? Compressor::Readers { middle.data(), nullptr } : Compressor::Readers { outer[0], outer[1] };
        }
        Compressor::process ({ list.data(), pairs.size() }, audio.data(), from.data(), counts.data(), bond(), b.count, watch);
        fell (engines);
    }
    tell();
    heard.store (juce::jmax ((float) top, heard.load (std::memory_order_relaxed) - (float) (60.0 * b.count / speed)), std::memory_order_relaxed);
    double back = 0;
    for (const auto& e : engines) back = std::max (back, e.recovery());
    recovery.store ((float) back, std::memory_order_relaxed);
    width.store ((float) wide, std::memory_order_relaxed);
    sideDown.store ((float) sides, std::memory_order_relaxed);
    threshold.store ((float) engines[0].effectiveThreshold(), std::memory_order_relaxed);
}

void CompressorProcessor::tell()
{
    const auto* first = engines[0].places();
    placeDelay.store (first ? (float) (1000 * first->latency() / speed) : 0, std::memory_order_relaxed);
    if (first == nullptr) return;
    for (size_t i = 0; i < points; ++i)
    {
        const double at = juce::jlimit (0.0, first->bins() - 1.001, placeHertz (i) / first->hertz (1));
        const int bin = (int) at;
        double loud = 0, down = 0;
        for (const auto& e : engines)
        {
            const auto* s = e.places();
            if (s == nullptr) continue;
            const auto between = [&] (double low, double high) { return low + (at - bin) * (high - low); };
            loud = std::max (loud, between (s->level (bin), s->level (bin + 1)));
            down = std::max (down, e.fell() * between (s->shown (bin), s->shown (bin + 1)));
        }
        placeLevel[i].store ((float) (10 * std::log10 (loud + 1e-10)), std::memory_order_relaxed);
        placeTaken[i].store ((float) down, std::memory_order_relaxed);
    }
}

juce::AudioProcessorEditor* CompressorProcessor::createEditor() { return new CompressorEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CompressorProcessor(); }
