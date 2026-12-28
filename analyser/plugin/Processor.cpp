#include "Editor.h"

using namespace openwork::analyser;

const char* const AnalyserProcessor::start = "h(v(loud:600,true:400):270,v(spec:500,gram:500):460,v(gonio:550,phase:130,corr:320):270)";

static juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    Controls c;
    c.flag ("bypass", "Bypass");
    return std::move (c.all);
}

AnalyserProcessor::AnalyserProcessor() : Studio ("Analyser", layout(), { { "Default", {} } }, false)
{
    for (size_t i = 0; i < usual.size(); ++i) usual[i] = options()[i].start;
    if (const auto kept = juce::StringArray::fromTokens (store::Settings ("Analyser").get ("start"), "|", ""); kept.size() == 3)
    {
        begins = kept[0];
        tree.state.setProperty ("view_layout", kept[1], nullptr);
        for (const auto& pair : juce::StringArray::fromTokens (kept[2], ";", ""))
            for (size_t i = 0; i < usual.size(); ++i)
                if (pair.upToFirstOccurrenceOf ("=", false, false) == options()[i].key) usual[i] = pair.fromFirstOccurrenceOf ("=", false, false).getIntValue();
    }
    refer();
}

void AnalyserProcessor::startLikeThis()
{
    juce::StringArray all;
    for (size_t i = 0; i < usual.size(); ++i) all.add (juce::String (options()[i].key) + "=" + juce::String (get ((Set) i)));
    store::Settings ("Analyser").set ("start", juce::String (plan().text()) + "|" + layoutName().removeCharacters ("|") + "|" + all.joinIntoString (";"));
}

void AnalyserProcessor::startUsual() { store::Settings ("Analyser").set ("start", {}); }

void AnalyserProcessor::refer()
{
    for (size_t i = 0; i < values.size(); ++i)
    {
        const auto& o = options()[i];
        const int v = view (o.key, usual[i]);
        bool fits = o.flag() ? v == 0 || v == 1 : o.typed() && v >= o.low * 100 && v <= o.high * 100;
        for (const auto& item : o.items) fits = fits || item.value == v;
        values[i] = fits ? v : o.start;
    }
    int bits = 0;
    for (int m : plan().all()) bits |= 1 << m;
    active = bits;
}

void AnalyserProcessor::choose (Set s, int v)
{
    show (options()[(size_t) s].key, v);
    refer();
}

void AnalyserProcessor::keep (const Plan& p)
{
    tree.state.setProperty ("view_plan", juce::String (p.text()), nullptr);
    refer();
}

void AnalyserProcessor::setStateInformation (const void* data, int size)
{
    Base::setStateInformation (data, size);
    hold (Kept::read (tree.state.getProperty ("view_kept").toString()));
    refer();
}

void AnalyserProcessor::getStateInformation (juce::MemoryBlock& out)
{
    const auto k = kept();
    tree.state.setProperty ("view_kept", k != nullptr ? k->text() : juce::String(), nullptr);
    Base::getStateInformation (out);
}

juce::String Kept::text() const
{
    juce::StringArray all { name.removeCharacters ("|") };
    for (const auto& side : levels)
    {
        juce::StringArray v;
        for (float x : side) v.add (juce::String (juce::roundToInt (10 * x)));
        all.add (v.joinIntoString (","));
    }
    return all.joinIntoString ("|");
}

std::shared_ptr<const Kept> Kept::read (const juce::String& text)
{
    const auto all = juce::StringArray::fromTokens (text, "|", "");
    auto k = std::make_shared<Kept>();
    if (all.size() != (int) k->levels.size() + 1) return nullptr;
    k->name = all[0];
    for (size_t i = 0; i < k->levels.size(); ++i)
    {
        for (const auto& x : juce::StringArray::fromTokens (all[(int) i + 1], ",", "")) k->levels[i].push_back (juce::jlimit (-300.0f, 60.0f, (float) x.getIntValue() / 10));
        if (k->levels[i].size() != points) return nullptr;
    }
    return k;
}

void AnalyserProcessor::beat()
{
    const int limit = get (openwork::analyser::checkLimit);
    if (std::exchange (overLimit, limit) != limit) { overCount = 0; above = false; }
    const bool hit = dynamics.last > juce::Decibels::decibelsToGain ((double) limit);
    if (hit)
    {
        const int at = above ? overs() - 1 : overs();
        auto& o = overAt[(size_t) (at % (int) overAt.size())];
        const auto top = (float) dynamics.last;
        if (! above) { o[0] = 0.1f * (float) beats; o[1] = top; overCount.store (at + 1, std::memory_order_release); }
        else if (top > o[1]) o[1] = top;
    }
    above = hit;
    ++beats;
}

void AnalyserProcessor::restartMeters()
{
    Studio::restartMeters();
    again = true;
    ++serial;
}

void AnalyserProcessor::clear()
{
    for (auto* all : { &highest, &sampled }) for (auto& h : *all) h = 0;
    now = all = {};
    counted = tenth = beats = 0;
    overCount = 0;
    above = false;
    glide = total = {};
    lately.heard = since.heard = false;
    written = 0;
    const juce::SpinLock::ScopedLockType hold (desk);
    shown = {};
}

void AnalyserProcessor::begin (double rate, int)
{
    for (auto& a : average) a.prepare (rate);
    for (auto& n : needle) n.prepare (rate);
    for (auto& p : first) p.prepare (rate, false);
    for (auto& p : second) p.prepare (rate, true);
    for (int g = 0; g < Speakers::groups; ++g) shares[(size_t) g] = speakers().mix (speakers().reaches (g) ? g : 0);
    count = juce::jlimit (1, (int) Speakers::most, getMainBusNumOutputChannels());
    refer();
    for (auto& p : fine) p.reset();
    clear();
    ready (rate);
    ++serial;
}

void AnalyserProcessor::work (const Block& b)
{
    if (again.exchange (false)) clear();
    study (b);
    const int channels = juce::jmin (b.channels, (int) Speakers::most);
    for (size_t c = 0; c < (size_t) channels; ++c)
    {
        const double* x = b.audio[c];
        if (works (loud))
        {
            double top = 0;
            for (int i = 0; i < b.count; ++i) top = juce::jmax (top, std::abs (x[i]));
            if ((float) top > sampled[c].load (std::memory_order_relaxed)) sampled[c] = (float) top;
        }
        if (works (truePeak) || works (loud))
        {
            double top = 0;
            for (int i = 0; i < b.count; ++i) top = juce::jmax (top, fine[c].next (x[i]));
            tops[c].push (top);
            if ((float) top > highest[c].load (std::memory_order_relaxed)) highest[c] = (float) top;
        }
        if (works (kMeter))
        {
            double most = 0, peak = 0;
            for (int i = 0; i < b.count; ++i) { most = juce::jmax (most, average[c].add (x[i])); peak = juce::jmax (peak, std::abs (x[i])); }
            averages[c].push (std::sqrt (2 * most));
            peaks[c].push (peak);
        }
    }
    if (works (vu) || works (Kind::needle))
    {
        const auto& share = shares[(size_t) juce::jlimit (0, Speakers::groups - 1, watching())];
        const int style = get (openwork::analyser::needleStyle);
        const bool one = get (vuOne) != 0, wide = style == 4, slow = style != 2 && style != 3, vuOn = works (vu), ppm = works (Kind::needle);
        const double rise = get (vuRise) / 100.0, fall = get (vuFall) / 100.0, side = get (needleSide) != 0 ? 10 : 1;
        std::array<double, 2> high {}, tall {};
        for (int i = 0; i < b.count; ++i)
        {
            double middle = 0, apart = 0;
            if (channels == 1) middle = b.audio[0][i];
            else
                for (size_t c = 0; c < juce::jmin ((size_t) channels, share.size()); ++c) { middle += share[c].middle * b.audio[c][i]; apart += share[c].sides * b.audio[c][i]; }
            const double l = middle + apart, r = middle - apart;
            if (vuOn)
            {
                high[0] = juce::jmax (high[0], needle[0].add (one ? middle : l, rise, fall));
                high[1] = juce::jmax (high[1], needle[1].add (one ? middle : r, rise, fall));
            }
            if (! ppm) continue;
            auto& p = slow ? second : first;
            tall[0] = juce::jmax (tall[0], p[0].add (wide ? middle : l));
            tall[1] = juce::jmax (tall[1], p[1].add (wide ? side * apart : r));
        }
        for (size_t c = 0; c < 2; ++c)
        {
            if (vuOn) swing[c].push (high[c] * std::numbers::pi / 2);
            if (ppm) programme[c].push (tall[c]);
        }
    }
    if (works (mixCheck))
    {
        const int group = juce::jlimit (0, Speakers::groups - 1, watching());
        if (std::exchange (heardGroup, group) != group) glide = total = {};
        const auto& share = shares[(size_t) group];
        Sum sum;
        for (int i = 0; i < b.count; ++i)
        {
            double middle = 0, apart = 0;
            if (channels == 1) middle = b.audio[0][i];
            else
                for (size_t c = 0; c < juce::jmin ((size_t) channels, share.size()); ++c) { middle += share[c].middle * b.audio[c][i]; apart += share[c].sides * b.audio[c][i]; }
            sum.left += (middle + apart) * (middle + apart);
            sum.right += (middle - apart) * (middle - apart);
            sum.middle += middle * middle;
        }
        const double keep = std::exp (-1000.0 * b.count / (get (checkTime) * speed));
        const auto show = [] (const Sum& s, double count, Tilt& to)
        {
            const double both = s.left + s.right;
            const bool heard = both > 1e-9 * count;
            if (heard)
            {
                to.lean = (float) juce::jlimit (-60.0, 60.0, 10 * std::log10 ((s.right + 1e-9 * both) / (s.left + 1e-9 * both)));
                to.loss = (float) juce::jlimit (-60.0, 0.0, 10 * std::log10 (2 * s.middle / both + 1e-9));
            }
            to.heard = heard;
        };
        for (auto part : { &Sum::left, &Sum::right, &Sum::middle })
        {
            glide.*part = keep * glide.*part + (1 - keep) * sum.*part / juce::jmax (1, b.count);
            total.*part += sum.*part;
        }
        show (glide, 1, lately);
        show (total, 0.1 * speed, since);
    }
    if (works (bits))
    {
        for (size_t c = 0; c < 2; ++c)
            for (int i = 0; i < b.count; ++i) Bits::add (now[c], b.audio[juce::jmin ((int) c, channels - 1)][i]);
        counted += b.count;
        if (counted >= speed / 5)
            if (const juce::SpinLock::ScopedTryLockType hold (desk); hold.isLocked())
            {
                for (size_t c = 0; c < 2; ++c) Bits::join (all[c], now[c]);
                shown = { now, all };
                now = {};
                counted = 0;
            }
    }
    tenth += b.count;
    const int each = (int) (speed / 10);
    while (tenth >= each)
    {
        tenth -= each;
        const int at = written.load (std::memory_order_relaxed);
        past[(size_t) (at & (stored - 1))].store (loudIn.momentary, std::memory_order_relaxed);
        pastRecent[(size_t) (at & (stored - 1))].store (loudIn.recent, std::memory_order_relaxed);
        written.store (at + 1, std::memory_order_release);
    }
}

juce::AudioProcessorEditor* AnalyserProcessor::createEditor() { return new AnalyserEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AnalyserProcessor(); }
