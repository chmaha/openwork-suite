#include "Ear.h"
#include "Numbers.h"

using namespace openwork;

static double resonance (double q) { return 20 * std::log10 (q * std::numbers::sqrt2); }

Ear::Ear (P& p) : processor (p), history (p)
{
    setWantsKeyboardFocus (true);
    setOpaque (true);
    setTitle ("Sidechain filter graph");
    follow();
}

// State

void Ear::follow()
{
    history.follow();
    if (selected >= 0 && ! used (selected)) selected = -1;
    if (selected < 0 && held < 0)
        for (int i = P::bands; --i >= 0;)
            if (used (i)) selected = i;
    for (int i = 0; i < P::bands; ++i) group[(size_t) i] = used (i) && (i == selected || (selected >= 0 && group[(size_t) i]));
    watch (selected);
    share();
}

void Ear::share()
{
    {
        const std::lock_guard lock (guard);
        shared = { selected, over, held, group, box };
    }
    if (! ownThread()) repaint();
}

void Ear::choose (int band)
{
    if (! inGroup (band)) group = {};
    selected = band;
    if (band >= 0) group[(size_t) band] = true;
    watch (band);
    share();
    if (changed) changed();
}

// Several bands at once

void Ear::pick (int band, bool add)
{
    if (! add) group = {};
    if (band < 0) return choose (-1);
    if (add && inGroup (band) && picked() > 1)
    {
        group[(size_t) band] = false;
        const int next = selected != band ? selected : (int) std::distance (group.begin(), std::find (group.begin(), group.end(), true));
        return choose (next);
    }
    group[(size_t) band] = true;
    choose (band);
}

void Ear::pickAll()
{
    int last = -1;
    for (int i = 0; i < P::bands; ++i)
        if (used (i)) group[(size_t) (last = i)] = true;
    if (last >= 0) choose (selected >= 0 ? selected : last);
}

void Ear::removeGroup()
{
    processor.undo.beginNewTransaction();
    for (int i = 0; i < P::bands; ++i)
        if (inGroup (i)) processor.put (i, P::used, 0);
    over = held = -1;
    choose (-1);
}

void Ear::copy() const
{
    juce::XmlElement all ("OpenworkSidechainBands");
    for (int i = 0; i < P::bands; ++i)
    {
        if (! inGroup (i) || ! used (i)) continue;
        auto* e = all.createNewChildElement ("Band");
        for (int f = P::active; f < P::fields; ++f) e->setAttribute (P::id (0, (P::Field) f).fromFirstOccurrenceOf ("_", false, false), processor.value (i, (P::Field) f));
    }
    if (all.getNumChildElements() > 0) juce::SystemClipboard::copyTextToClipboard (all.toString());
}

bool Ear::holds() { return juce::SystemClipboard::getTextFromClipboard().contains ("OpenworkSidechainBands"); }

void Ear::paste()
{
    const auto all = juce::parseXML (juce::SystemClipboard::getTextFromClipboard());
    if (all == nullptr || ! all->hasTagName ("OpenworkSidechainBands")) return;
    processor.undo.beginNewTransaction();
    Group fresh {};
    int last = -1, slot = 0;
    for (const auto* e : all->getChildWithTagNameIterator ("Band"))
    {
        while (slot < P::bands && used (slot)) ++slot;
        if (slot == P::bands) break;
        for (int f = P::active; f < P::fields; ++f)
        {
            auto& p = processor.parameter (slot, (P::Field) f);
            const auto& r = p.getNormalisableRange();
            const double v = e->getDoubleAttribute (P::id (0, (P::Field) f).fromFirstOccurrenceOf ("_", false, false), p.convertFrom0to1 (p.getDefaultValue()));
            p.setValueNotifyingHost (p.convertTo0to1 (juce::jlimit (r.start, r.end, std::isfinite (v) ? (float) v : r.start)));
        }
        processor.put (slot, P::used, 1);
        fresh[(size_t) (last = slot)] = true;
    }
    if (last < 0) return;
    group = fresh;
    choose (last);
}

void Ear::each (P::Field f, float v)
{
    for (int i = 0; i < P::bands; ++i)
        if (inGroup (i) && used (i)) processor.put (i, f, v);
}

void Ear::watch (int band)
{
    if (band == watched) return;
    for (int f = 0; f < P::fields; ++f)
    {
        if (watched >= 0) processor.parameter (watched, (P::Field) f).removeListener (this);
        if (band >= 0) processor.parameter (band, (P::Field) f).addListener (this);
    }
    watched = band;
    moving = {};
}

void Ear::parameterGestureChanged (int index, bool starting)
{
    if (! juce::MessageManager::existsAndIsCurrentThread() || watched < 0) return;
    const int f = index - processor.parameter (watched, P::used).getParameterIndex();
    if (f <= P::used || f >= P::fields || moving[(size_t) f] == starting) return;
    if (starting)
    {
        if (std::none_of (moving.begin(), moving.end(), [] (bool m) { return m; })) kept = group;
        for (int i = 0; i < P::bands; ++i) start[(size_t) i][(size_t) f] = processor.value (i, (P::Field) f);
    }
    moving[(size_t) f] = starting;
    for (int i = 0; i < P::bands; ++i)
    {
        if (i == watched || ! kept[(size_t) i] || ! used (i)) continue;
        auto& p = processor.parameter (i, (P::Field) f);
        if (starting) p.beginChangeGesture();
        else p.endChangeGesture();
    }
}

void Ear::parameterValueChanged (int index, float v)
{
    if (! juce::MessageManager::existsAndIsCurrentThread() || watched < 0) return;
    const int f = index - processor.parameter (watched, P::used).getParameterIndex();
    if (f <= P::used || f >= P::fields || ! moving[(size_t) f]) return;
    const float from = start[(size_t) watched][(size_t) f], to = processor.parameter (watched, (P::Field) f).convertFrom0to1 (v);
    for (int i = 0; i < P::bands; ++i)
    {
        if (i == watched || ! kept[(size_t) i] || ! used (i)) continue;
        auto& p = processor.parameter (i, (P::Field) f);
        const auto& r = p.getNormalisableRange();
        const float own = start[(size_t) i][(size_t) f], goal = f == P::gain ? (std::abs (from) >= 1 ? own * to / from : own + to - from) : f == P::frequency || f == P::q ? own * to / from : to;
        p.setValueNotifyingHost (p.convertTo0to1 (juce::jlimit (r.start, r.end, goal)));
    }
}

double Ear::height (int i) const
{
    const auto b = processor.band (i);
    return eq::hasGain (b.shape) ? b.gain : resonance (b.q);
}

void Ear::raise (int i, double db)
{
    if (eq::hasGain (processor.band (i).shape)) processor.put (i, P::gain, (float) juce::jlimit (-30.0, 30.0, db));
    else processor.put (i, P::q, (float) juce::jlimit (0.1, 20.0, std::pow (10, db / 20) / std::numbers::sqrt2));
}

juce::Point<float> Ear::node (int i) const { return { toX (processor.value (i, P::frequency)), juce::jlimit (16.0f, (float) getHeight() - 34, toY (height (i))) }; }

int Ear::bandAt (juce::Point<float> at) const
{
    int best = -1;
    float nearest = 17;
    for (int i = 0; i < P::bands; ++i)
        if (used (i))
            if (const float d = node (i).getDistanceFrom (at) - (i == selected ? 2.0f : 0.0f); d < nearest) { nearest = d; best = i; }
    return best;
}

double Ear::levelOf (int i, double hz) const
{
    const auto b = processor.band (i);
    if (! b.on) return 0;
    return 10 * std::log10 (eq::analoguePower (eq::prototype (b.shape, b.order, b.frequency, b.gain, b.q, rate()), 2 * std::numbers::pi * hz / rate()) + 1e-12);
}

float Ear::lineAt (float x) const
{
    double sum = 0;
    for (int i = 0; i < P::bands; ++i)
        if (used (i) && (int) processor.value (i, P::place) == 0) sum += levelOf (i, toHz (x));
    return toY (sum);
}

int Ear::areaAt (juce::Point<float> at) const
{
    int best = -1;
    float least = 1.0e6f;
    const float zero = toY (0);
    for (int i = 0; i < P::bands; ++i)
    {
        if (! used (i)) continue;
        const float edge = toY (levelOf (i, toHz (at.x))), tall = std::abs (edge - zero);
        if (tall > 5 && tall < least && (at.y - zero) * (at.y - edge) <= 0) { least = tall; best = i; }
    }
    return best;
}

// Editing

void Ear::pickRun (int to)
{
    if (selected < 0) return choose (to);
    const float a = processor.value (selected, P::frequency), b = processor.value (to, P::frequency);
    group = {};
    for (int i = 0; i < P::bands; ++i)
        if (const float hz = processor.value (i, P::frequency); used (i) && hz >= juce::jmin (a, b) && hz <= juce::jmax (a, b)) group[(size_t) i] = true;
    choose (to);
}

void Ear::nextShape()
{
    processor.undo.beginNewTransaction();
    const int next = ((int) processor.value (selected, P::shape) + 1) % processor.parameter (selected, P::shape).getAllValueStrings().size();
    for (int i = 0; i < P::bands; ++i) if (inGroup (i) && used (i)) setShape (i, next);
}

void Ear::nextSlope (int way, bool round)
{
    const int all = (int) P::slopes.size();
    for (int i = 0; i < P::bands; ++i)
    {
        const auto kind = processor.band (i).shape;
        if (! inGroup (i) || ! used (i) || ! eq::hasSlope (kind)) continue;
        int step = (int) processor.value (i, P::slope);
        for (int tries = 0; tries < all; ++tries)
        {
            step += way;
            if (step < 0 || step >= all) { if (! round) break; step = (step + all) % all; }
            if (eq::slopeFits (kind, P::slopes[(size_t) step])) { processor.put (i, P::slope, (float) step); break; }
        }
    }
    if (changed) changed();
}

int Ear::add (juce::Point<float> at)
{
    int slot = -1;
    for (int i = P::bands; --i >= 0;)
        if (! used (i)) slot = i;
    if (slot < 0) return -1;
    const double hz = juce::jlimit (20.0, 20000.0, toHz (at.x));
    const auto shape = hz < 60 ? eq::Shape::lowCut : hz > 10000 ? eq::Shape::highCut : eq::Shape::bell;
    processor.undo.beginNewTransaction();
    for (int f = P::active; f < P::fields; ++f)
    {
        auto& p = processor.parameter (slot, (P::Field) f);
        p.setValueNotifyingHost (p.getDefaultValue());
    }
    processor.put (slot, P::shape, (float) shape);
    processor.put (slot, P::frequency, (float) hz);
    if (shape == eq::Shape::bell) processor.put (slot, P::gain, (float) juce::jlimit (-30.0, 30.0, toDb (at.y)));
    else processor.put (slot, P::q, 0.7071f);
    processor.put (slot, P::used, 1);
    choose (slot);
    return slot;
}

void Ear::remove (int i)
{
    if (i < 0) return;
    processor.undo.beginNewTransaction();
    processor.put (i, P::used, 0);
    over = held = -1;
    choose (-1);
}

void Ear::setShape (int i, int shape)
{
    const auto kind = (eq::Shape) shape;
    processor.put (i, P::shape, (float) shape);
    int step = (int) processor.value (i, P::slope);
    while (step > 0 && ! eq::slopeFits (kind, P::slopes[(size_t) step])) --step;
    while (step + 1 < (int) P::slopes.size() && ! eq::slopeFits (kind, P::slopes[(size_t) step])) ++step;
    if (eq::hasSlope (kind)) processor.put (i, P::slope, (float) step);
    if (changed) changed();
}

void Ear::fill (juce::PopupMenu& m, int i, P::Field f)
{
    const auto words = processor.parameter (i, f).getAllValueStrings();
    const auto kind = processor.band (i).shape;
    for (int k = 0; k < words.size(); ++k)
    {
        if (f == P::slope && ! eq::slopeFits (kind, P::slopes[(size_t) k])) continue;
        m.addItem (words[k], true, k == (int) processor.value (i, f), [this, i, f, k]
        {
            processor.undo.beginNewTransaction();
            for (int n = 0; n < P::bands; ++n)
            {
                if (n != i && ! (inGroup (i) && inGroup (n) && used (n))) continue;
                if (f == P::shape) setShape (n, k);
                else if (f != P::slope || eq::slopeFits (processor.band (n).shape, P::slopes[(size_t) k])) processor.put (n, f, (float) k);
            }
            if (changed) changed();
        });
    }
}

void Ear::choices (P::Field f, juce::Component& under)
{
    if (selected < 0) return;
    juce::PopupMenu m;
    m.setLookAndFeel (&getLookAndFeel());
    fill (m, selected, f);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (under));
}

void Ear::menu (int i)
{
    juce::PopupMenu m, shape, slope, place;
    for (auto* each : { &m, &shape, &slope, &place }) each->setLookAndFeel (&getLookAndFeel());
    fill (shape, i, P::shape);
    fill (slope, i, P::slope);
    fill (place, i, P::place);
    juce::PopupMenu rows;
    rows.setLookAndFeel (&getLookAndFeel());
    for (int g = 0; g < Speakers::groups; ++g)
        if (processor.speakers().offers (g) || (int) processor.value (i, P::reach) == g) rows.addItem (Speakers::groupName (g), true, (int) processor.value (i, P::reach) == g, [this, g] { processor.undo.beginNewTransaction(); each (P::reach, (float) g); });
    m.addSubMenu ("Shape", shape);
    m.addSubMenu ("Slope", slope, slope.getNumItems() > 0);
    m.addSubMenu ("Hears", place);
    if (processor.speakers().surround()) m.addSubMenu ("Speakers", rows);
    m.addSeparator();
    m.addItem ("Switched on", true, processor.value (i, P::active) > 0.5f, [this, i] { processor.undo.beginNewTransaction(); each (P::active, processor.value (i, P::active) > 0.5f ? 0.0f : 1.0f); });
    m.addItem (picked() > 1 ? "Copy bands" : "Copy band", [this] { copy(); });
    m.addItem ("Paste bands", holds(), false, [this] { paste(); });
    m.addItem (picked() > 1 ? "Remove bands" : "Remove band", [this] { removeGroup(); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
}

// Mouse

void Ear::mouseMove (const juce::MouseEvent& e)
{
    over = bandAt (e.position);
    setMouseCursor (over >= 0 || std::abs (e.position.y - lineAt (e.position.x)) < 7 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::CrosshairCursor);
    share();
}

void Ear::mouseExit (const juce::MouseEvent&)
{
    over = -1;
    share();
}

void Ear::mouseDown (const juce::MouseEvent& e)
{
    if (isShowing()) grabKeyboardFocus();
    const int i = bandAt (e.position);
    if (i < 0)
    {
        if (e.mods.isPopupMenu())
        {
            juce::PopupMenu m;
            m.setLookAndFeel (&getLookAndFeel());
            m.addItem ("Paste bands", holds(), false, [this] { paste(); });
            m.addItem ("Choose all", [this] { pickAll(); });
            return m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
        }
        if (! e.mods.isAnyModifierKeyDown() && std::abs (e.position.y - lineAt (e.position.x)) < 7)
        {
            const double hz = toHz (e.position.x);
            const int made = add ({ e.position.x, toY (0) });
            if (made < 0) return;
            processor.put (made, P::shape, (float) (hz < 60 ? eq::Shape::lowShelf : hz > 9000 ? eq::Shape::highShelf : eq::Shape::bell));
            processor.put (made, P::q, hz < 60 || hz > 9000 ? 0.7071f : 1.0f);
            madeAt = juce::Time::getMillisecondCounter();
            grasp (made);
            steady = true;
            return;
        }
        drawing = true;
        return;
    }
    if (e.mods.isPopupMenu()) { choose (i); return menu (i); }
    if (e.mods.isAnyModifierKeyDown()) { pressed = i; return; }
    choose (i);
    grasp (i);
}

void Ear::grasp (int i)
{
    processor.undo.beginNewTransaction();
    held = i;
    lock = 0;
    turns = steady = false;
    startHz = processor.value (i, P::frequency);
    startHeight = height (i);
    startQ = processor.value (i, P::q);
    for (auto f : { P::frequency, P::gain, P::q }) processor.parameter (i, f).beginChangeGesture();
    share();
}

void Ear::mouseDrag (const juce::MouseEvent& e)
{
    if (drawing)
    {
        box = juce::Rectangle<float> (e.mouseDownPosition, e.position).getIntersection (getLocalBounds().toFloat());
        Group inside {};
        int last = -1;
        for (int i = 0; i < P::bands; ++i)
            if (used (i) && box.contains (node (i))) inside[(size_t) (last = i)] = true;
        if (last >= 0)
        {
            group = inside;
            choose (inGroup (selected) ? selected : last);
        }
        return share();
    }
    if (pressed >= 0 && e.getDistanceFromDragStart() > 3)
    {
        const int i = std::exchange (pressed, -1);
        choose (i);
        grasp (i);
        turns = e.mods.isCommandDown();
    }
    if (held < 0) return;
    const auto moved = e.getOffsetFromDragStart().toFloat() * (e.mods.isShiftDown() ? 0.2f : 1.0f);
    if (turns) return processor.put (held, P::q, (float) juce::jlimit (0.1, 20.0, startQ * std::exp2 (-moved.y / 50)));
    if (! e.mods.isAltDown()) lock = 0;
    else if (lock == 0 && e.getDistanceFromDragStart() > 3) lock = std::abs (moved.x) > std::abs (moved.y) ? 1 : 2;
    if (steady && std::abs (moved.x) >= 14) steady = false;
    processor.put (held, P::frequency, lock == 2 || steady ? (float) startHz : (float) juce::jlimit (20.0, 20000.0, startHz * toHz (moved.x) / toHz (0)));
    if (lock != 1 && std::abs (moved.y) > 0) raise (held, startHeight + toDb (moved.y) - toDb (0));
}

void Ear::mouseUp (const juce::MouseEvent& e)
{
    if (held >= 0)
        for (auto f : { P::frequency, P::gain, P::q }) processor.parameter (held, f).endChangeGesture();
    held = -1;
    if (const int i = std::exchange (pressed, -1); i >= 0)
    {
        const auto& m = e.mods;
        if (m.isAltDown())
        {
            if (! inGroup (i)) choose (i);
            if (m.isCommandDown()) nextShape();
            else if (m.isShiftDown()) nextSlope (1, true);
            else { processor.undo.beginNewTransaction(); each (P::active, processor.value (i, P::active) > 0.5f ? 0.0f : 1.0f); }
        }
        else if (m.isShiftDown()) pickRun (i);
        else pick (i, true);
    }
    else if (drawing && ! e.mouseWasDraggedSinceMouseDown())
        if (const int area = areaAt (e.position); area >= 0) choose (area);
    drawing = false;
    box = {};
    over = bandAt (e.position);
    share();
}

void Ear::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (juce::Time::getMillisecondCounter() - madeAt < 700) return;
    const int i = bandAt (e.position);
    if (i < 0) { add (e.position); return; }
    processor.undo.beginNewTransaction();
    raise (i, 0);
}

void Ear::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int at = bandAt (e.position), i = at >= 0 ? at : selected;
    if (i < 0) return;
    const auto kind = processor.band (i).shape;
    if (e.mods.isCommandDown() && eq::hasGain (kind)) return processor.put (i, P::gain, juce::jlimit (-30.0f, 30.0f, processor.value (i, P::gain) + w.deltaY * (e.mods.isShiftDown() ? 1.0f : 6.0f)));
    if ((kind == eq::Shape::lowCut || kind == eq::Shape::highCut) && ! e.mods.isAnyModifierKeyDown())
    {
        wound += w.deltaY;
        if (std::abs (wound) < 0.12) return;
        if (! inGroup (i)) choose (i);
        nextSlope (wound > 0 ? 1 : -1, false);
        wound = 0;
        return;
    }
    for (int n = 0; n < P::bands; ++n)
        if (i >= 0 && (n == i || (inGroup (i) && inGroup (n) && used (n)))) processor.put (n, P::q, juce::jlimit (0.1f, 20.0f, processor.value (n, P::q) * std::exp2 (w.deltaY * (e.mods.isShiftDown() ? 0.4f : 2.0f))));
}

bool Ear::keyPressed (const juce::KeyPress& k)
{
    const auto command = juce::ModifierKeys::commandModifier;
    if (selected >= 0 && (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey)) { removeGroup(); return true; }
    if (k == juce::KeyPress ('a', command, 0)) { pickAll(); return true; }
    if (k == juce::KeyPress ('c', command, 0) && selected >= 0) { copy(); return true; }
    if (k == juce::KeyPress ('v', command, 0) && holds()) { paste(); return true; }
    if (k == juce::KeyPress ('z', command, 0)) return processor.undo.undo();
    if (k == juce::KeyPress ('z', command | juce::ModifierKeys::shiftModifier, 0)) return processor.undo.redo();
    return false;
}

// Drawing

void Ear::advance (double passed)
{
    if (! isVisible()) return;
    {
        const std::lock_guard lock (guard);
        now = shared;
    }
    const auto area = getLocalBounds().toFloat();
    const auto low = area.withTrimmedTop (area.getHeight() * 0.25f);
    before.advance (processor.keyBefore, passed);
    after.advance (processor.keyAfter, passed);
    input = before.path (low, rate(), false, -90, 0);
    heard = after.path (low, rate(), false, -90, 0);
    history.advance (passed, area.getWidth());
    const auto near = [passed] (float& v, float to) { v += (to - v) * (float) (1 - std::exp (-passed / 0.15)); };
    near (width, processor.width);
    near (sides, processor.sideDown);
}

juce::Path Ear::line (const Curve& level) const
{
    juce::Path p;
    for (float x = 0; x <= (float) getWidth() + 3; x += 3)
    {
        const juce::Point<float> at (x, juce::jlimit (-40.0f, (float) getHeight() + 40, toY (level (toHz (x)))));
        if (x <= 0) p.startNewSubPath (at);
        else p.lineTo (at);
    }
    return p;
}

void Ear::drawGrid (juce::Graphics& g, juce::Rectangle<float> a) const
{
    after.grid (g, a);
    for (int db = -24; db <= 24; db += 12)
    {
        g.setColour (Skin::rim.withAlpha (db == 0 ? 0.8f : 0.3f));
        g.fillRect (0.0f, toY (db), a.getWidth(), 1.0f);
        g.setColour (Skin::muted);
        g.drawText ((db > 0 ? "+" : "") + juce::String (db) + (db == 0 ? " dB" : ""), juce::Rectangle<float> (a.getRight() - 64, toY (db) - 16, 54, 14), juce::Justification::right);
    }
}

void Ear::drawReduction (juce::Graphics& g, juce::Rectangle<float> a) const
{
    const auto& shown = history.shown;
    if (shown.size() > 1)
    {
        const auto deep = [&] (size_t i) { return juce::jlimit (0.0f, a.getHeight() * 0.4f, std::abs (shown[i].down) * a.getHeight() * 0.0135f); };
        juce::Path edge;
        edge.startNewSubPath (history.start, deep (0));
        for (size_t i = 1; i < shown.size(); ++i) edge.lineTo (history.start + (float) i * history.wide, deep (i));
        edge.lineTo (juce::jmax (a.getRight(), edge.getCurrentPosition().x), deep (shown.size() - 1));
        auto body = edge;
        body.lineTo (edge.getCurrentPosition().x, 0);
        body.lineTo (history.start, 0);
        body.closeSubPath();
        g.setColour (Skin::glass (2).withAlpha (0.2f));
        g.fillPath (body);
        g.setColour (Skin::glass (0).withAlpha (0.65f));
        g.strokePath (edge, juce::PathStrokeType (1.2f));
    }
    const auto number = [] (float down) { return (down < -0.05f ? "+" : "") + fixed (std::abs (down) < 0.05f ? 0.0 : (double) -down, 1) + " dB"; };
    const auto target = (compressor::Target) processor.pick ("target");
    const bool apart = target == compressor::Target::apart;
    g.setColour (Skin::ivory);
    g.setFont (Skin::font (20, Skin::light));
    g.drawText ((apart ? "Mid " : "") + number (history.strongest), juce::Rectangle<float> (14, 10, 190, 26), juce::Justification::left);
    if (! apart) return;
    g.drawText ("Sides " + number (sides), juce::Rectangle<float> (14, 36, 190, 26), juce::Justification::left);
    g.setColour (Skin::muted);
    g.setFont (Skin::font (13));
    g.drawText ("Width now " + (width < -90 ? juce::String ("--") : fixed (width, 1) + " dB"), juce::Rectangle<float> (14, 64, 190, 18), juce::Justification::left);
}

void Ear::drawNodes (juce::Graphics& g) const
{
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < P::bands; ++i)
        {
            const bool chosenOne = i == now.selected;
            if (! used (i) || chosenOne != (pass == 1)) continue;
            const auto tint = Skin::glass (i).withMultipliedAlpha (processor.value (i, P::active) > 0.5f ? 1.0f : 0.4f);
            const auto at = node (i);
            if (chosenOne || i == now.over)
            {
                g.setGradientFill (juce::ColourGradient (tint.withAlpha (0.5f), at.x, at.y, tint.withAlpha (0.0f), at.x + 32, at.y, true));
                g.fillEllipse (juce::Rectangle<float> (64, 64).withCentre (at));
            }
            const float r = chosenOne ? 13.0f : i == now.over ? 12.0f : 10.5f;
            const auto pane = Skin::lozenge (at, r);
            g.setGradientFill (juce::ColourGradient (tint.brighter (0.45f), at.x, at.y - r, tint.darker (0.12f), at.x, at.y + r, false));
            g.fillPath (pane);
            const bool joined = now.group[(size_t) i];
            g.setColour (joined ? Skin::ivory.withAlpha (chosenOne ? 1.0f : 0.75f) : Skin::night.withAlpha (0.85f));
            g.strokePath (pane, juce::PathStrokeType (chosenOne ? 2.0f : 1.5f));
            g.setColour (Skin::night);
            g.setFont (Skin::font (11.5f, Skin::bold));
            const int place = (int) processor.value (i, P::place);
            g.drawText (place == 0 ? juce::String (i + 1) : juce::String (place == 1 ? "M" : "S"), juce::Rectangle<float> (26, 16).withCentre (at), juce::Justification::centred);
            if (const int where = (int) processor.value (i, P::reach); where > 0 && processor.speakers().surround())
            {
                g.setColour (tint);
                g.setFont (Skin::font (11));
                g.drawText (Speakers::groupName (where), juce::Rectangle<float> (80, 12).withCentre ({ at.x, at.y + r + 8 }), juce::Justification::centred);
            }
        }
}

void Ear::draw (juce::Graphics& g, juce::Rectangle<float> a, float)
{
    g.setGradientFill (juce::ColourGradient (Skin::dusk, a.getCentreX(), 0, Skin::night, a.getCentreX(), a.getBottom(), false));
    g.fillRect (a);
    drawGrid (g, a);
    const bool hears = processor.hears();
    if (hears)
        for (const auto& [path, tint, solid, edge] : { std::tuple { &input, Skin::glass (4), 0.12f, 0.0f }, { &heard, Skin::glass (6), 0.14f, 0.5f } })
        {
            if (path->isEmpty()) continue;
            auto body = *path;
            body.lineTo (a.getRight() + 4, a.getBottom());
            body.lineTo (0, a.getBottom());
            body.closeSubPath();
            g.setColour (tint.withAlpha (solid));
            g.fillPath (body);
            g.setColour (tint.withAlpha (edge));
            if (edge > 0) g.strokePath (*path, juce::PathStrokeType (1.2f));
        }
    drawReduction (g, a);

    std::array<eq::Band, P::bands> all;
    std::array<eq::Design, P::bands> designs;
    std::array<bool, 3> placed {};
    const auto lane = [] (eq::Place p) { return p == eq::Place::mid ? 1 : p == eq::Place::side ? 2 : 0; };
    for (size_t i = 0; i < all.size(); ++i)
    {
        all[i] = processor.band ((int) i);
        if (! all[i].on) continue;
        designs[i] = eq::prototype (all[i].shape, all[i].order, all[i].frequency, all[i].gain, all[i].q, rate());
        placed[(size_t) lane (all[i].place)] = true;
    }
    const auto level = [&] (size_t i, double hz) { return 10 * std::log10 (eq::analoguePower (designs[i], 2 * std::numbers::pi * hz / rate()) + 1e-12); };
    if (now.selected >= 0 && all[(size_t) now.selected].on)
    {
        auto one = line ([&] (double hz) { return level ((size_t) now.selected, hz); });
        one.lineTo ((float) getWidth() + 3, toY (0));
        one.lineTo (0, toY (0));
        one.closeSubPath();
        g.setColour (Skin::glass (now.selected).withAlpha (0.2f));
        g.fillPath (one);
    }
    const auto total = [&] (int which) { return line ([&, which] (double hz) { double sum = 0; for (size_t i = 0; i < all.size(); ++i) if (all[i].on && (lane (all[i].place) == 0 || lane (all[i].place) == which)) sum += level (i, hz); return sum; }); };
    for (int which = 1; which < 3; ++which)
    {
        if (! placed[(size_t) which]) continue;
        const auto path = total (which);
        g.setColour (Skin::glass (which == 1 ? 3 : 6));
        g.strokePath (path, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved));
    }
    const auto whole = total (0);
    for (const auto& [thick, alpha] : { std::pair { 9.0f, 0.06f }, { 2.4f, hears ? 1.0f : 0.35f } })
    {
        g.setColour (Skin::ivory.withAlpha (alpha));
        g.strokePath (whole, juce::PathStrokeType (thick, juce::PathStrokeType::curved));
    }
    drawNodes (g);
    if (! now.box.isEmpty())
    {
        g.setColour (Skin::ivory.withAlpha (0.06f));
        g.fillRect (now.box);
        g.setColour (Skin::ivory.withAlpha (0.4f));
        g.drawRect (now.box, 1);
    }
    if (now.held >= 0)
    {
        const auto at = node (now.held);
        const auto text = [&] (P::Field f) { return processor.parameter (now.held, f).getCurrentValueAsText(); };
        const auto words = text (P::frequency) + "    " + (eq::hasGain (all[(size_t) now.held].shape) ? text (P::gain) : "Q " + text (P::q));
        auto box = juce::Rectangle<float> (150, 26).withCentre ({ juce::jlimit (83.0f, a.getRight() - 83, at.x), at.y < 60 ? at.y + 34 : at.y - 34 });
        g.setColour (Skin::panel.withAlpha (0.94f));
        g.fillRoundedRectangle (box, 8);
        g.setColour (Skin::ivory);
        g.setFont (Skin::font (13));
        g.drawText (words, box, juce::Justification::centred);
    }
    if (hears) return;
    g.setColour (Skin::muted);
    g.setFont (Skin::font (15));
    g.drawText ("The beat and MIDI notes are not filtered", juce::Rectangle<float> (a.getWidth(), 24).withY (toY (0) - 40), juce::Justification::centred);
}
