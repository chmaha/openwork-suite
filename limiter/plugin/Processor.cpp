#include "Editor.h"

using namespace openwork::limiter;

static std::vector<LimiterProcessor::Order> orders()
{
    std::vector<LimiterProcessor::Order> all;
    std::array<int, 4> turn { 0, 1, 2, 3 };
    do all.push_back ({ (Kind) turn[0], (Kind) turn[1], (Kind) turn[2], (Kind) turn[3] });
    while (std::next_permutation (turn.begin(), turn.end()));
    return all;
}

static juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    Controls c;
    juce::StringArray names;
    for (const auto& s : styles) names.add (s.name);
    c.number ("gain", "Gain", { 0, LimiterProcessor::mostGain }, 0, 1, "dB");
    c.choice ("style", "Style", names);
    c.number ("look", "Lookahead", Controls::curved (0, 5, 1), 0.25f, 2, "ms");
    c.number ("attack", "Attack", Controls::curved (0, 2000, 40), 36, 1, "ms");
    c.number ("release", "Release", Controls::curved (1, 5000, 230), 227, 1, "ms");
    c.number ("fast", "Link Peaks", { 0, 100 }, 75, 0, "%");
    c.number ("slow", "Link Recovery", { 0, 100 }, 100, 0, "%");
    c.number ("ceiling", "Ceiling", { -30, 0 }, -1, 2, "dB");
    c.flag ("true", "True Peak", true);
    c.choice ("bits", "Dither", { "No dither", "24 bit", "22 bit", "20 bit", "18 bit", "16 bit" });
    c.choice ("shape", "Noise Shaping", { "No shaping", "Mild", "Medium", "Strong" });
    c.choice ("over", "Oversampling", { "Normal rate", "2x rate", "4x rate", "8x rate", "16x rate", "32x rate" });
    c.flag ("steady", "Steady Bass", true);
    c.flag ("trigger", "Sidechain");
    c.flag ("offset", "DC Filter");
    c.flag ("unity", "Unity Gain");
    c.flag ("removed", "Hear Removed");
    c.flag ("auto", "Auto Release");
    c.flag ("clip", "Clipper");
    c.number ("clipat", "Clip At", { -12, 12 }, 3, 1, "dB");
    c.number ("clipsoft", "Clip Softness", { 0, 100 }, 20, 0, "%");
    c.choice ("clipway", "Clip Range", { "Whole sound", "Bass and highs apart", "Bass only" });
    c.number ("clipedge", "Clip Bass Edge", Controls::curved (80, 500, 150), 150, 0, "Hz");
    c.number ("clipdrive", "Clip Drive", { -12, 12 }, 0, 1, "dB");
    c.number ("clipmix", "Clip Mix", { 0, 100 }, 100, 0, "%");
    c.choice ("clipsides", "Clip Channels", { "Left and right", "Middle and sides" });
    c.flag ("limit", "Limiter", true);
    c.number ("limitbands", "Limiter Bands", { 0, 100 }, 0, 0, "%");
    c.number ("limitfocus", "Limiter Focus", { -100, 100 }, 0, 0, "%");
    c.choice ("limitsides", "Limiter Channels", { "Left and right", "Middle and sides" });
    c.number ("limitedge1", "Limiter Edge 1", Controls::curved (80, 400, 150), 120, 0, "Hz");
    c.number ("limitedge2", "Limiter Edge 2", Controls::curved (300, 1500, 650), 600, 0, "Hz");
    c.number ("limitedge3", "Limiter Edge 3", Controls::curved (1200, 6000, 2700), 2500, 0, "Hz");
    c.number ("limitedge4", "Limiter Edge 4", Controls::curved (4000, 14000, 8000), 8000, 0, "Hz");
    c.flag ("comp", "Compressor");
    c.choice ("compway", "Compressor Mode", { "Clean", "Leveller", "Three bands" });
    c.number ("compdrive", "Compressor Drive", { -12, 12 }, 0, 1, "dB");
    c.number ("compat", "Compressor Threshold", { -40, 0 }, -12, 1, "dB");
    c.number ("compratio", "Compressor Ratio", Controls::curved (1, 10, 2), 2, 1, ":1");
    c.number ("compattack", "Compressor Attack", Controls::curved (0.1f, 300, 30), 30, 1, "ms");
    c.number ("comprelease", "Compressor Release", Controls::curved (10, 2000, 200), 200, 0, "ms");
    c.number ("compmix", "Compressor Mix", { 0, 100 }, 100, 0, "%");
    c.choice ("compsides", "Compressor Channels", { "Left and right", "Middle and sides" });
    c.flag ("high", "High Limiter");
    c.choice ("highway", "High Limiter Mode", { "Fixed level", "Relative" });
    c.number ("highat", "High Limiter Threshold", { -48, 6 }, -18, 1, "dB");
    c.number ("highrange", "High Limiter Range", { 0, 18 }, 6, 1, "dB");
    c.number ("highhertz", "High Limiter Frequency", Controls::curved (1500, 18000, 5200), 8000, 0, "Hz");
    c.number ("highmix", "High Limiter Mix", { 0, 100 }, 100, 0, "%");
    c.choice ("highsides", "High Limiter Channels", { "Left and right", "Middle and sides" });
    c.choice ("hear", "Hear Stage", { "Everything", "Removed by the compressor", "Removed by the high limiter", "Removed by the clipper" });
    juce::StringArray turns;
    for (const auto& o : orders())
    {
        juce::StringArray parts;
        for (auto k : o) parts.add (std::array { "Compressor", "Limiter", "High limiter", "Clipper" }[(size_t) k]);
        turns.add (parts.joinIntoString (", "));
    }
    c.choice ("order", "Stage Order", turns);
    c.surround();
    c.number ("speakercalm", "Speakers Together, Recovery", { 0, 100 }, 50, 0, "%");
    c.flag ("bypass", "Bypass");
    return std::move (c.all);
}

static std::vector<Preset> factory()
{
    return { { "Default", {} },
             { "Streaming master", { { "gain", 4 }, { "ceiling", -1 }, { "style", 0 }, { "look", 1 } } },
             { "Loud master", { { "gain", 8 }, { "ceiling", -1 }, { "style", 0 }, { "look", 0.3f }, { "attack", 100 }, { "release", 130 }, { "steady", 0 } } },
             { "Loud, clear highs", { { "gain", 7 }, { "ceiling", -1 }, { "style", 0 }, { "look", 0.5f }, { "clip", 1 }, { "clipat", 3 }, { "clipway", 1 }, { "order", 18 } } },
             { "Four gentle stages", { { "gain", 6 }, { "ceiling", -1 }, { "look", 0.5f }, { "comp", 1 }, { "compat", -18 }, { "compratio", 1.5f }, { "high", 1 }, { "highway", 1 }, { "highrange", 4 }, { "clip", 1 }, { "clipat", 2 }, { "clipway", 1 }, { "order", 5 } } },
             { "Loud, bass on its own", { { "gain", 7 }, { "ceiling", -1 }, { "style", 0 }, { "look", 0.5f }, { "limitbands", 80 } } },
             { "Safety net", { { "ceiling", -1 }, { "style", 7 }, { "look", 3 } } },
             { "Drum bus", { { "gain", 5 }, { "ceiling", -0.5f }, { "style", 1 }, { "attack", 36 }, { "release", 150 } } },
             { "Mix glue", { { "gain", 3 }, { "ceiling", -1 }, { "style", 6 }, { "look", 1 } } },
             { "Soft and clean", { { "gain", 3 }, { "ceiling", -1 }, { "style", 7 }, { "look", 1 } } },
             { "16-bit delivery", { { "gain", 3 }, { "ceiling", -1 }, { "bits", 5 }, { "shape", 2 } } } };
}

LimiterProcessor::LimiterProcessor() : Base ("Limiter", layout(), factory(), true)
{
    for (size_t c = 1; c < dither.size(); ++c) dither[c].seed (0x2545f4914f6cdd1dull * (2 * c - 1));
}

Settings LimiterProcessor::settings() const
{
    Settings s;
    s.gain = value ("gain");
    s.ceiling = value ("ceiling");
    s.look = value ("look");
    s.attack = value ("attack");
    s.release = value ("release");
    s.linkFast = value ("fast") / 100;
    s.linkSlow = value ("slow") / 100;
    s.truePeak = on ("true");
    s.unity = on ("unity");
    s.removed = on ("removed");
    s.steady = on ("steady");
    s.automatic = on ("auto");
    s.clip = on ("clip");
    s.clipAt = value ("clipat");
    s.clipSoft = value ("clipsoft") / 100 * 0.7;
    s.clipWhere = pick ("clipway");
    s.clipDrive = value ("clipdrive");
    s.clipMix = value ("clipmix") / 100;
    s.clipApart = on ("clipsides");
    s.limit = on ("limit");
    s.share = value ("limitbands") / 100;
    s.focus = value ("limitfocus") / 100;
    s.apart = on ("limitsides");
    s.edges = { value ("limitedge1"), value ("limitedge2"), value ("limitedge3"), value ("limitedge4") };
    s.body = { on ("comp"), on ("compsides"), pick ("compway"), value ("compdrive"), value ("compat"), value ("compratio"), value ("compattack"), value ("comprelease"), value ("compmix") / 100 };
    s.highs = { on ("high"), on ("highsides"), on ("highway"), value ("highat"), value ("highrange"), value ("highhertz"), value ("highmix") / 100 };
    s.order = order();
    s.hear = heard();
    s.clipEdge = value ("clipedge");
    s.style = styles[(size_t) juce::jlimit (0, (int) styles.size() - 1, pick ("style"))].style;
    return s;
}

LimiterProcessor::Order LimiterProcessor::order() const
{
    static const auto all = orders();
    return all[(size_t) juce::jlimit (0, (int) all.size() - 1, pick ("order"))];
}

void LimiterProcessor::arrange (const Order& to)
{
    const auto all = orders();
    press ("order", (float) std::distance (all.begin(), std::find (all.begin(), all.end(), to)));
}

void LimiterProcessor::press (const juce::String& id, float v)
{
    auto* p = tree.getParameter (id);
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->convertTo0to1 (v));
    p->endChangeGesture();
}

void LimiterProcessor::match()
{
    if (! canMatch()) return;
    auto* gain = tree.getParameter ("gain");
    tree.copyState();
    undo.beginNewTransaction();
    gain->beginChangeGesture();
    const float needed = neededGain(), next = juce::jlimit (0.0f, mostGain, needed);
    edge = std::abs (needed - next) > 0.05f ? loudnessTarget() + next - needed : -100.0f;
    gain->setValueNotifyingHost (gain->convertTo0to1 (next));
    gain->endChangeGesture();
    tree.copyState();
    restartMeters();
}

float LimiterProcessor::missed() const
{
    if (loudnessTarget() >= 0) return 0;
    const float now = loudnessNow(), gain = value ("gain");
    if (now <= -70)
    {
        const float over = edge > -70 ? edge - loudnessTarget() : 0;
        return (over > 0.05f && gain <= 0.01f) || (over < -0.05f && gain >= mostGain - 0.01f) ? over : 0;
    }
    const float needed = neededGain(), over = juce::jlimit (0.0f, mostGain, needed) - needed;
    return std::abs (over) > 0.05f ? over : 0;
}

void LimiterProcessor::begin (double rate, int block)
{
    caught.prepare (rate);
    solo.prepare (rate);
    if (const auto wanted = std::max ((size_t) 1, speakers().pairs.size()); limiters.size() != wanted) limiters = std::vector<Master> (wanted);
    const auto now = settings();
    for (auto& l : limiters)
    {
        l.prepare (rate);
        l.set (now, doublings());
        l.reset();
    }
    for (auto* v : { &front[0], &front[1], &middle }) v->assign ((size_t) block, 0);
    rendered = finest();
    for (auto& w : watch) w.reset();
    for (auto& f : firm) f.prepare (rate);
    for (auto& d : dither) d.tune (rate);
    lastIn = lastOut = {};
    blocker.reset (rate, 0.02);
    blocker.setCurrentAndTargetValue (on ("offset") ? 1 : 0);
}

int LimiterProcessor::update()
{
    const auto now = settings();
    for (auto& l : limiters) l.set (now, doublings());
    if (std::exchange (rendered, finest()) != finest()) for (auto& l : limiters) l.reset();
    lift = juce::Decibels::decibelsToGain (now.gain);
    raise = now.unity && ! on ("bypass") ? lift : 1;
    blocker.setTargetValue (on ("offset") ? 1 : 0);
    return limiters[0].latency();
}

void LimiterProcessor::work (const Block& b)
{
    constexpr int depths[] { 0, 24, 22, 20, 18, 16 };
    const int bits = depths[juce::jlimit (0, 5, pick ("bits"))];
    const int curve = pick ("shape");
    const double pole = 1 - 2 * juce::MathConstants<double>::pi * 4 / speed;
    for (int i = 0; i < b.count; ++i)
    {
        const double block = blocker.getNextValue();
        for (int c = 0; c < b.channels; ++c)
        {
            const auto k = (size_t) c;
            const double x = b.audio[c][i];
            lastOut[k] = x - lastIn[k] + pole * lastOut[k];
            lastIn[k] = x;
            b.audio[c][i] = x + block * (lastOut[k] - x);
        }
    }
    const bool around = b.channels > 2;
    if (! around) caught.add (b.audio, b.channels, b.count);
    else
    {
        for (size_t c = 0; c < 2; ++c) std::copy_n (b.audio[c], b.count, front[c].begin());
        for (const auto& p : speakers().pairs)
            if (p.row == Speakers::centre)
                for (auto& f : front) for (int i = 0; i < b.count; ++i) f[(size_t) i] += b.audio[p.a][i] * juce::MathConstants<double>::sqrt2 / 2;
        const double* heardNow[] { front[0].data(), front[1].data() };
        caught.add (heardNow, 2, b.count);
    }
    for (int i = 0; i < b.count; ++i) waiting[(passed + (size_t) i) % waiting.size()] = (float) b.audio[0][i];
    const auto note = [&] (int i, double down) { b.level[i] = down; };
    if (! around) limiters[0].process (b.audio, on ("trigger") ? b.side : nullptr, b.channels, b.count, note);
    else
    {
        const auto& pairs = speakers().pairs;
        std::array<Master::Pointers, Speakers::most> audio {};
        std::array<Master::Readers, Speakers::most> key {};
        std::array<int, Speakers::most> counts {};
        for (int i = 0; i < b.count; ++i) middle[(size_t) i] = (b.side[0][i] + b.side[1][i]) / 2;
        for (size_t g = 0; g < pairs.size(); ++g)
        {
            const auto& p = pairs[g];
            limiters[g].play (part (p));
            counts[g] = p.count();
            audio[g] = { b.audio[p.a], p.single() ? nullptr : b.audio[p.b] };
            key[g] = p.single() ? Master::Readers { middle.data(), nullptr } : Master::Readers { b.side[0], b.side[1] };
        }
        Master::process (limiters, audio.data(), on ("trigger") ? key.data() : nullptr, counts.data(), bond(), { value ("speakercalm") / 100 }, b.count, note);
        for (size_t g = 0; g < pairs.size(); ++g)
        {
            const auto fell = (float) limiters[g].fell();
            for (int c : { pairs[g].a, pairs[g].b }) if (c >= 0) downs[(size_t) c].store (fell, std::memory_order_relaxed);
        }
    }
    const auto deepest = [this] (auto&& what)
    {
        double most = 0;
        for (auto& l : limiters) most = std::max (most, (double) what (l));
        return (float) most;
    };
    const auto keep = [this] (int c, float v) { if (auto& kept = cuts[(size_t) c]; v > kept.load (std::memory_order_relaxed)) kept.store (v, std::memory_order_relaxed); };
    if (speakers().surround())
    {
        for (size_t g = 0; g < speakers().pairs.size(); ++g)
        {
            const auto& p = speakers().pairs[g];
            keep (p.a, (float) limiters[g].cut (0));
            if (! p.single()) keep (p.b, (float) limiters[g].cut (1));
        }
    }
    else for (int c = 0; c < 2; ++c) keep (c, c < b.channels ? deepest ([c] (Master& l) { return l.cut (c); }) : cuts[0].load (std::memory_order_relaxed));
    for (size_t i = 0; i < stripped.size(); ++i)
        if (const float v = deepest ([i] (Master& l) { return l.taken ((int) i); }); v > stripped[i].load (std::memory_order_relaxed)) stripped[i].store (v, std::memory_order_relaxed);
    for (size_t i = 0; i < ranged.size(); ++i)
        if (const float v = deepest ([i] (Master& l) { return l.cutOf ((int) i); }); v > ranged[i].load (std::memory_order_relaxed)) ranged[i].store (v, std::memory_order_relaxed);
    const size_t late = (size_t) limiters[0].latency();
    for (int i = 0; i < b.count; ++i)
    {
        before.add (waiting[(passed + (size_t) i + 2 * waiting.size() - late) % waiting.size()]);
        after.add ((float) b.audio[0][i]);
    }
    passed = (passed + (size_t) b.count) % waiting.size();
    for (int c = 0; c < b.channels; ++c)
        for (int i = 0; i < b.count; ++i) b.audio[c][i] = dither[(size_t) c].next (b.audio[c][i], bits, curve);
    std::fill_n (b.extra, b.count, (double) loudOut.recent.load (std::memory_order_relaxed) + juce::Decibels::gainToDecibels (raise));
}

float LimiterProcessor::finish (const Block& b)
{
    float top = 0;
    for (int c = 0; c < b.channels; ++c)
    {
        const auto m = (size_t) c;
        float own = 0;
        for (int i = 0; i < b.count; ++i)
        {
            own = juce::jmax (own, (float) watch[m].next (b.audio[c][i]));
            firm[m].add (b.audio[c][i] * raise);
        }
        top = juce::jmax (top, own);
        own *= (float) raise;
        if (own > exact[m].load (std::memory_order_relaxed)) exact[m].store (own, std::memory_order_relaxed);
    }
    return top;
}

bool LimiterProcessor::audition (double* const* audio, int channels, int count)
{
    const int wanted = isNonRealtime() || on ("bypass") ? -1 : range.load (std::memory_order_relaxed);
    return solo.process (audio, channels, count, wanted, { value ("limitedge1"), value ("limitedge2"), value ("limitedge3"), value ("limitedge4") });
}

juce::AudioProcessorEditor* LimiterProcessor::createEditor() { return new LimiterEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LimiterProcessor(); }
