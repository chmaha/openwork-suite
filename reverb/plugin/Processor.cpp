#include "Editor.h"
#include "Presets.h"

using namespace openwork;

const std::array<ReverbProcessor::Tilt, 10> ReverbProcessor::tilts {{
    { "decay", "Decay", "How long the reverb lasts" }, { "distance", "Distance", "How far away the sound seems" }, { "mix", "Mix", "How much reverb is heard. The original sound stays as it is" },
    { "width", "Width", "How wide each pair of speakers sounds" }, { "predelay", "Predelay", "How late the reverb starts" }, { "build", "Build-up", "How slowly the reverb swells" },
    { "brightness", "Brightness", "How bright the reverb is" }, { "body", "Body", "How full quiet parts of the reverb are" }, { "ducking", "Ducking", "How far the reverb goes down while the sound plays" },
    { "movement", "Movement", "How much the reverb drifts" } }};

static bool paired (int row) { return row != Speakers::centre && row != Speakers::lfe; }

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
    c.number ("beatscale", "Predelay Note Length", Controls::even (50, 200), 100, 0, "%");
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
    c.number ("outputbalance", "Output Balance", { -100, 100 }, 0, 0, "%");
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
            juce::StringArray groups;
            for (int k = 0; k < Speakers::groups; ++k) groups.add (Speakers::groupName (k));
            c.choice (id (ReverbProcessor::reach), name + "Speakers", groups);
        }
    for (const auto& t : ReverbProcessor::tilts) c.number (juce::String ("tilt_") + t.id, juce::String (t.name) + " Front to Rear", { -100, 100 }, 0, 0, "%");
    c.number ("share", "Share Between Pairs", { 0, 200 }, 100, 0, "%");
    for (int r = 0; r < Speakers::rows; ++r)
    {
        const auto row = (Speakers::Row) r;
        const auto name = juce::String (Speakers::names[r]) + " Speakers ";
        c.number (ReverbProcessor::rowId (row, "level"), name + "Reverb Level", { -60, 12 }, row == Speakers::lfe ? -60 : 0, 1, "dB", "Off");
        c.number (ReverbProcessor::rowId (row, "delay"), name + "Reverb Delay", Controls::curved (0, 200, 40), 0, 1, "ms");
        if (paired (r)) c.number (ReverbProcessor::rowId (row, "width"), name + "Reverb Width", { 0, 200 }, 100, 0, "%");
    }
    c.common();
    return std::move (c.all);
}

juce::String ReverbProcessor::id (int graph, int band, Field f)
{
    static const char* names[] { "on", "shape", "freq", "amount", "q", "off", "slope", "place", "speakers" };
    return (graph == 0 ? "d" : "t") + juce::String (band + 1) + "_" + names[f];
}

ReverbProcessor::ReverbProcessor() : Base ("Reverb", layout(), reverbPresets(), false)
{
    shareRaw = tree.getRawParameterValue ("share");
    static_assert (std::tuple_size_v<decltype (tiltRaw)> == std::tuple_size_v<decltype (tilts)>);
    for (size_t i = 0; i < tilts.size(); ++i) tiltRaw[i] = tree.getRawParameterValue (juce::String ("tilt_") + tilts[i].id);
    for (int r = 0; r < Speakers::rows; ++r)
        for (size_t k = 0; k < 3; ++k) rowRaw[(size_t) r][k] = tree.getRawParameterValue (rowId ((Speakers::Row) r, std::array { "level", "delay", "width" }[k]));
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

bool ReverbProcessor::shows (int g, int i) const
{
    return Speakers::covers (group (g, i), speakers().lead (watching()));
}

reverb::Settings ReverbProcessor::settings() const
{
    auto s = plain();
    for (int i = 0; i < bands; ++i)
    {
        s.times[(size_t) i].on = s.times[(size_t) i].on && shows (time, i);
        s.tones[(size_t) i].on = s.tones[(size_t) i].on && shows (tone, i);
    }
    return s;
}

juce::String ReverbProcessor::rowId (Speakers::Row r, const char* what) { return juce::String (Speakers::names[r]).toLowerCase() + "_" + what; }

// How far each pair is to the rear, from -1 to 1. The speakers furthest back count as the rear

std::vector<double> ReverbProcessor::towards() const
{
    std::vector<double> all;
    const auto& pairs = speakers().pairs;
    for (const auto& p : pairs)
    {
        double front = 0, rear = 0;
        for (const auto& q : pairs)
        {
            if (q.row == Speakers::lfe || (q.elevation > 0) != (p.elevation > 0)) continue;
            const double back = -std::cos (juce::degreesToRadians (q.azimuth));
            front = std::max (front, q.row == Speakers::centre ? 0.0 : -back);
            rear = std::max (rear, back);
        }
        const double back = -std::cos (juce::degreesToRadians (p.azimuth));
        all.push_back (p.row == Speakers::lfe || p.elevation > 60 || rear < 0.1 || front < 0.1 ? 0 : std::abs (back) < 0.05 ? 0 : juce::jlimit (-1.0, 1.0, back / (back > 0 ? rear : front)));
    }
    return all;
}

reverb::Settings ReverbProcessor::settings (const Speakers::Pair& p, double toward) const
{
    auto s = plain();
    for (int i = 0; i < bands; ++i)
    {
        s.times[(size_t) i].on = s.times[(size_t) i].on && Speakers::covers (group (time, i), p);
        s.tones[(size_t) i].on = s.tones[(size_t) i].on && Speakers::covers (group (tone, i), p);
    }
    if (! speakers().surround()) return s;
    std::array<double, tilts.size()> more;
    for (size_t i = 0; i < more.size(); ++i) more[i] = toward * tiltRaw[i]->load (std::memory_order_relaxed) / 100;
    const auto& row = rowRaw[(size_t) p.row];
    const float level = *row[0];
    s.decay = juce::jlimit (0.1, 40.0, s.decay * std::pow (2.5, more[0]));
    s.distance = juce::jlimit (0.0, 1.0, s.distance + more[1] / 2);
    s.trim = level <= -59.95f ? 0 : juce::Decibels::decibelsToGain ((double) level) * (more[2] < 0 ? 1 + more[2] : std::pow (2, more[2] / 2));
    s.width = juce::jlimit (0.0, 1.2, s.width * (1 + more[3]) * (row[2] != nullptr ? row[2]->load() / 100 : 1));
    s.predelay = juce::jlimit (0.0, 1500.0, more[4] < 0 ? s.predelay * (1 + more[4]) : s.predelay + more[4] * std::max (100.0, s.predelay)) + *row[1];
    s.build = juce::jlimit (-1.0, 1.0, s.build + more[5]);
    s.brightness = juce::jlimit (-1.0, 1.0, s.brightness + more[6]);
    s.body = juce::jlimit (-1.0, 1.0, s.body + more[7]);
    s.ducking = juce::jlimit (0.0, 60.0, s.ducking * (1 + more[8]));
    s.movement = more[9] < 0 ? s.movement * (1 + more[9]) : s.movement + more[9] * (1 - s.movement);
    s.idle = s.trim <= 0;
    if (p.single()) s.lean = 0;
    return s;
}

reverb::Settings ReverbProcessor::plain() const
{
    reverb::Settings s;
    const auto length = [this] (const char* note) { return 60000 / tempo.load() * beats[(size_t) pick (note)]; };
    s.style = (reverb::Style) pick ("style");
    s.decay = value ("decay");
    s.pace = value ("rate") / 100;
    s.focus = value ("focus") / 100;
    s.distance = value ("distance") / 100;
    s.build = value ("build") / 100;
    s.predelay = Base::on ("sync") ? length ("beat") * value ("beatscale") / 100 : value ("predelay");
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
    if (Base::on ("freeze")) return 3600;
    double most = 0;
    const auto toward = towards();
    for (size_t k = 0; k < toward.size(); ++k)
    {
        const auto s = settings (speakers().pairs[k], toward[k]);
        if (s.idle) continue;
        reverb::Shape shape;
        shape.set (s, speed);
        double longest = 0;
        for (double hz = 20; hz < 20000; hz *= 1.15) longest = std::max (longest, shape.seconds (hz));
        most = std::max (most, s.predelay / 1000 + 1.5 * longest);
    }
    return most;
}

void ReverbProcessor::begin (double rate, int block)
{
    seen.assign ((size_t) block, 0);
    const auto toward = towards();
    voices.clear();
    for (size_t k = 0; k < toward.size(); ++k)
    {
        auto& v = *voices.emplace_back (std::make_unique<Voice>());
        v.pair = speakers().pairs[k];
        v.toward = toward[k];
        if (v.pair.single()) v.twin.assign ((size_t) block, 0);
        v.engine.set (settings (v.pair, v.toward));
        v.engine.prepare (rate, (int) k);
    }
    halls.prepare (rate);
    caught.prepare (rate);
}

void ReverbProcessor::work (const Block& b)
{
    tempo = b.clock.tempo;
    caught.add (b.audio, b.channels, b.count);
    std::array<reverb::Halls::Seat, Speakers::most> seats;
    size_t shown = 0;
    double down = 0;
    for (size_t k = 0; k < voices.size(); ++k)
    {
        auto& v = *voices[k];
        v.engine.set (settings (v.pair, v.toward));
        if (v.pair.single()) std::copy_n (b.audio[v.pair.a], b.count, v.twin.data());
        seats[k] = { &v.engine, b.audio[v.pair.a], v.pair.single() ? v.twin.data() : b.audio[v.pair.b], nullptr, v.pair.single(), v.pair.row == Speakers::lfe };
        if (Speakers::covers (watching(), v.pair) && ! Speakers::covers (watching(), voices[shown]->pair)) shown = k;
    }
    seats[shown].tail = seen.data();
    if (voices.size() == 1) voices[0]->engine.process (seats[0].left, seats[0].right, b.count, seen.data());
    else halls.process ({ seats.data(), voices.size() }, b.count, *shareRaw / 100);
    for (const auto& v : voices)
    {
        const double d = v->engine.ducked();
        down = std::max (down, d);
        for (int c : { v->pair.a, v->pair.b }) if (c >= 0) downs[(size_t) c].store ((float) d, std::memory_order_relaxed);
    }
    const double out = juce::Decibels::decibelsToGain ((double) value ("output")), lean = value ("outputbalance") / 100, soften = 1 - std::exp (-1 / (0.01 * speed));
    const std::array<double, 2> goals { 1 - std::max (0.0, lean), 1 + std::min (0.0, lean) };
    for (int i = 0; i < b.count; ++i)
    {
        for (int c = 0; c < b.channels; ++c) b.audio[c][i] *= out;
        for (size_t c = 0; c < 2; ++c) leaning[c] += soften * (goals[c] - leaning[c]);
        if (b.channels > 1)
            for (const auto& v : voices)
                if (! v->pair.single()) { b.audio[v->pair.a][i] *= leaning[0]; b.audio[v->pair.b][i] *= leaning[1]; }
        tail.add (seen[(size_t) i]);
        b.level[i] = -down;
    }
}

juce::AudioProcessorEditor* ReverbProcessor::createEditor() { return new ReverbEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ReverbProcessor(); }
