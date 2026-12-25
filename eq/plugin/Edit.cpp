#include "Graph.h"
#include "Fit.h"

using namespace openwork::eq;
using P = EqProcessor;

static juce::String nameOf (P::Field f) { return P::id (0, f).fromFirstOccurrenceOf ("_", false, false); }

// Selection

void Graph::choose (int band)
{
    if (band >= 0) restPicked = false;
    watch (band);
    selected = band;
    group = {};
    if (band >= 0) group[(size_t) band] = true;
    if (changed) changed();
    show();
}

void Graph::chooseGroup (int lead, const Group& all)
{
    choose (lead);
    group = all;
    show();
}

void Graph::selectAll()
{
    int first = -1;
    Group all {};
    for (int i = maxBands; --i >= 0;)
        if (used (i)) { first = i; all[(size_t) i] = true; }
    chooseGroup (first, all);
}

void Graph::selectRun (int to)
{
    if (selected < 0 || ! used (selected)) return choose (to);
    const float a = processor.value (selected, P::frequency), b = processor.value (to, P::frequency);
    Group run {};
    for (int i = 0; i < maxBands; ++i)
        if (const float hz = processor.value (i, P::frequency); used (i)) run[(size_t) i] = hz >= std::min (a, b) && hz <= std::max (a, b);
    chooseGroup (to, run);
}

void Graph::step (int by)
{
    std::vector<int> all;
    for (int i = 0; i < maxBands; ++i)
        if (used (i)) all.push_back (i);
    if (all.empty()) return;
    std::stable_sort (all.begin(), all.end(), [this] (int a, int b) { return processor.value (a, P::frequency) < processor.value (b, P::frequency); });
    const int count = (int) all.size(), at = (int) (std::find (all.begin(), all.end(), selected) - all.begin());
    choose (all[(size_t) (at == count ? (by > 0 ? 0 : count - 1) : (at + by + count) % count)]);
}

// Changing a whole group

float Graph::along (P::Field f, float from, float to, float own)
{
    switch (f)
    {
        case P::gain:
        case P::range: return std::abs (from) >= 1 ? own * to / from : own + to - from;
        case P::frequency:
        case P::low:
        case P::high:
        case P::q: return own * to / from;
        case P::threshold: return to > 0 || from > 0 || own > 0 ? to : std::min (0.0f, own + to - from);
        case P::attack:
        case P::release:
        case P::density: return own + to - from;
        default: return to;
    }
}

void Graph::set (int band, P::Field f, float v)
{
    auto& p = processor.parameter (band, f);
    const auto& r = p.getNormalisableRange();
    p.setValueNotifyingHost (p.convertTo0to1 (juce::jlimit (r.start, r.end, v)));
}

void Graph::keep()
{
    for (int i = 0; i < maxBands; ++i)
        for (int f = 0; f < P::fields; ++f) start[(size_t) i][(size_t) f] = processor.value (i, (P::Field) f);
}

void Graph::open (int lead, std::vector<P::Field> fields, bool alone, bool fresh)
{
    close();
    if (fresh) state::begin (processor.tree);
    keep();
    leader = lead;
    held = {};
    if (! alone) held = group;
    held[(size_t) lead] = true;
    opened = std::move (fields);
    for (int i = 0; i < maxBands; ++i)
        if (held[(size_t) i])
            for (auto f : opened) processor.parameter (i, f).beginChangeGesture();
}

void Graph::pull (P::Field f, float v)
{
    const float from = start[(size_t) leader][(size_t) f];
    const bool level = f == P::gain || f == P::range;
    const bool own = ! level || hasGain (processor.band (leader).shape);
    for (int i = 0; i < maxBands; ++i)
    {
        if (! held[(size_t) i] || (level && ! hasGain (processor.band (i).shape))) continue;
        const float mine = start[(size_t) i][(size_t) f];
        set (i, f, i == leader ? v : own ? along (f, from, v, mine) : mine + v - from);
    }
}

void Graph::close()
{
    const auto fields = std::move (opened);
    opened.clear();
    for (int i = 0; i < maxBands; ++i)
        if (held[(size_t) i])
            for (auto f : fields) processor.parameter (i, f).endChangeGesture();
    held = {};
}

void Graph::apply (P::Field f, float v)
{
    if (selected < 0) return;
    open (selected, { f });
    for (int i = 0; i < maxBands; ++i)
        if (held[(size_t) i] && used (i)) set (i, f, v);
    close();
    show();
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
    if (! juce::MessageManager::existsAndIsCurrentThread() || ! opened.empty() || watched < 0) return;
    const int f = index - processor.parameter (watched, P::on).getParameterIndex();
    if (f <= P::on || f >= P::fields) return;
    if (starting)
    {
        keep();
        spread = group;
        spread[(size_t) watched] = false;
        sharing = f;
    }
    else if (sharing != f) return;
    for (int i = 0; i < maxBands; ++i)
    {
        if (! spread[(size_t) i] || ! used (i)) continue;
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
    for (int i = 0; i < maxBands; ++i)
        if (spread[(size_t) i] && used (i)) set (i, f, along (f, from, to, start[(size_t) i][(size_t) f]));
}

// Making and removing bands

int Graph::vacant (int from) const
{
    while (from < maxBands && used (from)) ++from;
    return from < maxBands ? from : -1;
}

int Graph::add (Shape shape, double hz, double gain)
{
    const int i = vacant();
    if (i < 0) return -1;
    state::begin (processor.tree);
    set (i, P::shape, (float) shape);
    set (i, P::frequency, (float) hz);
    set (i, P::gain, (float) (gain / std::max (0.1, processor.gainScale())));
    if (processor.speakers().has (Speakers::lfe)) set (i, P::reach, Speakers::notLfe);
    set (i, P::on, 1);
    choose (i);
    return i;
}

int Graph::addMoving (Shape shape, double hz, double range, bool narrow)
{
    const int i = add (shape, hz, 0);
    if (i < 0) return i;
    set (i, P::range, (float) (range / std::max (0.1, processor.gainScale())));
    if (narrow) { set (i, P::spectral, 1); set (i, P::sloped, 1); }
    return i;
}

void Graph::remove (int band)
{
    if (band < 0) return;
    for (int f = 0; f < P::fields; ++f)
    {
        auto& p = processor.parameter (band, (P::Field) f);
        p.beginChangeGesture();
        p.setValueNotifyingHost (p.getDefaultValue());
        p.endChangeGesture();
    }
    hovered = -1;
    if (panel == band) panel = -1;
    if (selected == band) choose (-1);
}

void Graph::removeGroup()
{
    state::begin (processor.tree);
    const auto doomed = group;
    choose (-1);
    for (int i = 0; i < maxBands; ++i)
        if (doomed[(size_t) i] && used (i)) remove (i);
}

void Graph::makeMoving (bool narrow)
{
    state::begin (processor.tree);
    for (int i = 0; i < maxBands; ++i)
    {
        if (! inGroup (i) || ! used (i) || ! hasGain (processor.band (i).shape)) continue;
        const float gain = processor.value (i, P::gain);
        if (std::abs (processor.value (i, P::range)) < 0.01f)
        {
            set (i, P::range, std::abs (gain) > 0.05f ? gain : -6);
            set (i, P::gain, 0);
        }
        set (i, P::moving, 1);
        if (narrow && processor.value (i, P::spectral) < 0.5f) set (i, P::sloped, 1);
        set (i, P::spectral, narrow ? 1 : 0);
    }
}

void Graph::makeStill()
{
    state::begin (processor.tree);
    for (int i = 0; i < maxBands; ++i)
        if (inGroup (i) && used (i))
            for (auto f : { P::range, P::spectral, P::moving, P::threshold, P::attack, P::release }) { auto& p = processor.parameter (i, f); p.setValueNotifyingHost (p.getDefaultValue()); }
}

bool Graph::canSplit() const
{
    if (vacant() < 0) return false;
    for (int i = 0; i < maxBands; ++i)
        if (inGroup (i) && used (i) && (Place) (int) processor.value (i, P::place) == Place::stereo) return true;
    return false;
}

void Graph::split (Place one, Place two)
{
    state::begin (processor.tree);
    const auto all = group;
    for (int i = 0; i < maxBands; ++i)
    {
        if (! all[(size_t) i] || ! used (i) || (Place) (int) processor.value (i, P::place) != Place::stereo) continue;
        const int twin = vacant();
        if (twin < 0) break;
        for (int f = P::fields; --f >= 0;) set (twin, (P::Field) f, f == P::place ? (float) two : processor.value (i, (P::Field) f));
        set (i, P::place, (float) one);
    }
    show();
}

// Clipboard

void Graph::copy() const
{
    juce::XmlElement all ("OpenworkEQBands");
    for (int i = 0; i < maxBands; ++i)
    {
        if (! inGroup (i) || ! used (i)) continue;
        auto* one = all.createNewChildElement ("Band");
        for (int f = 0; f < P::fields; ++f) one->setAttribute (nameOf ((P::Field) f), processor.value (i, (P::Field) f));
    }
    if (all.getNumChildElements() > 0) juce::SystemClipboard::copyTextToClipboard (all.toString());
}

void Graph::paste()
{
    const auto all = juce::parseXML (juce::SystemClipboard::getTextFromClipboard());
    if (all == nullptr || ! all->hasTagName ("OpenworkEQBands")) return;
    state::begin (processor.tree);
    Group made {};
    int first = -1;
    for (const auto* one : all->getChildIterator())
    {
        const int slot = vacant();
        if (slot < 0) break;
        for (int f = P::fields; --f >= 0;)
            if (const auto name = nameOf ((P::Field) f); one->hasAttribute (name)) set (slot, (P::Field) f, (float) one->getDoubleAttribute (name));
        if (! used (slot)) continue;
        made[(size_t) slot] = true;
        if (first < 0) first = slot;
    }
    if (first >= 0) chooseGroup (first, made);
}

// Menus

void Graph::choices (juce::PopupMenu& m, P::Field f)
{
    const auto names = processor.parameter (selected, f).getAllValueStrings();
    const auto kind = (Shape) (int) processor.value (selected, P::shape);
    if (f == P::slope)
    {
        for (float v : slopes)
            if (slopeFits (kind, v)) m.addItem (P::slopeText (v), true, std::abs (v - processor.band (selected).order * 6) < 0.05, [this, v] { apply (P::slope, v); });
        return;
    }
    for (int i = 0; i < names.size(); ++i) m.addItem (names[i], true, i == (int) processor.value (selected, f), [this, f, i] { apply (f, (float) i); });
}

void Graph::pop (juce::PopupMenu& m) { m.setLookAndFeel (&getLookAndFeel()); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition()); }

void Graph::background()
{
    juce::PopupMenu m;
    bool any = false;
    for (int i = 0; i < maxBands; ++i) any = any || used (i);
    m.addItem ("Copy all bands", any, false, [this] { const auto lead = selected; const auto was = group; selectAll(); copy(); chooseGroup (lead, was); });
    m.addItem ("Paste bands", juce::SystemClipboard::getTextFromClipboard().contains ("OpenworkEQBands"), false, [this] { paste(); });
    m.addItem ("Select all", [this] { selectAll(); });
    m.addSeparator();
    m.addItem ("Preview new bands", true, processor.view ("preview", 1) != 0, [this] { processor.show ("preview", processor.view ("preview", 1) == 0); show(); });
    m.addItem ("Show controls beside bands", true, processor.view ("beside", 1) != 0, [this] { processor.show ("beside", processor.view ("beside", 1) == 0); show(); });
    pop (m);
}

void Graph::menu()
{
    if (selected < 0) return;
    juce::PopupMenu m, shapes, slopes, places;
    const auto kind = (Shape) (int) processor.value (selected, P::shape);
    const bool lit = processor.value (selected, P::active) > 0.5f, moves = hasGain (kind), many = std::count (group.begin(), group.end(), true) > 1;
    choices (shapes, P::shape);
    choices (slopes, P::slope);
    choices (places, P::place);
    m.addSubMenu ("Shape", shapes);
    m.addSubMenu ("Slope", slopes, hasSlope (kind));
    m.addSubMenu ("Placement", places, ! processor.mono());
    if (processor.speakers().surround() || processor.group (selected) > 0)
    {
        juce::PopupMenu rows;
        for (int g = 0; g < Speakers::groups; ++g)
            if (processor.speakers().offers (g) || processor.group (selected) == g) rows.addItem (Speakers::groupName (g), true, processor.group (selected) == g, [this, g] { apply (P::reach, (float) g); });
        m.addSubMenu ("Speakers", rows);
    }
    if (processor.mono() && processor.value (selected, P::place) > 1.5f && processor.value (selected, P::place) != (float) Place::mid) m.addItem ("Reset placement", [this] { apply (P::place, 0); });
    if (kind == Shape::bell) m.addItem ("Link gain and Q", true, processor.value (selected, P::linked) > 0.5f, [this] { apply (P::linked, processor.value (selected, P::linked) > 0.5f ? 0.0f : 1.0f); });
    m.addSeparator();
    m.addItem ("Make dynamic", moves, false, [this] { makeMoving (false); });
    m.addItem ("Make spectral", moves, false, [this] { makeMoving (true); });
    m.addItem ("Clear dynamics", moves && std::abs (processor.value (selected, P::range)) > 0.01f, false, [this] { makeStill(); });
    m.addSeparator();
    m.addItem ("Split into left and right", canSplit(), false, [this] { split (Place::left, Place::right); });
    m.addItem ("Split into mid and side", canSplit(), false, [this] { split (Place::mid, Place::side); });
    m.addSeparator();
    m.addItem (lit ? "Turn off" : "Turn on", [this, lit] { apply (P::active, lit ? 0.0f : 1.0f); });
    m.addItem ("Reset gain", moves, false, [this] { apply (P::gain, 0); });
    m.addItem ("Copy", [this] { copy(); });
    m.addItem (many ? "Remove bands" : "Remove band", [this] { removeGroup(); });
    pop (m);
}

void Graph::nextShape() { apply (P::shape, (float) (((int) processor.value (selected, P::shape) + 1) % processor.parameter (selected, P::shape).getAllValueStrings().size())); }

void Graph::nextSlope (int by, bool round)
{
    const auto kind = (Shape) (int) processor.value (selected, P::shape);
    if (! hasSlope (kind)) return;
    std::vector<float> all;
    for (float v : slopes)
        if (slopeFits (kind, v)) all.push_back (v);
    const float now = std::clamp (processor.value (selected, P::slope), all.front(), all.back());
    const auto above = std::find_if (all.begin(), all.end(), [now] (float v) { return v > now + 0.05f; });
    const auto below = std::find_if (all.rbegin(), all.rend(), [now] (float v) { return v < now - 0.05f; });
    if (by > 0 && above != all.end()) apply (P::slope, *above);
    else if (by < 0 && below != all.rend()) apply (P::slope, *below);
    else if (round) apply (P::slope, by > 0 ? all.front() : all.back());
}

// Finding things under the mouse

int Graph::bandAt (juce::Point<float> at) const
{
    int best = -1;
    float nearest = 17;
    for (int i = 0; i < maxBands; ++i)
    {
        if (! used (i)) continue;
        const float d = handle (i).getDistanceFrom (at) - (i == selected ? 3.0f : 0.0f);
        if (d < nearest) { nearest = d; best = i; }
    }
    return best;
}

int Graph::markerAt (juce::Point<float> at) const
{
    int best = -1;
    float nearest = 11;
    for (int i = 0; i < maxBands; ++i)
    {
        if (! used (i)) continue;
        const auto b = processor.band (i);
        if (! hasGain (b.shape) || std::abs (b.range) <= 0.01) continue;
        if (const float d = marker (i).getDistanceFrom (at); d < nearest) { nearest = d; best = i; }
    }
    return best;
}

int Graph::areaAt (juce::Point<float> at) const
{
    int best = -1;
    float least = 1.0e6f;
    const float zero = toY (0);
    for (int i = 0; i < maxBands; ++i)
    {
        if (! used (i)) continue;
        const float edge = toY (liftOf (i, toHz (at.x))), tall = std::abs (edge - zero);
        if (tall > 5 && tall < least && (at.y - zero) * (at.y - edge) <= 0) { least = tall; best = i; }
    }
    return best;
}

int Graph::edgeAt (juce::Point<float> at) const
{
    if (selected < 0 || ! used (selected) || processor.value (selected, P::ranged) < 0.5f) return -1;
    const float y = (float) getHeight() - 42, a = toX (processor.value (selected, P::low)), b = toX (processor.value (selected, P::high));
    if (std::abs (at.y - y) > 13) return -1;
    const float da = std::abs (at.x - std::max (8.0f, a)), db = std::abs (at.x - std::min ((float) getWidth() - 8, b));
    return std::min (da, db) > 13 ? -1 : da < db ? 0 : 1;
}

Graph::Part Graph::partAt (juce::Point<float> at) const
{
    if (panel < 0 || processor.view ("beside", 1) == 0) return Part::none;
    const auto l = layout (panel, panelAt);
    if (! l.box.contains (at)) return Part::none;
    for (const auto& [part, area] : l.parts)
        if (area.contains (at)) return part;
    return Part::frame;
}

void Graph::look (juce::Point<float> at)
{
    const int side = edgeAt (at);
    const auto over = side < 0 ? partAt (at) : Part::none;
    const int dot = side < 0 && over == Part::none ? bandAt (at) : -1;
    const int mark = side < 0 && over == Part::none && dot < 0 ? markerAt (at) : -1;
    float line = -1;
    float reach = 11;
    peak = -1;
    const bool open = side < 0 && over == Part::none && dot < 0 && mark < 0 && at.y < foot() && vacant() >= 0 && ! sketching;
    if (open)
        for (const auto& [where, y] : linesAt (at.x))
            if (const float off = std::abs (y - at.y); off < reach) { reach = off; line = at.x; this->line = where; }
    if (open)
        if (const int near = peakAt (at); near >= 0 && (line < 0 || reach > 5)) { peak = near; line = -1; }
    pointer = at;
    if (dot >= 0) panel = dot;
    else if (panel >= 0 && over == Part::none && entry.part == Part::none)
    {
        const auto l = layout (panel, panelAt);
        const auto bridge = l.box.getUnion (juce::Rectangle<float> (28, 28).withCentre (panelAt)).getIntersection (juce::Rectangle<float> (60, (float) getHeight() * 2).withCentre (panelAt));
        if (! bridge.contains (at) && ! l.box.expanded (6).contains (at)) panel = -1;
    }
    const bool slides = over == Part::hz || over == Part::level || (over == Part::width && panel >= 0);
    setMouseCursor (sketching && over == Part::none ? juce::MouseCursor::CrosshairCursor : side >= 0 ? juce::MouseCursor::LeftRightResizeCursor : mark >= 0 || slides ? juce::MouseCursor::UpDownResizeCursor : dot >= 0 || line >= 0 || peak >= 0 || (over != Part::none && over != Part::frame) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    hovered = over != Part::none ? panel : dot >= 0 ? dot : mark;
    part = over;
    ghost = line;
    show();
}

// Scale, notes and sketching

Shape Graph::shapeOnLine (double hz) { return hz < 60 ? Shape::lowShelf : hz > 9000 ? Shape::highShelf : Shape::bell; }
Shape Graph::shapeAt (double hz) { return hz < 40 ? Shape::lowCut : hz > 14000 ? Shape::highCut : hz < 110 ? Shape::lowShelf : hz > 7000 ? Shape::highShelf : Shape::bell; }

void Graph::zoom (double lower, double upper)
{
    const double wide = std::min (upper / lower, highest / lowest);
    lower = std::clamp (lower, lowest, highest / wide);
    from = lower;
    to = lower * wide;
}

double Graph::nearestNote (double hz) const { return ::keys::nearest (hz, processor.view ("tuning", 440)); }
juce::String Graph::noteName (double hz) const { return ::keys::name (hz, processor.view ("tuning", 440)); }

void Graph::scaleMenu()
{
    juce::PopupMenu m, tunings;
    m.addItem ("Piano keys", true, keys(), [this] { processor.show ("keys", keys() ? 0 : 1); show(); if (changed) changed(); });
    for (int a : { 392, 415, 430, 432, 440, 441, 442, 443, 444, 466 }) tunings.addItem (juce::String (a) + " Hz", true, processor.view ("tuning", 440) == a, [this, a] { processor.show ("tuning", a); show(); });
    m.addSubMenu ("Tuning of A4", tunings);
    m.addItem ("Show all frequencies", from > lowest || to < highest, false, [this] { zoom (lowest, highest); show(); });
    pop (m);
}

void Graph::sketchTo (juce::Point<float> a, juce::Point<float> b)
{
    const auto column = [this] (float x) { return juce::jlimit (0, (int) stroke.size() - 1, juce::roundToInt (x / 4)); };
    const int one = column (a.x), two = column (b.x), count = std::abs (two - one), way = two >= one ? 1 : -1;
    if (stroke[(size_t) one] < 0) { strokeStart = one; strokeWay = 0; }
    if (strokeWay == 0 && std::abs (two - strokeStart) >= 5)
    {
        strokeWay = two > strokeStart ? 1 : -1;
        for (int i = strokeStart - strokeWay; juce::isPositiveAndBelow (i, (int) stroke.size()); i -= strokeWay) stroke[(size_t) i] = -1;
    }
    for (int i = 0; i <= count; ++i)
    {
        const int c = one + i * way;
        const bool back = strokeWay != 0 && way == -strokeWay && i < count;
        stroke[(size_t) c] = back ? -1 : juce::jlimit (0.0f, (float) getHeight(), a.y + (b.y - a.y) * (float) i / (float) std::max (1, count));
    }
}

std::vector<float> Graph::smoothed (const std::vector<float>& s)
{
    std::vector<float> out (s.size(), -1.0f);
    int first = -1, end = -1;
    for (int i = 0; i < (int) s.size(); ++i)
        if (s[(size_t) i] >= 0) { end = i; first = first < 0 ? i : first; }
    if (first < 0) return out;
    for (int i = first; i <= end; ++i)
    {
        const double edge = std::max (0.0, 1 - std::min (i - first, end - i) / 8.0);
        double n[3][4] {};
        for (int k = std::max (first, i - 15); k <= std::min (end, i + 15); ++k)
        {
            if (s[(size_t) k] < 0) continue;
            const double x = (k - i) / 5.0, w = std::exp (-0.5 * x * x), row[] { 1, x, x * x, s[(size_t) k] };
            for (int a = 0; a < 3; ++a)
                for (int b = 0; b < 4; ++b) n[a][b] += w * row[a] * row[b];
        }
        n[1][1] += 1e-6;
        n[2][2] += 1e-6 + 60 * edge * edge;
        for (int c = 0; c < 3; ++c)
            for (int r = 0; r < 3; ++r)
            {
                if (r == c) continue;
                const double f = n[r][c] / n[c][c];
                for (int k = c; k < 4; ++k) n[r][k] -= f * n[c][k];
            }
        out[(size_t) i] = (float) std::max (0.0, n[0][3] / n[0][0]);
    }
    return out;
}

std::vector<int> Graph::adopt (const std::vector<Band>& bands)
{
    std::vector<int> made;
    state::begin (processor.tree);
    const float scale = (float) std::max (0.1, processor.gainScale());
    for (const auto& b : bands)
    {
        const int i = vacant();
        if (i < 0) break;
        for (int f = 0; f < P::fields; ++f)
        {
            auto& p = processor.parameter (i, (P::Field) f);
            if (f != P::on && std::abs (p.getValue() - p.getDefaultValue()) > 0) p.setValueNotifyingHost (p.getDefaultValue());
        }
        set (i, P::shape, (float) b.shape);
        set (i, P::frequency, (float) b.frequency);
        set (i, P::gain, (float) b.gain / scale);
        set (i, P::q, (float) b.q);
        set (i, P::slope, (float) b.order * 6);
        if (b.place != Place::stereo) set (i, P::place, (float) b.place);
        if (std::abs (b.range) > 0) set (i, P::range, (float) b.range / scale);
        set (i, P::on, 1);
        made.push_back (i);
    }
    return made;
}

bool Graph::grabSmart (juce::Point<float> at)
{
    if (smart.low > 0)
        for (bool low : { true, false })
            if (boundSpot (low).getDistanceFrom (at) < 16)
            {
                drag = Drag::bound;
                edge = low ? 0 : 1;
                return true;
            }
    for (int i = 0; i < (int) smart.marks.size(); ++i)
        if (markSpot (i).getDistanceFrom (at) < 13)
        {
            if (marked) marked (i);
            return true;
        }
    return false;
}

void Graph::settle()
{
    const auto drawn = smoothed (std::exchange (stroke, {}));
    int first = -1, end = -1, free = 0;
    for (int i = 0; i < (int) drawn.size(); ++i)
        if (drawn[(size_t) i] >= 0) { end = i; first = first < 0 ? i : first; }
    for (int i = 0; i < maxBands; ++i) free += used (i) ? 0 : 1;
    if (first < 0 || end - first < 4 || free == 0) return;
    constexpr int points = 120;
    Goal goal;
    goal.rate = std::max (44100.0, rate());
    goal.most = std::min (12, free);
    goal.floor = -span * 0.97;
    goal.close = std::clamp (span / 60, 0.25, 0.4);
    const double left = toHz ((float) first * 4), right = toHz ((float) end * 4);
    for (int k = 0; k < points; ++k)
    {
        const double hz = lowest * std::pow (highest / lowest, k / (points - 1.0));
        double y = 0, weight = 1, still = 0;
        for (int i = 0; i < maxBands; ++i)
            if (const auto b = processor.band (i); b.on && (b.place == Place::stereo)) still += 10 * std::log10 (analoguePower (prototype (b.shape, b.order, b.frequency, b.gain, b.q, goal.rate), 2 * std::numbers::pi * hz / goal.rate) + 1e-14);
        if (hz >= left && hz <= right)
        {
            double sum = 0, count = 0;
            for (int c = juce::roundToInt (toX (hz) / 4) - 1, last2 = c + 2; c <= last2; ++c)
                if (juce::isPositiveAndBelow (c, (int) drawn.size()) && drawn[(size_t) c] >= 0) { sum += toDb (drawn[(size_t) c]); count += 1; }
            if (count == 0) weight = 0;
            else y = sum / count - (sum / count <= goal.floor * 0.95 ? 0 : still);
            if (std::abs (y) < 0.2) y = 0;
        }
        else
        {
            const double away = hz < left ? std::log2 (left / hz) : std::log2 (hz / right);
            const bool edge = hz < left ? toX (left) < (float) getWidth() * 0.06f && from <= lowest * 1.01 : toX (right) > (float) getWidth() * 0.94f && to >= highest * 0.99;
            weight = edge || away < 0.5 ? 0 : 0.35;
        }
        goal.hz.push_back (hz);
        goal.db.push_back (y);
        goal.weight.push_back (weight);
    }
    const auto bands = fit (goal);
    if (bands.empty()) return;
    Group made {};
    int lead = -1;
    for (int k : adopt (bands))
    {
        made[(size_t) k] = true;
        if (lead < 0) lead = k;
    }
    sketching = false;
    born = made;
    chooseGroup (lead, made);
    if (changed) { const auto all = group; changed(); group = all; }
}

// Mouse

void Graph::mouseMove (const juce::MouseEvent& e)
{
    restOver = processor.Base::on ("rest") && restSpot().getDistanceFrom (e.position) < 15;
    if (! restOver) return look (e.position);
    mouseExit (e);
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

void Graph::mouseExit (const juce::MouseEvent&)
{
    if (drag != Drag::none) return;
    hovered = -1;
    ghost = -1;
    peak = -1;
    pointer = { -1, -1 };
    part = Part::none;
    if (entry.part == Part::none) panel = -1;
    show();
}

void Graph::startDots (int band)
{
    dragged = band;
    drag = Drag::dots;
    lock = 0;
    sticky = false;
    open (band, { P::frequency, P::gain });
}

void Graph::press (Part p, const juce::MouseEvent&)
{
    if (! inGroup (panel)) choose (panel);
    else if (panel != selected) chooseGroup (panel, Group (group));
    const auto at = panel;
    if (p == Part::power) apply (P::active, processor.value (at, P::active) > 0.5f ? 0.0f : 1.0f);
    else if (p == Part::kill) removeGroup();
    else if (p == Part::more) menu();
    else if (p == Part::kind)
    {
        juce::PopupMenu m;
        choices (m, P::shape);
        pop (m);
    }
    else if (p == Part::solo)
    {
        drag = Drag::solo;
        soloed = processor.listen;
        soloFrom = processor.soloLevel();
        processor.setSoloLevel (soloFrom);
        pressed = juce::Time::getMillisecondCounter();
        open (at, { P::frequency, P::q }, true);
        processor.listen = at;
        if (changed) changed();
    }
    else if (p != Part::frame)
    {
        drag = Drag::value;
        open (at, { fieldOf (p) });
    }
}

void Graph::startSketch (juce::Point<float> at)
{
    drag = Drag::sketch;
    stroke.assign ((size_t) getWidth() / 4 + 1, -1.0f);
    strokeWay = 0;
    strokeStart = juce::jlimit (0, (int) stroke.size() - 1, juce::roundToInt (at.x / 4));
    born = {};
    sketchTo (at, at);
}

void Graph::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    if (entry.part != Part::none) finish (true);
    if (processor.Base::on ("rest") && restSpot().getDistanceFrom (e.position) < 15)
    {
        chooseRest (true);
        processor.undo.beginNewTransaction();
        processor.tree.getParameter ("restrange")->beginChangeGesture();
        slid = e.position.y - restSpot().y;
        restHeld = true;
        return;
    }
    if (restPicked && ! e.mods.isPopupMenu()) chooseRest (false);
    look (e.position);
    drag = Drag::none;
    last = e.position;
    slid = 0;
    lifted = 0;
    grip.press (e);
    const auto& m = e.mods;
    if (! m.isPopupMenu() && smart.on && grabSmart (e.position)) return;
    if (m.isPopupMenu())
    {
        if (e.position.y >= foot() && hovered < 0) return scaleMenu();
        const int hit = hovered >= 0 ? hovered : areaAt (e.position);
        if (hit < 0) return background();
        if (! inGroup (hit)) choose (hit);
        else if (hit != selected) chooseGroup (hit, Group (group));
        return menu();
    }
    if (sketching)
    {
        startSketch (e.position);
        return show();
    }
    edge = edgeAt (e.position);
    if (edge >= 0)
    {
        drag = Drag::edge;
        return open (selected, { edge == 0 ? P::low : P::high }, true);
    }
    if (part != Part::none) return press (part, e);
    if (const int dot = bandAt (e.position); dot >= 0)
    {
        target = dot;
        if (m.isShiftDown() || m.isCommandDown() || m.isAltDown()) { drag = Drag::pending; return; }
        if (! inGroup (dot)) choose (dot);
        else if (dot != selected) chooseGroup (dot, Group (group));
        return startDots (dot);
    }
    if (hovered >= 0)
    {
        if (! inGroup (hovered)) choose (hovered);
        drag = Drag::range;
        return open (hovered, { P::range });
    }
    if (e.position.y >= foot())
    {
        drag = Drag::scale;
        scaleFrom = from;
        scaleTo = to;
        return;
    }
    if (peak >= 0)
    {
        Peak p;
        {
            const std::lock_guard lock (guard);
            if (peak < (int) peaks.size()) p = peaks[(size_t) peak];
        }
        const int made = p.hz > 0 ? add (Shape::bell, p.hz, 0) : -1;
        if (made < 0) return;
        set (made, P::q, (float) p.q);
        panel = made;
        peak = -1;
        startDots (made);
        sticky = true;
        return;
    }
    if (ghost >= 0 && ! m.isCommandDown() && (m.isAltDown() || ! m.isShiftDown()))
    {
        ghost = -1;
        const double hz = toHz (e.position.x);
        const int made = m.isAltDown() ? addMoving (shapeOnLine (hz), hz, 0, m.isShiftDown()) : add (shapeOnLine (hz), hz, 0);
        if (made < 0) return;
        if (line != Place::stereo) set (made, P::place, (float) line);
        panel = made;
        if (! m.isAltDown()) return startDots (made);
        drag = Drag::range;
        return open (made, { P::range });
    }
    drag = Drag::lasso;
    before = m.isShiftDown() || m.isCommandDown() ? group : Group {};
    lasso = { e.position, e.position };
}

void Graph::mouseDrag (const juce::MouseEvent& e)
{
    if (restHeld) { if (e.mouseWasDraggedSinceMouseDown()) pullRest (e.position.y - slid); return show(); }
    if (drag == Drag::none || (! e.mouseWasDraggedSinceMouseDown() && drag != Drag::solo)) return;
    const auto& m = e.mods;
    if (drag == Drag::bound)
    {
        if (boundMoved) boundMoved (edge == 0, toHz (e.position.x));
        return;
    }
    if (drag == Drag::pending)
    {
        if (! inGroup (target)) choose (target);
        else if (target != selected) chooseGroup (target, Group (group));
        if (m.isCommandDown()) { drag = Drag::q; open (target, { P::q }); }
        else startDots (target);
    }
    if (drag == Drag::lasso && vacant() == 0 && ! m.isShiftDown() && ! m.isCommandDown())
    {
        bool empty = true;
        for (int i = 0; i < maxBands; ++i) empty = empty && ! used (i);
        if (empty)
        {
            lasso = {};
            sketching = true;
            startSketch (e.mouseDownPosition);
            last = e.mouseDownPosition;
            if (changed) changed();
        }
    }
    if (drag == Drag::lasso)
    {
        lasso = { e.mouseDownPosition, e.position };
        int lead = -1;
        Group inside = before;
        for (int i = 0; i < maxBands; ++i)
        {
            if (used (i) && lasso.contains (handle (i))) inside[(size_t) i] = true;
            if (lead < 0 && inside[(size_t) i]) lead = i;
        }
        if (inside != group) chooseGroup (lead, inside);
        return show();
    }
    const float fine = m.isShiftDown() && drag != Drag::edge ? 0.2f : 1.0f;
    const auto moved = (e.position - e.mouseDownPosition) * fine;
    const auto by = (e.position - last) * fine;
    const auto before2 = last;
    last = e.position;
    slid += by.x;
    lifted += by.y * 2 * span / std::max (0.1, processor.gainScale()) / getHeight();
    if (drag == Drag::sketch) { sketchTo (before2, e.position); pointer = e.position; return show(); }
    if (drag == Drag::scale)
    {
        const double whole = std::log (highest / lowest), wide = std::clamp (std::log (scaleTo / scaleFrom) * std::exp (-(e.mouseDownPosition.y - e.position.y) / 90.0), std::log (2.0), whole);
        const double grip = std::log (scaleFrom) + e.mouseDownPosition.x / getWidth() * std::log (scaleTo / scaleFrom), low = grip - e.position.x / getWidth() * wide;
        zoom (std::exp (low), std::exp (low + wide));
        pointer = e.position;
        return show();
    }
    const auto from = [this] (P::Field f) { return start[(size_t) leader][(size_t) f]; };
    const float lift = (float) lifted;
    const auto slide = [&] (P::Field f) { return (float) toHz (toX (from (f)) + slid); };
    if (drag == Drag::edge)
    {
        const float hz = (float) toHz (e.position.x);
        if (edge == 0) pull (P::low, juce::jlimit (10.0f, std::max (10.0f, from (P::high) / 1.2f), hz));
        else pull (P::high, juce::jlimit (std::min (20000.0f, from (P::low) * 1.2f), 20000.0f, hz));
    }
    else if (drag == Drag::dots)
    {
        if (! m.isAltDown()) lock = 0;
        else if (lock == 0 && e.getDistanceFromDragStart() > 3) lock = std::abs (moved.x) > std::abs (moved.y) ? 1 : 2;
        if (sticky && std::abs (slid) < 14) lock = 2;
        else if (sticky) { sticky = false; slid = 0; lock = 0; }
        const float hz = slide (P::frequency);
        pull (P::frequency, lock == 2 ? from (P::frequency) : keys() && ! m.isShiftDown() ? (float) nearestNote (hz) : hz);
        pull (P::gain, lock == 1 ? from (P::gain) : from (P::gain) - lift);
    }
    else if (drag == Drag::q) pull (P::q, from (P::q) * std::exp2 (-moved.y / 50));
    else if (drag == Drag::range) pull (P::range, from (P::range) - lift);
    else if (drag == Drag::solo)
    {
        pull (P::frequency, slide (P::frequency));
        const bool plain = hasGain (processor.band (leader).shape) && ! m.isCommandDown();
        if (plain) processor.setSoloLevel (soloFrom - moved.y / 8);
        else pull (P::q, from (P::q) * std::exp2 (-moved.y / 50));
    }
    else if (drag == Drag::value)
    {
        grip.drag (e);
        const auto f = opened.front();
        const auto& p = processor.parameter (leader, f);
        const float run = moved.x - moved.y;
        pull (f, p.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, p.convertTo0to1 (from (f)) + run / 400)));
    }
    show();
}

void Graph::mouseUp (const juce::MouseEvent& e)
{
    if (std::exchange (restHeld, false)) return processor.tree.getParameter ("restrange")->endChangeGesture();
    grip.release (*this, e);
    const auto was = std::exchange (drag, Drag::none);
    const auto& m = e.mods;
    const bool still = ! e.mouseWasDraggedSinceMouseDown();
    dragged = -1;
    edge = -1;
    lasso = {};
    if (was == Drag::solo)
    {
        const bool tap = still && juce::Time::getMillisecondCounter() - pressed < 300;
        processor.listen = ! tap ? soloed : soloed == leader ? -1 : leader;
    }
    close();
    if (was == Drag::solo && changed) changed();
    if (was == Drag::sketch) settle();
    if (was == Drag::scale && still && keys() && selected >= 0)
    {
        open (selected, { P::frequency });
        pull (P::frequency, (float) nearestNote (toHz (e.position.x)));
        close();
    }
    if (was == Drag::pending)
    {
        if (m.isAltDown())
        {
            if (! inGroup (target)) choose (target);
            if (m.isCommandDown()) nextShape();
            else if (m.isShiftDown()) nextSlope (1, true);
            else apply (P::active, processor.value (target, P::active) > 0.5f ? 0.0f : 1.0f);
        }
        else if (m.isShiftDown()) selectRun (target);
        else
        {
            auto next = group;
            next[(size_t) target] = ! next[(size_t) target];
            int lead = next[(size_t) target] ? target : -1;
            for (int i = 0; i < maxBands && lead < 0; ++i)
                if (next[(size_t) i]) lead = i;
            chooseGroup (lead, next);
        }
    }
    else if (was == Drag::lasso && still)
    {
        if (m.isCommandDown())
        {
            auto all = group;
            if (const int made = create (e.position, m.isAltDown(), m.isAltDown() && m.isShiftDown()); made >= 0)
            {
                all[(size_t) made] = true;
                chooseGroup (made, all);
            }
        }
        else if (! m.isShiftDown())
        {
            const int hit = areaAt (e.position);
            const bool blank = hit < 0 && selected < 0 && ! restPicked && e.getNumberOfClicks() < 2;
            if (! blank) choose (hit);
            else if (create (e.position, m.isAltDown(), false) >= 0) madeAt = { e.position, juce::Time::getMillisecondCounter() };
        }
    }
    look (e.position);
}

int Graph::create (juce::Point<float> at, bool moving, bool narrow)
{
    const double hz = toHz (at.x);
    if (moving) return addMoving (hz < 110 ? Shape::lowShelf : hz > 7000 ? Shape::highShelf : Shape::bell, hz, toDb (at.y), narrow);
    const auto kind = shapeAt (hz) == Shape::bell && at.y > toY (-0.75 * span) && at.y < foot() ? Shape::notch : shapeAt (hz);
    return add (kind, hz, hasGain (kind) ? toDb (at.y) : 0);
}

void Graph::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || sketching || restPicked) return;
    if (madeAt.first.getDistanceFrom (e.position) < 6 && juce::Time::getMillisecondCounter() - madeAt.second < 700) return;
    const auto over = partAt (e.position);
    if (over == Part::hz || over == Part::level || (over == Part::width && fieldOf (over) == P::q)) return type (over);
    if (over != Part::none) return;
    if (const int hit = bandAt (e.position); hit >= 0)
    {
        if (! inGroup (hit)) choose (hit);
        panel = hit;
        panelAt = handle (hit);
        return type (Part::hz);
    }
    if (e.position.y >= foot())
    {
        zoom (lowest, highest);
        return show();
    }
    create (e.position, e.mods.isAltDown(), e.mods.isShiftDown());
    look (e.position);
}

void Graph::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const auto now = juce::Time::getMillisecondCounter();
    const bool same = now - wheeled < 700 && turned >= 0 && used (turned) && wheeledAt.getDistanceFrom (e.position) < 4;
    const auto over = same ? turnedOver : partAt (e.position);
    if (same && over != Part::none) panel = turned;
    const int hit = same ? turned : over != Part::none ? panel : bandAt (e.position), band = drag == Drag::dots ? leader : hit >= 0 ? hit : selected;
    float amount = std::abs (w.deltaY) > std::abs (w.deltaX) ? w.deltaY : w.deltaX;
    if (hit < 0 && drag == Drag::none && e.position.y >= foot() && amount != 0)
    {
        const double grip = std::log (toHz (e.position.x)), wide = std::clamp (std::log (to / from) * std::exp (-amount), std::log (2.0), std::log (highest / lowest)), low = grip - e.position.x / getWidth() * wide;
        zoom (std::exp (low), std::exp (low + wide));
        return show();
    }
    if (band < 0 || over == Part::frame || amount == 0 || (drag != Drag::none && drag != Drag::dots)) return;
    if (e.mods.isShiftDown()) amount *= 0.2f;
    if (drag == Drag::dots)
    {
        for (int i = 0; i < maxBands; ++i)
            if (held[(size_t) i]) set (i, P::q, processor.value (i, P::q) * std::exp2 (amount * 1.5f));
        return show();
    }
    const auto kind = (Shape) (int) processor.value (band, P::shape);
    const bool cut = kind == Shape::lowCut || kind == Shape::highCut, level = hasGain (kind), ctrl = e.mods.isCommandDown(), alt = e.mods.isAltDown();
    std::vector<P::Field> fields;
    if (over == Part::hz) fields = { P::frequency };
    else if (over == Part::level) fields = { P::gain };
    else if (over == Part::kind) fields = { P::shape };
    else if (level && ctrl && alt) fields = { P::gain, P::range };
    else if (level && ctrl) fields = { P::gain };
    else if (level && alt) fields = { P::range };
    else fields = { cut && ! ctrl ? P::slope : P::q };
    const int was = selected;
    const auto all = group;
    if (! inGroup (band)) choose (band);
    else if (band != selected) chooseGroup (band, Group (group));
    const bool more = now - wheeled < 700 && fields == turning && band == turned;
    wheeled = now;
    turning = fields;
    turned = band;
    turnedOver = over;
    wheeledAt = e.position;
    if ((fields.front() == P::slope && ! e.mods.isShiftDown()) || fields.front() == P::shape)
    {
        notches = more ? notches + amount * 4 : amount > 0 ? 1.0f : -1.0f;
        while (std::abs (notches) >= 1)
        {
            const int by = notches > 0 ? 1 : -1;
            notches -= (float) by;
            if (fields.front() == P::slope) nextSlope (by, false);
            else apply (P::shape, (float) juce::jlimit (0, processor.parameter (band, P::shape).getAllValueStrings().size() - 1, (int) processor.value (band, P::shape) + by));
        }
    }
    else
    {
        open (band, fields, false, ! more);
        const auto from = [&] (P::Field f) { return start[(size_t) band][(size_t) f]; };
        if (fields.size() == 2)
        {
            const float by = juce::jlimit (std::max (-30 - from (P::gain), from (P::range) - 30), std::min (30 - from (P::gain), from (P::range) + 30), amount * 6);
            pull (P::gain, from (P::gain) + by);
            pull (P::range, from (P::range) - by);
        }
        else if (const auto f = fields.front(); f == P::frequency || f == P::q) pull (f, from (f) * std::exp2 (amount * (f == P::q ? 1.5f : 0.5f)));
        else pull (f, from (f) + amount * 6);
        close();
    }
    if (hit < 0 && was != selected) chooseGroup (was, all);
    look (e.position);
}

// Typing

void Graph::type (Part p)
{
    if (panel < 0) return;
    if (! inGroup (panel)) choose (panel);
    entry = { p, processor.parameter (panel, fieldOf (p)).getCurrentValueAsText(), true };
    show();
}

void Graph::finish (bool use)
{
    const auto done = std::exchange (entry, {});
    if (panel >= 0 && use && ! done.fresh && done.text.containsAnyOf ("0123456789"))
    {
        const auto f = fieldOf (done.part);
        const auto& p = processor.parameter (panel, f);
        const float v = p.convertFrom0to1 (p.getValueForText (done.text));
        if (panel != selected) chooseGroup (panel, Group (group));
        open (panel, { f });
        pull (f, v);
        close();
    }
    show();
}

bool Graph::write (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::returnKey) finish (true);
    else if (k == juce::KeyPress::escapeKey) finish (false);
    else if (k.getKeyCode() == juce::KeyPress::tabKey)
    {
        const bool level = hasGain (processor.band (panel).shape);
        std::vector<Part> all { Part::hz };
        if (level) all.push_back (Part::level);
        all.push_back (Part::width);
        const int at = (int) (std::find (all.begin(), all.end(), entry.part) - all.begin()), count = (int) all.size();
        const auto next = all[(size_t) ((at + (k.getModifiers().isShiftDown() ? count - 1 : 1)) % count)];
        finish (true);
        type (next);
    }
    else if (k == juce::KeyPress::backspaceKey || k == juce::KeyPress::deleteKey)
    {
        entry.text = entry.fresh ? juce::String() : entry.text.dropLastCharacters (1);
        entry.fresh = false;
    }
    else if (const auto c = k.getTextCharacter(); c >= 32 && c != 127 && ! k.getModifiers().isCommandDown())
    {
        entry.text = (entry.fresh ? juce::String() : entry.text) + juce::String::charToString (c);
        entry.fresh = false;
    }
    show();
    return true;
}

void Graph::focusLost (FocusChangeType)
{
    if (entry.part != Part::none) finish (true);
}

bool Graph::keyPressed (const juce::KeyPress& k)
{
    if (entry.part != Part::none) return write (k);
    const auto command = juce::ModifierKeys::commandModifier;
    if (sketching && k == juce::KeyPress::escapeKey) { sketching = false; stroke.clear(); drag = Drag::none; if (changed) changed(); }
    else if (restPicked && (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey)) { processor.undo.beginNewTransaction(); processor.put ("rest", 0); chooseRest (false); }
    else if (restPicked && k == juce::KeyPress::escapeKey) chooseRest (false);
    else if (selected >= 0 && (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey)) removeGroup();
    else if (k == juce::KeyPress::escapeKey && selected >= 0) choose (-1);
    else if (k == juce::KeyPress::leftKey) step (-1);
    else if (k == juce::KeyPress::rightKey) step (1);
    else if (k == juce::KeyPress ('c', command, 0)) copy();
    else if (k == juce::KeyPress ('v', command, 0)) paste();
    else if (k == juce::KeyPress ('a', command, 0)) selectAll();
    else if (k == juce::KeyPress ('z', command, 0)) { processor.tree.copyState(); return processor.undo.undo(); }
    else if (k == juce::KeyPress ('z', command | juce::ModifierKeys::shiftModifier, 0)) return processor.undo.redo();
    else return false;
    return true;
}
