#include "Editor.h"
#include "SpeakerData.h"

using namespace openwork::space;

static constexpr const char* moves[] { "turn", "open", "height", "size", "distance", "level", "delay" };

juce::StringArray SpaceProcessor::formatNames()
{
    juce::StringArray all;
    for (int i = 0; i < formats; ++i) all.add (openwork::space::name (i));
    return all;
}

static juce::AudioProcessorValueTreeState::ParameterLayout parameters()
{
    Controls c;
    juce::StringArray in { "As the track" }, out { "Automatic" };
    in.addArray (SpaceProcessor::formatNames());
    out.addArray (SpaceProcessor::formatNames());
    c.choice ("input", "Input", in);
    c.choice ("target", "Loudspeakers", out);
    c.choice ("hear", "Hear", { "Automatic", "Speakers", "Headphones", "Stereo", "Mono", "5.1" });
    c.number ("centre", "Centre", { 0, 100 }, 50, 0, "%");
    c.number ("around", "Around", { 0, 100 }, 60, 0, "%");
    c.number ("above", "Above", { 0, 100 }, 50, 0, "%");
    c.number ("wides", "Wides", { 0, 100 }, 40, 0, "%");
    c.number ("soft", "Softness", { 0, 100 }, 40, 0, "%");
    c.number ("late", "Lateness", { 0, 40 }, 12, 0, "ms");
    c.number ("lowest", "Bass to LFE", { -40, 0 }, -40, 0, "dB", "Off");
    c.number ("room", "Room", { 0, 150 }, 100, 0, "%");
    c.number ("foldcentre", "Fold Centre", { -24, 0 }, -3, 1, "dB", "Off");
    c.number ("foldaround", "Fold Surrounds", { -24, 0 }, -3, 1, "dB", "Off");
    c.number ("foldabove", "Fold Tops", { -24, 0 }, -3, 1, "dB", "Off");
    c.number ("foldbass", "Fold LFE", { -24, 0 }, -24, 1, "dB", "Off");
    c.flag ("even", "Equally Loud");
    const auto degree = juce::String::charToString (0xb0);
    for (int k = 0; k < SpaceProcessor::movable; ++k)
    {
        const auto name = juce::String (kindName (k)) + " ";
        const auto h = home (k);
        c.number (SpaceProcessor::id (k, "turn"), name + "Turn", { -180, 180 }, 0, 0, degree);
        c.number (SpaceProcessor::id (k, "open"), name + "Opening", { 0, 180 }, (float) h.open, 0, degree);
        c.number (SpaceProcessor::id (k, "height"), name + "Height", { 0, 90 }, (float) h.height, 0, degree);
        c.number (SpaceProcessor::id (k, "size"), name + "Size", { 0, 100 }, 0, 0, "%");
        c.number (SpaceProcessor::id (k, "distance"), name + "Distance", Controls::curved (0.5f, 4, 1.5f), 1, 2, "x");
        c.number (SpaceProcessor::id (k, "level"), name + "Level", { -40, 12 }, 0, 1, "dB", "Off");
        c.number (SpaceProcessor::id (k, "delay"), name + "Delay", { 0, 100 }, 0, 1, "ms");
    }
    c.common();
    return std::move (c.all);
}

static std::vector<Preset> factory()
{
    const auto f = [] (int format) { return (float) (format + 1); };
    const auto k = [] (int kind, const char* what) { return SpaceProcessor::id (kind, what); };
    return { { "Default", {} },
             { "Stereo to 5.1, natural", { { "target", f (fiveOne) }, { "around", 45 }, { "centre", 35 } }, "From stereo" },
             { "Stereo to 5.1, large hall", { { "target", f (fiveOne) }, { "around", 85 }, { "centre", 25 }, { "late", 20 }, { "soft", 55 } }, "From stereo" },
             { "Stereo to 7.1.4", { { "target", f (sevenOneFour) } }, "From stereo" },
             { "Stereo to 9.1.6", { { "target", f (nineOneSix) } }, "From stereo" },
             { "Phantom centre stays", { { "target", f (fiveOne) }, { "centre", 0 } }, "From stereo" },
             { "5.1 on headphones", { { "target", f (fiveOne) }, { "hear", 2 } }, "Headphones" },
             { "7.1.4 on headphones", { { "target", f (sevenOneFour) }, { "hear", 2 } }, "Headphones" },
             { "9.1.6 on headphones", { { "target", f (nineOneSix) }, { "hear", 2 } }, "Headphones" },
             { "Two speakers on headphones", { { "target", f (stereo) }, { "hear", 2 } }, "Headphones" },
             { "Down to 5.1", { { "target", f (fiveOne) }, { "hear", 1 } }, "Fold down" },
             { "Down to stereo", { { "target", f (stereo) }, { "hear", 1 } }, "Fold down" },
             { "Down to mono", { { "target", f (mono) }, { "hear", 1 } }, "Fold down" },
             { "Choir behind you", { { "target", f (fiveOne) }, { k (fronts, "turn"), 180 }, { k (fronts, "open"), 50 }, { "around", 0 } }, "Placed" },
             { "High and wide", { { "target", f (sevenOneFour) }, { k (fronts, "height"), 40 }, { k (fronts, "open"), 50 }, { k (fronts, "size"), 25 } }, "Placed" } };
}

SpaceProcessor::SpaceProcessor() : Base ("Space", parameters(), factory(), false)
{
    for (int k = 0; k < movable; ++k)
        for (size_t i = 0; i < 7; ++i) knobs[(size_t) k].at[i] = tree.getRawParameterValue (id (k, moves[i]));
}

static int spotOf (const Speakers& s, const Place& p)
{
    for (const auto& pair : s.pairs)
    {
        if ((int) pair.row != (int) (p.row == front ? Speakers::front : p.row == centre ? Speakers::centre : p.row == wide ? Speakers::wide : p.row == sides ? Speakers::sides : p.row == rear ? Speakers::rear : p.row == tops ? Speakers::tops : Speakers::lfe)) continue;
        if (std::abs (pair.azimuth - std::abs (p.azimuth)) > 1 || std::abs (pair.elevation - p.height) > 1) continue;
        return p.azimuth < 0 ? pair.b : pair.a;
    }
    return -1;
}

int SpaceProcessor::formatOf (const juce::AudioChannelSet& set)
{
    if (set.size() <= 1) return mono;
    if (set.size() == 2) return stereo;
    const auto s = Speakers::of (set);
    int best = stereo;
    for (int f = lcr; f < known; ++f)
    {
        const auto& l = layout (f);
        if ((int) l.size() > set.size()) continue;
        if ((int) l.size() == set.size() && std::all_of (l.begin(), l.end(), [&s] (const Place& p) { return spotOf (s, p) >= 0; })) return f;
        if (l.size() > layout (best).size()) best = f;
    }
    return best;
}

// The channels of the track in the order of the layout. Any other layout than that of the track goes in the usual order

std::array<int, openwork::space::most> SpaceProcessor::order (const juce::AudioChannelSet& set, int format)
{
    std::array<int, openwork::space::most> all;
    for (int i = 0; i < openwork::space::most; ++i) all[(size_t) i] = i;
    const auto& l = layout (format);
    if (set.size() < 3 || (int) l.size() != set.size()) return all;
    const auto s = Speakers::of (set);
    std::array<int, openwork::space::most> found = all;
    for (size_t i = 0; i < l.size(); ++i)
    {
        const int at = spotOf (s, l[i]);
        if (at < 0) return all;
        found[i] = at;
    }
    return found;
}

void SpaceProcessor::begin (double rate, int block)
{
    for (auto& c : check) c.assign ((size_t) block, 0);
    inSet = getChannelLayoutOfBus (true, 0);
    outSet = getChannelLayoutOfBus (false, 0);
    inTrack = formatOf (inSet);
    outTrack = formatOf (outSet);
    engine.prepare (rate, SpeakerData::speakers_bin, (size_t) SpeakerData::speakers_binSize);
}

void SpaceProcessor::resolve()
{
    const int in = pick ("input"), to = pick ("target"), ear = pick ("hear"), width = outSet.size();
    inNow = in > 0 ? in - 1 : inTrack;
    targetNow = to > 0 ? to - 1 : width == 2 ? (int) fiveOne : outTrack;
    const int needs = (int) layout (targetNow).size();
    hearNow = ear > 0 ? ear - 1 : needs <= width ? (int) aloud : width < 2 ? (int) asMono : (int) phones;
}

int SpaceProcessor::update()
{
    resolve();
    Settings s;
    s.input = inNow;
    s.target = targetNow;
    s.hear = hearNow;
    s.centre = value ("centre") / 100;
    s.around = value ("around") / 100;
    s.above = value ("above") / 100;
    s.wideness = value ("wides") / 100;
    s.soft = value ("soft") / 100;
    s.late = value ("late");
    s.lowest = value ("lowest") <= -39.9f ? -200 : value ("lowest");
    s.room = value ("room") / 100;
    const auto fold = [this] (const char* what) { const float v = value (what); return v <= -23.95f ? -200.0 : (double) v; };
    s.fold = { fold ("foldcentre"), fold ("foldaround"), fold ("foldabove"), fold ("foldbass") };
    if (s.fold.centre == -3) s.fold.centre = -3.0103;
    if (s.fold.around == -3) s.fold.around = -3.0103;
    if (s.fold.above == -3) s.fold.above = -3.0103;
    s.even = on ("even");
    s.output = value ("output");
    for (size_t k = 0; k < (size_t) movable; ++k)
    {
        const auto at = [&] (size_t i) { return (double) knobs[k].at[i]->load (std::memory_order_relaxed); };
        s.poses[k] = { at (0), at (1), at (2), at (3) / 100, at (4), at (5) <= -39.9 ? -200 : at (5), at (6) };
        if (s.poses[k].size < 0.005) s.poses[k].size = 0;
    }
    outputsNow = Space::outputs (s);
    engine.set (s);
    return engine.latency();
}

void SpaceProcessor::work (const Block& b)
{
    inOrder = order (inSet, inNow);
    const auto heardAs = hearNow == aloud ? targetNow.load() : hearNow == asFive ? (int) fiveOne : (int) stereo;
    outOrder = order (outSet, heardAs);
    std::array<const double*, openwork::space::most> in {};
    std::array<double*, openwork::space::most> out {};
    const int ins = juce::jmin (b.channels, juce::jmax (1, inSet.size()));
    for (int c = 0; c < b.channels; ++c)
    {
        in[(size_t) c] = b.audio[inOrder[(size_t) c] < b.channels ? inOrder[(size_t) c] : c];
        out[(size_t) c] = b.audio[outOrder[(size_t) c] < b.channels ? outOrder[(size_t) c] : c];
    }
    double* four[4];
    for (size_t i = 0; i < 4; ++i) four[i] = check[i].data();
    engine.process (in.data(), ins, out.data(), b.channels, b.count, four);
    for (size_t i = 0; i < 4; ++i) for (int s = 0; s < b.count; ++s) taps[i].add ((float) check[i][(size_t) s]);
    for (size_t i = 0; i < openwork::space::most; ++i)
        if (const float v = engine.levels()[i]; v > lights[i].load (std::memory_order_relaxed)) lights[i].store (v, std::memory_order_relaxed);
}

juce::AudioProcessorEditor* SpaceProcessor::createEditor() { return new SpaceEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SpaceProcessor(); }
