#include "Editor.h"

using namespace openwork;
using P = MultibandProcessor;

static juce::String nameOf (P::Field f) { return P::id (0, f).fromFirstOccurrenceOf ("_", false, false); }
static bool personal (P::Field f) { return f == P::used || f == P::solo || f == P::mute || f == P::hear || f == P::low || f == P::high; }

// Selection

void Graph::choose (int band, bool rest)
{
    watch (band);
    selected = band;
    idle = rest;
    group = {};
    if (band >= 0) group[(size_t) band] = true;
    share();
    if (changed) changed();
}

void Graph::chooseGroup (int lead, Group all)
{
    choose (lead);
    if (lead >= 0) all[(size_t) lead] = true;
    group = all;
    share();
    if (changed) changed();
}

void Graph::chooseRun (int to)
{
    if (selected < 0) return choose (to);
    const float a = processor.value (selected, P::low), b = processor.value (to, P::low);
    Group run {};
    for (int i = 0; i < P::bands; ++i)
        if (used (i)) run[(size_t) i] = processor.value (i, P::low) >= juce::jmin (a, b) && processor.value (i, P::low) <= juce::jmax (a, b);
    chooseGroup (to, run);
}

void Graph::chooseAll()
{
    const auto all = inOrder();
    Group run {};
    for (int i : all) run[(size_t) i] = true;
    if (! all.empty()) chooseGroup (selected >= 0 ? selected : all.front(), run);
}

// Where bands are

int Graph::vacant() const
{
    for (int i = 0; i < P::bands; ++i)
        if (! used (i)) return i;
    return -1;
}

std::vector<int> Graph::inOrder() const
{
    std::vector<int> all;
    for (int i = 0; i < P::bands; ++i)
        if (used (i)) all.push_back (i);
    std::stable_sort (all.begin(), all.end(), [this] (int a, int b) { return processor.value (a, P::low) < processor.value (b, P::low); });
    return all;
}

int Graph::neighbour (int band, bool above) const
{
    const auto me = processor.band (band);
    int best = -1;
    for (int i = 0; i < P::bands; ++i)
    {
        if (i == band || ! used (i)) continue;
        const auto b = processor.band (i);
        if (above ? b.low < me.high * 0.999 : b.high > me.low * 1.001) continue;
        if (best < 0 || (above ? b.low < processor.band (best).low : b.high > processor.band (best).high)) best = i;
    }
    return best;
}

bool Graph::joined (int left, int right) const { return left >= 0 && right >= 0 && std::abs (toX (processor.band (left).high) - toX (processor.band (right).low)) < 0.5f; }

bool Graph::gap (double hz, double& low, double& high) const
{
    low = juce::jmax (20.0, hz / 1.9);
    high = juce::jmin (20000.0, hz * 1.9);
    for (int i = 0; i < P::bands; ++i)
    {
        if (! used (i)) continue;
        const auto b = processor.band (i);
        if (b.low < hz && b.high > hz) return false;
        if (b.high <= hz) low = juce::jmax (low, b.high);
        else high = juce::jmin (high, b.low);
    }
    return room() && high >= low * narrowest;
}

// Making and removing bands

void Graph::prepare (int slot, double low, double high)
{
    for (int f = P::on; f < P::fields; ++f)
    {
        auto& p = processor.parameter (slot, (P::Field) f);
        p.setValueNotifyingHost (p.getDefaultValue());
    }
    for (auto f : { P::low, P::sideLow }) processor.put (slot, f, (float) low);
    for (auto f : { P::high, P::sideHigh }) processor.put (slot, f, (float) high);
    if (const auto mine = juce::parseXML (usual())) put (slot, *mine);
    processor.put (slot, P::used, 1);
}

int Graph::add (double hz)
{
    double low = 0, high = 0;
    if (! gap (hz, low, high)) return -1;
    const int slot = vacant();
    processor.undo.beginNewTransaction();
    prepare (slot, low, high);
    choose (slot);
    return slot;
}

int Graph::between (int left, int right)
{
    const int slot = vacant();
    if (slot < 0 || left < 0 || right < 0) return -1;
    const double hz = processor.band (left).high, low = juce::jmax (hz / 1.35, processor.band (left).low * narrowest), high = juce::jmin (hz * 1.35, processor.band (right).high / narrowest);
    if (high < low * narrowest) return -1;
    processor.undo.beginNewTransaction();
    prepare (slot, low, high);
    processor.put (left, P::high, processor.value (slot, P::low));
    processor.put (right, P::low, processor.value (slot, P::high));
    choose (slot);
    return slot;
}

void Graph::unsnap (int left, int right)
{
    if (left < 0 || right < 0) return;
    processor.undo.beginNewTransaction();
    const auto a = processor.band (left), b = processor.band (right);
    processor.put (left, P::high, (float) juce::jmax (a.high / 1.08, a.low * narrowest));
    processor.put (right, P::low, (float) juce::jmin (b.low * 1.08, b.high / narrowest));
    share();
}

void Graph::split (int i)
{
    const int slot = vacant();
    if (i < 0 || slot < 0) return;
    const auto b = processor.band (i);
    if (b.high < b.low * 1.3) return;
    processor.undo.beginNewTransaction();
    for (int f = P::on; f < P::fields; ++f) processor.parameter (slot, (P::Field) f).setValueNotifyingHost (processor.parameter (i, (P::Field) f).getValue());
    processor.put (i, P::high, (float) std::sqrt (b.low * b.high));
    processor.put (slot, P::low, processor.value (i, P::high));
    processor.put (slot, P::used, 1);
    choose (slot);
}

void Graph::remove (int i)
{
    if (i < 0) return;
    processor.undo.beginNewTransaction();
    for (auto f : { P::used, P::solo, P::hear }) processor.put (i, f, 0);
    over = held = {};
    choose (-1);
}

void Graph::removeGroup()
{
    processor.undo.beginNewTransaction();
    for (int i = 0; i < P::bands; ++i)
        if (inGroup (i)) for (auto f : { P::used, P::solo, P::hear }) processor.put (i, f, 0);
    over = held = {};
    choose (-1);
}

void Graph::spread()
{
    const auto all = inOrder();
    if (all.empty()) return;
    processor.undo.beginNewTransaction();
    for (size_t k = 0; k < all.size(); ++k)
    {
        const auto at = [&] (size_t n) { return (float) (20 * std::pow (1000, (double) n / (double) all.size())); };
        processor.put (all[k], P::low, at (k));
        processor.put (all[k], P::high, at (k + 1));
    }
    share();
}

// Changing a group

float Graph::along (P::Field f, float from, float to, float own)
{
    switch (f)
    {
        case P::level:
        case P::range: return std::abs (from) >= 1 ? own * to / from : own + to - from;
        case P::ratio:
        case P::attack:
        case P::release: return own * to / from;
        case P::threshold:
        case P::knee:
        case P::look:
        case P::link:
        case P::balance: case P::only: return own + to - from;
        default: return to;
    }
}

void Graph::keep()
{
    for (int i = 0; i < P::bands; ++i)
        for (int f = 0; f < P::fields; ++f) start[(size_t) i][(size_t) f] = processor.value (i, (P::Field) f);
}

void Graph::move (int band, P::Field f, double v)
{
    auto& p = processor.parameter (band, f);
    const auto& r = p.getNormalisableRange();
    const float goal = p.convertTo0to1 (juce::jlimit (r.start, r.end, (float) v));
    if (goal == p.getValue()) return;
    if (std::find (touched.begin(), touched.end(), std::pair { band, f }) == touched.end())
    {
        touched.push_back ({ band, f });
        p.beginChangeGesture();
    }
    p.setValueNotifyingHost (goal);
}

void Graph::release()
{
    for (const auto& [band, f] : std::exchange (touched, {})) processor.parameter (band, f).endChangeGesture();
}

void Graph::apply (P::Field f, float v)
{
    if (selected < 0) return;
    processor.undo.beginNewTransaction();
    for (int i = 0; i < P::bands; ++i)
        if (inGroup (i) && used (i)) processor.put (i, f, v);
    share();
}

void Graph::listenTogether()
{
    float low = 20000, high = 20;
    for (int i = 0; i < P::bands; ++i)
        if (inGroup (i) && used (i))
        {
            low = juce::jmin (low, processor.value (i, P::low));
            high = juce::jmax (high, processor.value (i, P::high));
        }
    if (high <= low) return;
    processor.undo.beginNewTransaction();
    for (int i = 0; i < P::bands; ++i)
        if (inGroup (i) && used (i))
            for (const auto& [f, v] : { std::pair { P::ranged, 1.0f }, { P::sideLow, low }, { P::sideHigh, high } }) processor.put (i, f, v);
    share();
    if (changed) changed();
}

void Graph::watch (int band)
{
    if (band == watched) return;
    for (int f = 0; f < P::fields; ++f)
    {
        if (watched >= 0) processor.parameter (watched, (P::Field) f).removeListener (this);
        if (band >= 0) processor.parameter (band, (P::Field) f).addListener (this);
    }
    watched = band;
    sharing = P::fields;
}

void Graph::parameterGestureChanged (int index, bool starting)
{
    if (! juce::MessageManager::existsAndIsCurrentThread() || ! touched.empty() || watched < 0) return;
    const int f = index - processor.parameter (watched, P::used).getParameterIndex();
    if (f <= P::used || f >= P::fields || f == P::low || f == P::high || f == P::sideLow || f == P::sideHigh) return;
    if (starting)
    {
        keep();
        spreading = group;
        spreading[(size_t) watched] = false;
        sharing = f;
    }
    else if (sharing != f) return;
    for (int i = 0; i < P::bands; ++i)
    {
        if (! spreading[(size_t) i] || ! used (i)) continue;
        auto& p = processor.parameter (i, (P::Field) f);
        if (starting) p.beginChangeGesture();
        else p.endChangeGesture();
    }
    if (! starting) sharing = P::fields;
}

void Graph::parameterValueChanged (int index, float v)
{
    if (! juce::MessageManager::existsAndIsCurrentThread() || sharing == P::fields || watched < 0) return;
    const auto f = (P::Field) sharing;
    const auto& lead = processor.parameter (watched, f);
    if (lead.getParameterIndex() != index) return;
    const float from = start[(size_t) watched][(size_t) f], to = lead.convertFrom0to1 (v);
    for (int i = 0; i < P::bands; ++i)
    {
        if (! spreading[(size_t) i] || ! used (i)) continue;
        auto& p = processor.parameter (i, f);
        const auto& r = p.getNormalisableRange();
        p.setValueNotifyingHost (p.convertTo0to1 (juce::jlimit (r.start, r.end, along (f, from, to, start[(size_t) i][(size_t) f]))));
    }
}

// Moving bands. Neighbours get narrower first, then move along

void Graph::shift (double times, bool snaps)
{
    std::vector<int> all;
    for (int i = 0; i < P::bands; ++i)
        if (used (i)) all.push_back (i);
    const auto low = [this] (int i) { return (double) start[(size_t) i][P::low]; };
    const auto high = [this] (int i) { return (double) start[(size_t) i][P::high]; };
    const auto least = [&] (int i) { return juce::jlimit (1.0, (double) narrowest, high (i) / low (i)); };
    std::stable_sort (all.begin(), all.end(), [&] (int a, int b) { return low (a) < low (b); });
    int first = -1, last = -1;
    for (int k = 0; k < (int) all.size(); ++k)
        if (inGroup (all[(size_t) k])) { if (first < 0) first = k; last = k; }
    if (first < 0) return;
    const auto band = [&] (int k) { return all[(size_t) k]; };
    double bottom = 20, top = 20000;
    for (int k = 0; k < first; ++k) bottom *= least (band (k));
    for (int k = last + 1; k < (int) all.size(); ++k) top /= least (band (k));
    const double down = juce::jmin (1.0, bottom / low (band (first))), up = juce::jmax (1.0, top / high (band (last)));
    times = juce::jlimit (down, up, times);
    if (snaps)
    {
        const double under = first > 0 ? high (band (first - 1)) : 20, over = last + 1 < (int) all.size() ? low (band (last + 1)) : 20000;
        const auto close = [this] (double a, double b) { return std::abs (toX (a) - toX (b)) < 6; };
        if (close (low (band (first)) * times, under)) times = under / low (band (first));
        else if (close (high (band (last)) * times, over)) times = over / high (band (last));
    }
    for (int k = first; k <= last; ++k)
    {
        move (band (k), P::low, low (band (k)) * times);
        move (band (k), P::high, high (band (k)) * times);
    }
    double edge = low (band (first)) * times;
    for (int k = first; --k >= 0;)
    {
        const int i = band (k);
        const double h = juce::jmin (high (i), edge), l = juce::jmin (low (i), h / least (i));
        move (i, P::high, h);
        move (i, P::low, l);
        edge = l;
    }
    edge = high (band (last)) * times;
    for (int k = last + 1; k < (int) all.size(); ++k)
    {
        const int i = band (k);
        const double l = juce::jmax (low (i), edge), h = juce::jmax (high (i), l * least (i));
        move (i, P::low, l);
        move (i, P::high, h);
        edge = h;
    }
}

void Graph::widen (double times)
{
    for (int i = 0; i < P::bands; ++i)
    {
        if (! inGroup (i) || ! used (i)) continue;
        const double low = start[(size_t) i][P::low], high = start[(size_t) i][P::high], by = juce::jmax (std::sqrt (juce::jmin (1.0, low * narrowest / high)), times);
        const int below = neighbour (i, false), above = neighbour (i, true);
        move (i, P::low, juce::jmax (below >= 0 ? processor.band (below).high : 20.0, low / by));
        move (i, P::high, juce::jmin (above >= 0 ? processor.band (above).low : 20000.0, high * by));
    }
}

void Graph::fit (double db)
{
    if (processor.view ("fits", 1) == 0) return;
    for (int wide : { 5, 10, 20, 35 })
        if (wide > reach && (db > 0.95 * reach || db < -1.3 * reach)) { processor.show ("reach", wide); reach = wide; }
}

// Settings of one band

std::unique_ptr<juce::XmlElement> Graph::written (int band) const
{
    auto one = std::make_unique<juce::XmlElement> ("OpenworkMultibandBand");
    for (int f = 0; f < P::fields; ++f)
        if (! personal ((P::Field) f) && ((f != P::sideLow && f != P::sideHigh) || processor.is (band, P::ranged))) one->setAttribute (nameOf ((P::Field) f), processor.value (band, (P::Field) f));
    return one;
}

void Graph::put (int band, const juce::XmlElement& one)
{
    if (! one.hasTagName ("OpenworkMultibandBand")) return;
    for (int f = 0; f < P::fields; ++f)
        if (const auto name = nameOf ((P::Field) f); ! personal ((P::Field) f) && one.hasAttribute (name)) processor.put (band, (P::Field) f, (float) one.getDoubleAttribute (name));
}

void Graph::saveBand (const juce::String& name)
{
    const auto file = shelf().getChildFile (juce::File::createLegalFileName (name.trim()) + ".xml");
    if (selected < 0 || file.getFileNameWithoutExtension().isEmpty()) return;
    file.getParentDirectory().createDirectory();
    written (selected)->writeTo (file);
}

void Graph::saveUsual()
{
    if (selected < 0) return;
    usual().getParentDirectory().createDirectory();
    written (selected)->writeTo (usual());
}

void Graph::loadBand (const juce::File& file)
{
    const auto one = juce::parseXML (file);
    if (one == nullptr) return;
    processor.undo.beginNewTransaction();
    for (int i = 0; i < P::bands; ++i)
        if (inGroup (i) && used (i)) put (i, *one);
}

// Typing on the graph

void Graph::type (Typed what, int band)
{
    finish (false);
    if (band < 0) return;
    if (what != Typed::name && ! inGroup (band)) choose (band);
    const auto b = processor.band (band);
    const auto text = [&] (P::Field f) { return processor.parameter (band, f).getCurrentValueAsText(); };
    entry = { what, band, what == Typed::level ? text (P::level) : what == Typed::range ? text (P::range) : what == Typed::low ? text (P::low) : what == Typed::high ? text (P::high)
                              : what == Typed::centre ? processor.parameter (band, P::low).getText (processor.parameter (band, P::low).convertTo0to1 ((float) std::sqrt (b.low * b.high)), 20) : juce::String(), true };
    share();
}

void Graph::finish (bool keepIt)
{
    const auto done = std::exchange (entry, {});
    if (done.what == Typed::none) return;
    if (keepIt && done.text.trim().isNotEmpty() && ! done.fresh)
    {
        if (done.what == Typed::name) saveBand (done.text);
        else if (done.text.containsAnyOf ("0123456789"))
        {
            const auto f = done.what == Typed::level ? P::level : done.what == Typed::range ? P::range : done.what == Typed::high ? P::high : P::low;
            auto& p = processor.parameter (done.band, f);
            const double v = p.convertFrom0to1 (p.getValueForText (done.text));
            const auto b = processor.band (done.band);
            const int below = neighbour (done.band, false), above = neighbour (done.band, true);
            processor.undo.beginNewTransaction();
            keep();
            if (done.what == Typed::level || done.what == Typed::range)
            {
                for (int i = 0; i < P::bands; ++i)
                    if (inGroup (i) && used (i)) move (i, f, i == done.band ? v : along (f, start[(size_t) done.band][(size_t) f], (float) v, start[(size_t) i][(size_t) f]));
                fit (v);
            }
            if (done.what == Typed::centre) shift (v / std::sqrt (b.low * b.high), false);
            if (done.what == Typed::low) move (done.band, P::low, juce::jlimit (below >= 0 ? processor.band (below).high : 20.0, b.high / narrowest, v));
            if (done.what == Typed::high) move (done.band, P::high, juce::jlimit (b.low * narrowest, above >= 0 ? processor.band (above).low : 20000.0, v));
            release();
        }
    }
    share();
}
