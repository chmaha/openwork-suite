#include "Editor.h"
#include "Music.h"
#include "Numbers.h"

using namespace openwork;
using juce::Colour;

static constexpr double quickest = 0.15, slowest = 32, lifetime = 1.1;

// Graph

Curves::Curves (ReverbProcessor& p) : processor (p)
{
    setWantsKeyboardFocus (true);
    setOpaque (true);
    setTitle ("Decay and tone graph");
    mode = -1;
    follow();
}

void Curves::follow()
{
    const int wanted = processor.view ("graph", 0);
    tail = processor.view ("tail", 1);
    span = processor.view ("tonescale", 24);
    if (wanted != mode)
    {
        mode = wanted;
        hovered = dragged = -1;
        ghost = -1;
        int first = -1;
        for (int i = P::bands; --i >= 0;)
            if (used (i)) first = i;
        choose (first);
    }
    if (selected >= 0 && ! used (selected)) choose (-1);
    share();
}

void Curves::share()
{
    {
        const std::lock_guard lock (guard);
        shared = { mode, selected, dragged, hovered, ghost, group, lasso, tail, snaps(), (int) tuning(), far, farGhost, processor.view ("room", 0) != 0 ? processor.view ("music", 0) : 0 };
    }
    if (! ownThread()) repaint();
}

void Curves::choose (int band)
{
    selected = band;
    group = {};
    if (band >= 0) group[(size_t) band] = true;
    if (changed) changed();
    share();
}

Curves::Scene Curves::scene (const reverb::Settings& settings) const
{
    Scene s;
    s.decay.set (settings, rate());
    for (size_t g = 0; g < 2; ++g)
        for (size_t i = 0; i < P::bands; ++i)
        {
            const auto& b = g == 0 ? settings.times[i] : settings.tones[i];
            s.on[g * P::bands + i] = b.on;
            s.there[g * P::bands + i] = processor.value ((int) g, (int) i, P::on) > 0.5f;
            if (const auto c = g == 0 ? reverb::Reverb::shaped (b) : b; b.on) s.one[g * P::bands + i] = eq::prototype (c.shape, c.order, c.frequency, c.gain, c.q, rate());
        }
    return s;
}

double Curves::level (const eq::Design& d, double hz, double rate) { return 10 * std::log10 (eq::analoguePower (d, 2 * std::numbers::pi * hz / rate) + 1e-20); }

double Curves::total (const Scene& s, int g, double hz, int without) const
{
    double sum = g == 0 ? 20 * std::log10 (s.decay.seconds (hz)) : 0;
    for (int i = 0; i < P::bands; ++i)
        if (s.on[(size_t) (g * P::bands + i)] && (g == 1 ? i != without : i == without)) sum += (g == 1 ? 1 : -1) * level (s.one[(size_t) (g * P::bands + i)], hz, rate());
    return sum;
}

float Curves::toY (int g, double db) const
{
    const float h = (float) getHeight() - 26;
    if (g == 1) return h * (float) (0.5 - db / (2 * span));
    return (float) juce::jmap (db, 20 * std::log10 (quickest), 20 * std::log10 (slowest), (double) h, 8.0);
}

double Curves::toLevel (int g, float y) const
{
    const float h = (float) getHeight() - 26;
    if (g == 1) return (0.5 - y / h) * 2 * span;
    return juce::jmap ((double) y, (double) h, 8.0, 20 * std::log10 (quickest), 20 * std::log10 (slowest));
}

juce::Point<float> Curves::handle (const Scene& s, int g, int i) const
{
    const double hz = processor.value (g, i, P::frequency);
    return { toX (hz), juce::jlimit (12.0f, (float) getHeight() - 34, toY (g, total (s, g, hz))) };
}

juce::Point<float> Curves::handle (int i) const { return handle (scene (processor.settings()), mode, i); }
juce::Point<float> Curves::onLine (float x) const { return { x, toY (mode, total (scene (processor.settings()), mode, toHz (x))) }; }

// Editing

void Curves::setGain (int i, double db) { processor.put (mode, i, P::amount, mode == 0 ? (float) juce::jlimit (12.5, 400.0, 100 * std::pow (10, db / 20)) : (float) juce::jlimit (-30.0, 30.0, db)); }

int Curves::make (int shape, double hz, double gain)
{
    for (int i = 0; i < P::bands; ++i)
    {
        if (used (i)) continue;
        processor.undo.beginNewTransaction();
        processor.put (mode, i, P::shape, (float) shape);
        processor.put (mode, i, P::frequency, (float) juce::jlimit (20.0, 20000.0, hz));
        processor.put (mode, i, P::q, 0.71f);
        setGain (i, gain);
        if (processor.speakers().has (Speakers::lfe)) processor.put (mode, i, P::reach, Speakers::notLfe);
        processor.put (mode, i, P::on, 1);
        choose (i);
        return i;
    }
    return -1;
}

int Curves::addOnLine (float x) { const double hz = toHz (x); return make (hz < 60 ? 1 : hz > 9000 ? 2 : 0, hz, 0); }

void Curves::putAll (P::Field f, float v)
{
    processor.undo.beginNewTransaction();
    for (int i = 0; i < P::bands; ++i)
        if (inGroup (i) && used (i)) processor.put (mode, i, f, v);
}

void Curves::flip() { if (selected >= 0) putAll (P::off, processor.value (mode, selected, P::off) > 0.5f ? 0.0f : 1.0f); }

int Curves::add (juce::Point<float> at)
{
    const double hz = juce::jlimit (20.0, 20000.0, toHz (at.x)), over = toLevel (mode, at.y) - total (scene (processor.settings()), mode, hz);
    if (mode == 0 && toLevel (0, at.y) < 20 * std::log10 (0.3)) return make (3, hz, 0);
    const int shape = mode == 1 && hz < 40 ? 3 : mode == 1 && hz > 14000 ? 4 : hz < 90 ? 1 : hz > 7000 ? 2 : 0;
    return make (shape, hz, shape == 0 ? over : shape < 3 ? 2 * over : 0);
}

void Curves::remove (int i)
{
    if (i < 0) return;
    for (int f = 0; f < P::fields; ++f)
    {
        if (! P::has (mode, f)) continue;
        auto* p = processor.tree.getParameter (P::id (mode, i, (P::Field) f));
        p->beginChangeGesture();
        p->setValueNotifyingHost (f == P::on ? 0 : p->getDefaultValue());
        p->endChangeGesture();
    }
    hovered = -1;
    if (selected == i) choose (-1);
    else { group[(size_t) i] = false; share(); }
}

void Curves::removeGroup()
{
    processor.undo.beginNewTransaction();
    const auto doomed = group;
    for (int i = 0; i < P::bands; ++i)
        if (doomed[(size_t) i] && used (i)) remove (i);
    choose (-1);
}

void Curves::selectAll()
{
    int first = -1;
    for (int i = P::bands; --i >= 0;)
        if (used (i)) first = i;
    choose (first);
    for (int i = 0; i < P::bands; ++i) group[(size_t) i] = used (i);
    share();
}

void Curves::copy() const
{
    juce::XmlElement all (mode == 0 ? "OpenworkReverbDecay" : "OpenworkReverbTone");
    for (int i = 0; i < P::bands; ++i)
    {
        if (! inGroup (i) || ! used (i)) continue;
        auto* one = all.createNewChildElement ("Point");
        for (int f = P::shape; f < P::fields; ++f) if (P::has (mode, f)) one->setAttribute (P::id (0, 0, (P::Field) f).fromFirstOccurrenceOf ("_", false, false), processor.value (mode, i, (P::Field) f));
    }
    if (all.getNumChildElements() > 0) juce::SystemClipboard::copyTextToClipboard (all.toString());
}

void Curves::paste()
{
    const auto all = juce::parseXML (juce::SystemClipboard::getTextFromClipboard());
    if (all == nullptr || ! all->hasTagName (mode == 0 ? "OpenworkReverbDecay" : "OpenworkReverbTone")) return;
    processor.undo.beginNewTransaction();
    Set made {};
    int first = -1, slot = 0;
    for (const auto* one : all->getChildIterator())
    {
        while (slot < P::bands && used (slot)) ++slot;
        if (slot == P::bands) break;
        for (int f = P::shape; f < P::fields; ++f)
        {
            if (! P::has (mode, f)) continue;
            const auto name = P::id (0, 0, (P::Field) f).fromFirstOccurrenceOf ("_", false, false);
            const auto& r = processor.tree.getParameterRange (P::id (mode, slot, (P::Field) f));
            if (one->hasAttribute (name)) processor.put (mode, slot, (P::Field) f, juce::jlimit (r.start, r.end, (float) one->getDoubleAttribute (name)));
        }
        processor.put (mode, slot, P::on, 1);
        made[(size_t) slot] = true;
        if (first < 0) first = slot;
    }
    if (first < 0) return;
    choose (first);
    group = made;
    share();
}

void Curves::options (juce::PopupMenu& m, P::Field f)
{
    if (selected < 0) return;
    const auto words = processor.tree.getParameter (P::id (mode, selected, f))->getAllValueStrings();
    for (int k = 0; k < words.size(); ++k) m.addItem (words[k], true, k == (int) processor.value (mode, selected, f), [this, f, k] { putAll (f, (float) k); });
}

void Curves::options (P::Field f, juce::Component& under)
{
    juce::PopupMenu m;
    m.setLookAndFeel (&getLookAndFeel());
    options (m, f);
    if (selected >= 0) m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (under));
}

void Curves::menu (int i)
{
    juce::PopupMenu m, kinds, steps, parts, rows;
    m.setLookAndFeel (&getLookAndFeel());
    options (kinds, P::shape);
    m.addSubMenu ("Shape", kinds);
    if (mode == 1)
    {
        options (steps, P::slope);
        options (parts, P::place);
        m.addSubMenu ("Slope", steps, ! hasGain (i) && processor.band (mode, i).shape != eq::Shape::notch);
        m.addSubMenu ("Works on", parts);
    }
    if (processor.speakers().surround() || processor.group (mode, i) > 0)
    {
        for (int g = 0; g < Speakers::groups; ++g)
            if (processor.speakers().offers (g) || processor.group (mode, i) == g) rows.addItem (Speakers::groupName (g), true, processor.group (mode, i) == g, [this, g] { putAll (P::reach, (float) g); });
        m.addSubMenu ("Speakers", rows);
    }
    m.addItem ("Switched on", true, processor.value (mode, i, P::off) < 0.5f, [this] { flip(); });
    m.addItem (mode == 0 ? "Reset decay" : "Reset gain", [this]
    {
        processor.undo.beginNewTransaction();
        for (int b = 0; b < P::bands; ++b)
            if (inGroup (b) && used (b)) setGain (b, 0);
    });
    m.addItem ("Copy", [this] { copy(); });
    m.addSeparator();
    m.addItem (std::count (group.begin(), group.end(), true) > 1 ? "Remove points" : "Remove point", [this] { removeGroup(); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
}

void Curves::background()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&getLookAndFeel());
    m.addItem ("Paste points", juce::SystemClipboard::getTextFromClipboard().contains (mode == 0 ? "OpenworkReverbDecay" : "OpenworkReverbTone"), false, [this] { paste(); });
    m.addItem ("Select all", [this] { selectAll(); });
    m.addItem (juce::String::fromUTF8 ("Match an impulse response\xe2\x80\xa6"), [this] { if (asked) asked(); });
    if (mode == 1)
    {
        m.addSectionHeader ("Scale");
        for (int db : { 6, 12, 24, 36 }) m.addItem (juce::String::fromUTF8 ("\xc2\xb1") + juce::String (db) + " dB", true, span == db, [this, db] { processor.show ("tonescale", db); follow(); });
    }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
}

// Mouse

int Curves::bandAt (juce::Point<float> at, int g) const
{
    const auto s = scene (processor.settings());
    int best = -1;
    float nearest = g == mode ? 17 : 13;
    for (int i = 0; i < P::bands; ++i)
    {
        if (processor.value (g, i, P::on) < 0.5f) continue;
        if (const float d = handle (s, g, i).getDistanceFrom (at) - (g == mode && i == selected ? 3.0f : 0.0f); d < nearest) { nearest = d; best = i; }
    }
    return best;
}

int Curves::areaAt (juce::Point<float> at) const
{
    const auto s = scene (processor.settings());
    const double hz = toHz (at.x);
    const auto own = [&] (int i) { const auto k = (size_t) (mode * P::bands + i); return s.on[k] ? level (s.one[k], hz, rate()) : 0.0; };
    double floor = 0;
    if (mode == 0)
    {
        floor = total (s, 0, hz);
        for (int i = 0; i < P::bands; ++i) floor -= own (i);
    }
    int best = -1;
    float least = 1.0e6f;
    for (int i = 0; i < P::bands; ++i)
    {
        const float a = toY (mode, floor), b = toY (mode, floor + own (i)), tall = std::abs (a - b);
        if (tall > 5 && tall < least && (at.y - a) * (at.y - b) <= 0) { least = tall; best = i; }
    }
    return best;
}

float Curves::lineAt (juce::Point<float> at, int g) const
{
    if (at.x < toX (20) || at.x > toX (20000) || at.y > foot() || std::abs (toY (g, total (scene (processor.settings()), g, toHz (at.x))) - at.y) >= 11) return -1;
    for (int i = 0; i < P::bands; ++i)
        if (processor.value (g, i, P::on) < 0.5f) return at.x;
    return -1;
}

void Curves::look (juce::Point<float> at)
{
    hovered = bandAt (at, mode);
    far = hovered < 0 ? bandAt (at, 1 - mode) : -1;
    ghost = hovered < 0 && far < 0 ? lineAt (at, mode) : -1;
    farGhost = hovered < 0 && far < 0 && ghost < 0 ? lineAt (at, 1 - mode) : -1;
    setMouseCursor (hovered >= 0 || far >= 0 || ghost >= 0 || farGhost >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    share();
}

void Curves::mouseExit (const juce::MouseEvent&)
{
    hovered = far = -1;
    ghost = farGhost = -1;
    share();
}

void Curves::grab (int band)
{
    dragged = band;
    lock = 0;
    const auto s = scene (processor.settings());
    for (int i = 0; i < P::bands; ++i)
    {
        if (! inGroup (i) || ! used (i)) continue;
        const double hz = processor.value (mode, i, P::frequency);
        startX[(size_t) i] = toX (hz);
        startY[(size_t) i] = toY (mode, total (s, mode, hz));
        startGain[(size_t) i] = processor.band (mode, i).gain;
        startQ[(size_t) i] = processor.value (mode, i, P::q);
        for (auto f : { P::frequency, P::amount, P::q }) processor.tree.getParameter (P::id (mode, i, f))->beginChangeGesture();
    }
    share();
}

void Curves::begin (int hit)
{
    if (! inGroup (hit)) choose (hit);
    else if (hit != selected)
    {
        const auto keep = group;
        choose (hit);
        group = keep;
    }
}

void Curves::mouseDown (const juce::MouseEvent& e)
{
    if (isShowing()) grabKeyboardFocus();
    look (e.position);
    origin = e.position;
    pending = -1;
    turning = false;
    const bool popup = e.mods.isPopupMenu(), more = e.mods.isShiftDown() || e.mods.isCommandDown();
    if (snaps() && e.position.y > foot())
    {
        if (popup) return scaleMenu();
        if (selected < 0) return;
        processor.undo.beginNewTransaction();
        processor.put (mode, selected, P::frequency, (float) juce::jlimit (20.0, 20000.0, keys::nearest (toHz (e.position.x), tuning())));
        return share();
    }
    if (far >= 0 || farGhost >= 0)
    {
        processor.show ("graph", 1 - mode);
        follow();
        look (e.position);
    }
    if (hovered < 0 && ghost >= 0 && ! popup && ! more)
    {
        ghost = -1;
        if (const int made = addOnLine (e.position.x); made >= 0) grab (made);
        return;
    }
    if (hovered < 0)
    {
        if (popup) return background();
        before = more ? group : Set {};
        if (! more) choose (areaAt (e.position));
        lasso = { e.position, e.position };
        return;
    }
    if (popup) { begin (hovered); return menu (hovered); }
    if (more || e.mods.isAltDown()) { pending = hovered; return; }
    begin (hovered);
    processor.undo.beginNewTransaction();
    grab (hovered);
}

void Curves::mouseDrag (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    const auto moved = (e.position - origin) * (e.mods.isShiftDown() ? 0.2f : 1.0f);
    if (pending >= 0)
    {
        if (e.position.getDistanceFrom (origin) < 3) return;
        const int hit = std::exchange (pending, -1);
        begin (hit);
        turning = e.mods.isCommandDown();
        processor.undo.beginNewTransaction();
        grab (hit);
    }
    if (dragged < 0)
    {
        if (moved.getDistanceFromOrigin() < 3 && lasso.isEmpty()) return;
        lasso = { origin, e.position };
        const auto s = scene (processor.settings());
        int lead = -1;
        auto inside = before;
        for (int i = 0; i < P::bands; ++i)
        {
            if (! used (i)) { inside[(size_t) i] = false; continue; }
            if (lasso.contains (handle (s, mode, i))) inside[(size_t) i] = true;
            if (inside[(size_t) i] && lead < 0) lead = i;
        }
        if (inside != group)
        {
            choose (lead);
            group = inside;
        }
        share();
        return;
    }
    if (turning)
    {
        for (int i = 0; i < P::bands; ++i)
            if (inGroup (i) && used (i)) processor.put (mode, i, P::q, juce::jlimit (0.1f, mode == 0 ? 10.0f : 18.0f, (float) (startQ[(size_t) i] * std::exp2 (-moved.y / 45))));
        share();
        return;
    }
    if (! e.mods.isAltDown()) lock = 0;
    else if (lock == 0)
    {
        if (moved.getDistanceFromOrigin() < 3) return;
        lock = std::abs (moved.x) > std::abs (moved.y) ? 1 : 2;
    }
    const bool alone = std::count (group.begin(), group.end(), true) == 1;
    const auto lead = (size_t) dragged;
    const double times = processor.band (mode, dragged).shape == eq::Shape::bell ? 1 : 2, step = lock == 1 ? 0 : times * (toLevel (mode, startY[lead] + moved.y) - toLevel (mode, startY[lead]));
    const bool scales = hasGain (dragged) && std::abs (startGain[lead]) > 0.5;
    const double share_ = scales ? (startGain[lead] + step) / startGain[lead] : 1;
    for (int i = 0; i < P::bands; ++i)
    {
        if (! inGroup (i) || ! used (i)) continue;
        const auto n = (size_t) i;
        double hz = juce::jlimit (20.0, 20000.0, toHz (startX[n] + (lock == 2 ? 0 : moved.x)));
        if (snaps() && lock != 2 && ! e.mods.isShiftDown()) hz = juce::jlimit (20.0, 20000.0, keys::nearest (hz, tuning()));
        processor.put (mode, i, P::frequency, (float) hz);
        if (! hasGain (i) || lock == 1) continue;
        if (alone) setGain (i, times * (toLevel (mode, startY[n] + moved.y) - total (scene (processor.settings()), mode, hz, i)));
        else setGain (i, scales ? startGain[n] * share_ : startGain[n] + step);
    }
    share();
}

void Curves::mouseUp (const juce::MouseEvent& e)
{
    const bool still = e.position.getDistanceFrom (origin) < 3;
    const auto box = std::exchange (lasso, {});
    if (dragged >= 0)
        for (int i = 0; i < P::bands; ++i)
            if (inGroup (i) && used (i))
                for (auto f : { P::frequency, P::amount, P::q }) processor.tree.getParameter (P::id (mode, i, f))->endChangeGesture();
    const bool idle = std::exchange (dragged, -1) < 0;
    turning = false;
    if (const int hit = std::exchange (pending, -1); hit >= 0)
    {
        if (e.mods.isAltDown())
        {
            begin (hit);
            if (e.mods.isCommandDown()) nextShape();
            else if (e.mods.isShiftDown()) nextSlope();
            else flip();
        }
        else if (e.mods.isShiftDown()) selectRun (hit);
        else
        {
            auto next = group;
            next[(size_t) hit] = ! next[(size_t) hit];
            int lead = next[(size_t) hit] ? hit : -1;
            for (int i = 0; i < P::bands && lead < 0; ++i)
                if (next[(size_t) i]) lead = i;
            choose (lead);
            group = next;
        }
    }
    else if (idle && still && box.isEmpty() && e.mods.isCommandDown() && ! e.mods.isPopupMenu() && hovered < 0 && e.position.y < foot())
    {
        const auto keep = before;
        if (add (e.position) >= 0)
            for (size_t i = 0; i < P::bands; ++i) group[i] = group[i] || keep[i];
    }
    look (e.position);
}

void Curves::selectRun (int hit)
{
    if (selected < 0) return choose (hit);
    const float a = processor.value (mode, selected, P::frequency), b = processor.value (mode, hit, P::frequency);
    const int lead = selected;
    choose (lead);
    for (int i = 0; i < P::bands; ++i)
        if (const float hz = processor.value (mode, i, P::frequency); used (i) && hz >= std::min (a, b) && hz <= std::max (a, b)) group[(size_t) i] = true;
    share();
}

void Curves::nextShape()
{
    if (selected < 0) return;
    const int all = processor.tree.getParameter (P::id (mode, selected, P::shape))->getNumSteps();
    putAll (P::shape, (float) (((int) processor.value (mode, selected, P::shape) + 1) % all));
}

void Curves::nextSlope()
{
    if (selected < 0 || mode == 0) return;
    const int all = processor.tree.getParameter (P::id (mode, selected, P::slope))->getNumSteps();
    putAll (P::slope, (float) (((int) processor.value (mode, selected, P::slope) + 1) % all));
}

void Curves::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.mods.isAnyModifierKeyDown() || e.position.y > foot()) return;
    if (const int i = bandAt (e.position, mode); i < 0) add (e.position);
    else
    {
        choose (i);
        if (typed) typed();
    }
    look (e.position);
}

void Curves::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int hit = bandAt (e.position, mode), i = hit >= 0 ? hit : selected;
    if (i < 0) return;
    if (const auto time = juce::Time::getMillisecondCounter(); dragged < 0 && time - std::exchange (wheeled, time) > 500) processor.undo.beginNewTransaction();
    for (int k = 0; k < P::bands; ++k)
        if (used (k) && (k == i || (inGroup (i) && inGroup (k)))) processor.put (mode, k, P::q, juce::jlimit (0.1f, mode == 0 ? 10.0f : 18.0f, processor.value (mode, k, P::q) * std::pow (2.0f, w.deltaY * (e.mods.isShiftDown() ? 0.3f : 1.5f))));
}

void Curves::scaleMenu()
{
    juce::PopupMenu m, tunings;
    m.setLookAndFeel (&getLookAndFeel());
    m.addItem ("Piano keys", true, snaps(), [this] { processor.show ("keys", snaps() ? 0 : 1); follow(); if (changed) changed(); });
    for (int a : { 392, 415, 430, 432, 440, 441, 442, 443, 444, 466 }) tunings.addItem (juce::String (a) + " Hz", true, processor.view ("tuning", 440) == a, [this, a] { processor.show ("tuning", a); follow(); });
    m.addSubMenu ("Tuning of A4", tunings);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
}

bool Curves::keyPressed (const juce::KeyPress& k)
{
    const auto command = juce::ModifierKeys::commandModifier;
    if (selected >= 0 && (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey)) { removeGroup(); return true; }
    if (k == juce::KeyPress::escapeKey && selected >= 0) { choose (-1); return true; }
    if (k == juce::KeyPress ('c', command, 0)) { copy(); return true; }
    if (k == juce::KeyPress ('v', command, 0)) { paste(); return true; }
    if (k == juce::KeyPress ('a', command, 0)) { selectAll(); return true; }
    if (k == juce::KeyPress ('z', command, 0)) return processor.undo.undo();
    if (k == juce::KeyPress ('z', command | juce::ModifierKeys::shiftModifier, 0)) return processor.undo.redo();
    return false;
}

// Drawing

void Curves::measure()
{
    const auto settings = processor.settings();
    const auto columns = (size_t) getWidth() / 3 + 3;
    if (settings == measured && rate() == measuredRate && sums[0].size() == columns) return;
    measured = settings;
    measuredRate = rate();
    const auto s = scene (settings);
    for (size_t g = 0; g < 2; ++g)
    {
        sums[g].assign (columns, 0);
        for (size_t i = 0; i < P::bands; ++i)
        {
            auto& own = single[g * P::bands + i];
            own.clear();
            if (! s.on[g * P::bands + i]) continue;
            own.resize (columns);
            for (size_t c = 0; c < columns; ++c) sums[g][c] += own[c] = level (s.one[g * P::bands + i], toHz ((float) c * 3), rate());
        }
    }
    for (size_t c = 0; c < columns; ++c) sums[0][c] = 20 * std::log10 (s.decay.seconds (toHz ((float) c * 3)));
}

void Curves::advance (double passed)
{
    {
        const std::lock_guard lock (guard);
        now = shared;
    }
    analyser.advance (processor.tail, passed);
    const auto room = area().withTrimmedBottom (20).withTrimmedTop (30);
    if (now.tail == 3) { first.advance (processor.before, passed); firstLine = first.path (room, rate(), false, -96, -6); }
    if (now.tail > 1) { last.advance (processor.after, passed); lastLine = last.path (room, rate(), false, -96, -6); }
    live = analyser.path (area().withTrimmedBottom (20).withTrimmedTop (30), rate(), false, -96, -6);
    for (auto& l : layers) l.age += passed / lifetime;
    while (! layers.empty() && layers.back().age >= 1) layers.pop_back();
    since += passed;
    if (since < lifetime / 8) return;
    since = std::fmod (since, lifetime / 8);
    layers.insert (layers.begin(), { live, 0 });
}

void Curves::drawBackdrop (float scale)
{
    const auto a = area();
    backdropMode = now.mode;
    backdropSpan = span;
    backdropKeys = now.keys ? now.tuning : 0;
    backdrop = juce::Image (juce::Image::RGB, juce::roundToInt (a.getWidth() * scale), juce::roundToInt (a.getHeight() * scale), false);
    juce::Graphics g (backdrop);
    g.addTransform (juce::AffineTransform::scale (scale));
    g.setGradientFill (juce::ColourGradient (Colour (0xff1b1d2d), a.getCentreX(), a.getCentreY(), Skin::night, a.getCentreX() + a.getWidth() * 0.52f, a.getCentreY(), true));
    g.fillAll();
    g.setFont (Skin::font (12));
    for (int hz : { 50, 100, 200, 500, 1000, 2000, 5000, 10000 })
    {
        const float x = toX (hz);
        g.setColour (Skin::rim.withAlpha (0.4f));
        g.fillRect (x, 0.0f, 1.0f, a.getHeight() - 24);
        if (now.keys) continue;
        g.setColour (Skin::faint);
        g.drawText (hz < 1000 ? juce::String (hz) : juce::String (hz / 1000) + "k", juce::Rectangle<float> (x - 20, a.getHeight() - 21, 40, 14), juce::Justification::centred);
    }
    if (now.keys) keys::draw (g, a.getHeight() - 26, a.getWidth(), 20, 22000, now.tuning, [this] (double hz) { return toX (hz); });
    const auto line = [&] (double db, const juce::String& text)
    {
        const float y = toY (now.mode, db);
        g.setColour (Skin::rim.withAlpha (0.3f));
        g.fillRect (0.0f, y, a.getWidth(), 1.0f);
        g.setColour (Skin::muted);
        g.drawText (text, juce::Rectangle<float> (a.getRight() - 64, y - 16, 54, 14), juce::Justification::right);
    };
    if (now.mode == 0)
        for (double t : { 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0 }) line (20 * std::log10 (t), fixed (t, t < 0.5 ? 2 : t < 1 ? 1 : 0) + " s");
    else
        for (int k = -3; k <= 3; ++k)
        {
            const double db = k * backdropSpan / 4.0;
            line (db, (db > 0 ? "+" : "") + fixed (db, backdropSpan < 12 ? 1 : 0) + " dB");
        }
}

void Curves::drawReadout (juce::Graphics& g, juce::Point<float> at, int i) const
{
    const auto text = [&] (P::Field f) { return processor.tree.getParameter (P::id (now.mode, i, f))->getCurrentValueAsText(); };
    const auto shape = processor.band (now.mode, i).shape;
    auto words = text (P::frequency);
    if (now.keys) words << "  " << keys::name (processor.value (now.mode, i, P::frequency), now.tuning);
    if (eq::hasGain (shape)) words << "    " << text (P::amount);
    if (now.mode == 0)
    {
        reverb::Shape decay;
        decay.set (measured, rate());
        words << "    " << fixed (decay.seconds (processor.value (0, i, P::frequency)), 2) << " s";
    }
    if (shape == eq::Shape::lowCut || shape == eq::Shape::highCut) words << "    " << text (P::slope);
    else words << "    Q " << text (P::q);
    if (now.mode == 1 && processor.value (1, i, P::place) > 0.5f) words << "    " << text (P::place);
    if (processor.value (now.mode, i, P::off) > 0.5f) words << "    Off";
    const auto font = Skin::font (13);
    const float wide = juce::GlyphArrangement::getStringWidth (font, words) + 26;
    auto box = juce::Rectangle<float> (wide, 28).withCentre ({ at.x, at.y - 36 });
    if (box.getY() < 8) box.setY (at.y + 22);
    box.setX (juce::jlimit (8.0f, (float) getWidth() - wide - 8, box.getX()));
    g.setColour (Skin::panel.withAlpha (0.94f));
    g.fillRoundedRectangle (box, 8);
    g.setColour (Skin::glass (i).withAlpha (0.65f));
    g.drawRoundedRectangle (box, 8, 1);
    g.setColour (Skin::ivory);
    g.setFont (font);
    g.drawText (words, box, juce::Justification::centred);
}

void Curves::draw (juce::Graphics& g, juce::Rectangle<float> a, float scale)
{
    if (backdrop.isNull() || backdropMode != now.mode || backdropKeys != (now.keys ? now.tuning : 0) || (now.mode == 1 && backdropSpan != span) || backdrop.getWidth() != juce::roundToInt (a.getWidth() * scale) || backdrop.getHeight() != juce::roundToInt (a.getHeight() * scale)) drawBackdrop (scale);
    g.drawImage (backdrop, a);
    measure();

    // Tail

    if ((now.tail == 1 || now.tail == 2) && ! live.isEmpty())
    {
        const auto rising = [&] (Colour c) { return juce::ColourGradient (c.withAlpha (0.0f), 0, a.getBottom() - 6, c, 0, a.getBottom() - 46, false); };
        for (size_t k = layers.size(); k-- > 0;)
        {
            const float age = (float) layers[k].age;
            g.setGradientFill (rising (Skin::glass (6).interpolatedWith (Skin::glass (4), juce::jmin (1.0f, 1.6f * age)).withAlpha (0.4f * (1 - age) * juce::jmin (1.0f, 8 * age))));
            g.addTransform (juce::AffineTransform::translation (0, -34 * age));
            g.strokePath (layers[k].line, juce::PathStrokeType (1.1f));
            g.addTransform (juce::AffineTransform::translation (0, 34 * age));
        }
        auto fill = live;
        fill.lineTo (a.getRight() + 4, a.getBottom());
        fill.lineTo (a.getX(), a.getBottom());
        fill.closeSubPath();
        g.setGradientFill (juce::ColourGradient (Skin::glass (6).withAlpha (0.3f), 0, a.getY(), Skin::glass (6).withAlpha (0.0f), 0, a.getBottom(), false));
        g.fillPath (fill);
        g.setGradientFill (rising (Skin::glass (6).withAlpha (0.85f)));
        g.strokePath (live, juce::PathStrokeType (1.4f));
    }

    for (const auto& [shows, path, tint, alpha] : { std::tuple { now.tail == 3, &firstLine, Skin::glass (4), 0.6f }, { now.tail > 1, &lastLine, Skin::ivory, 0.75f } })
        if (shows && ! path->isEmpty())
        {
            g.setGradientFill (juce::ColourGradient (tint.withAlpha (0.0f), 0, a.getBottom() - 6, tint.withAlpha (alpha), 0, a.getBottom() - 46, false));
            g.strokePath (*path, juce::PathStrokeType (1.1f));
        }

    // Curves

    const auto y = [&] (int graph, double db) { return juce::jlimit (-30.0f, a.getBottom() + 30, toY (graph, db)); };
    const auto curve = [&] (int graph)
    {
        juce::Path p;
        for (size_t c = 0; c < sums[(size_t) graph].size(); ++c)
        {
            const juce::Point<float> at ((float) c * 3, y (graph, sums[(size_t) graph][c]));
            if (c == 0) p.startNewSubPath (at);
            else p.lineTo (at);
        }
        return p;
    };
    if (const auto& usual = reverb::musics[(size_t) juce::jlimit (0, (int) reverb::musics.size() - 1, now.music)].decay; now.mode == 0 && usual.known())
    {
        const float from = toX (354), to = toX (1414), high = y (0, 20 * std::log10 (usual.high)), low = y (0, 20 * std::log10 (usual.low));
        g.setColour (Skin::glass (3).withAlpha (0.14f));
        g.fillRect (from, high, to - from, low - high);
        g.setColour (Skin::glass (3).withAlpha (0.6f));
        for (float at : { high, low }) g.fillRect (from, at - 0.5f, to - from, 1.0f);
        const auto label = juce::Rectangle<float> (132, 18).withCentre ({ (from + to) / 2, low + 14 });
        g.setColour (Skin::night.withAlpha (0.75f));
        g.fillRoundedRectangle (label, 5);
        g.setFont (Skin::font (12));
        g.setColour (Skin::glass (3));
        g.drawText ("usual for this music", label, juce::Justification::centred);
    }
    const int other = 1 - now.mode;
    {
        juce::Path dashes;
        const float gaps[] { 5, 5 };
        juce::PathStrokeType (1.6f).createDashedStroke (dashes, curve (other), gaps, 2);
        g.setColour (Skin::glass (other).withAlpha (0.6f));
        g.fillPath (dashes);
        g.setFont (Skin::font (12.5f));
        g.setColour (Skin::glass (other));
        g.drawText (other == 0 ? "Decay" : "Tone", juce::Rectangle<float> (12, juce::jlimit (4.0f, a.getBottom() - 44, y (other, sums[(size_t) other][8])) - 18, 60, 14), juce::Justification::left);
    }
    const auto& sum = sums[(size_t) now.mode];
    std::vector<double> floor (sum.size(), 0);
    if (now.mode == 0)
    {
        floor = sum;
        for (size_t i = 0; i < P::bands; ++i)
            for (size_t c = 0; c < single[i].size(); ++c) floor[c] -= single[i][c];
    }
    for (int i = 0; i < P::bands; ++i)
    {
        const auto& own = single[(size_t) (now.mode * P::bands + i)];
        if (own.empty()) continue;
        juce::Path fill;
        for (size_t c = 0; c < own.size(); ++c)
        {
            const juce::Point<float> at ((float) c * 3, y (now.mode, floor[c] + own[c]));
            if (c == 0) fill.startNewSubPath (at);
            else fill.lineTo (at);
        }
        for (size_t c = own.size(); c-- > 0;) fill.lineTo ((float) c * 3, y (now.mode, floor[c]));
        fill.closeSubPath();
        g.setColour (Skin::glass (i).withAlpha (i == now.selected || i == now.hovered ? 0.27f : 0.11f));
        g.fillPath (fill);
    }
    const auto line = curve (now.mode);
    for (const auto& [width, alpha] : { std::pair { 11.0f, 0.05f }, { 6.0f, 0.08f }, { 2.4f, 1.0f } })
    {
        g.setColour (Skin::ivory.withAlpha (alpha));
        g.strokePath (line, juce::PathStrokeType (width, juce::PathStrokeType::curved));
    }

    // Points

    const auto s = scene (measured);
    for (int i = 0; i < P::bands; ++i)
    {
        if (! s.there[(size_t) (other * P::bands + i)]) continue;
        const auto at = handle (s, other, i);
        const bool over = i == now.far;
        g.setColour (Skin::night);
        g.fillPath (Skin::lozenge (at, over ? 10.0f : 7.5f));
        g.setColour (Skin::glass (other).withAlpha (over ? 1.0f : 0.6f));
        g.strokePath (Skin::lozenge (at, over ? 10.0f : 7.5f), juce::PathStrokeType (1.6f));
    }
    if (now.keys)
        for (int i = 0; i < P::bands; ++i)
            if (s.there[(size_t) (now.mode * P::bands + i)])
            {
                g.setColour (Skin::glass (i));
                g.fillPath (Skin::lozenge ({ toX (processor.value (now.mode, i, P::frequency)), a.getHeight() - 18 }, i == now.selected ? 6.0f : 4.5f));
            }
    bool any = false;
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < P::bands; ++i)
        {
            if (! s.there[(size_t) (now.mode * P::bands + i)] || (i == now.selected) != (pass == 1)) continue;
            any = true;
            const auto at = handle (s, now.mode, i);
            const bool chosenOne = i == now.selected, over = i == now.hovered, joined = now.group[(size_t) i];
            const auto tint = Skin::glass (i).withMultipliedAlpha (s.on[(size_t) (now.mode * P::bands + i)] ? 1.0f : 0.4f);
            const float r = chosenOne ? 13.0f : over ? 12.0f : 10.5f;
            if (chosenOne || over)
            {
                g.setGradientFill (juce::ColourGradient (tint.withAlpha (0.5f), at.x, at.y, tint.withAlpha (0.0f), at.x + 32, at.y, true));
                g.fillEllipse (juce::Rectangle<float> (64, 64).withCentre (at));
            }
            const auto pane = Skin::lozenge (at, r);
            g.setGradientFill (juce::ColourGradient (tint.brighter (0.45f), at.x, at.y - r, tint.darker (0.12f), at.x, at.y + r, false));
            g.fillPath (pane);
            g.setColour (joined ? Skin::ivory : Skin::night.withAlpha (0.85f));
            g.strokePath (pane, juce::PathStrokeType (joined ? 2.0f : 1.5f));
            g.setColour (Skin::night);
            g.setFont (Skin::font (11.5f, Skin::bold));
            g.drawText (juce::String (i + 1), juce::Rectangle<float> (26, 16).withCentre (at), juce::Justification::centred);
            const int part = now.mode == 1 ? (int) processor.value (1, i, P::place) : 0;
            const int reach = processor.group (now.mode, i);
            if (part == 0 && reach == 0) continue;
            g.setColour (tint);
            g.setFont (Skin::font (12, Skin::bold));
            const char* names[] { "", "Left", "Right", "Mid", "Side" };
            const auto words = (reach > 0 ? Speakers::groupName (reach) + " " : juce::String()) + names[part];
            g.drawText (words.trimEnd(), juce::Rectangle<float> (110, 14).withCentre ({ at.x, at.y + 23 }), juce::Justification::centred);
        }
    if (! now.lasso.isEmpty())
    {
        g.setColour (Skin::ivory.withAlpha (0.06f));
        g.fillRect (now.lasso);
        g.setColour (Skin::ivory.withAlpha (0.4f));
        g.drawRect (now.lasso, 1);
    }
    if (const float x = now.ghost >= 0 ? now.ghost : now.farGhost; x >= 0 && now.dragged < 0 && now.lasso.isEmpty())
    {
        const int graph = now.ghost >= 0 ? now.mode : other;
        const juce::Point<float> at (x, y (graph, total (s, graph, toHz (x))));
        g.setGradientFill (juce::ColourGradient (Skin::ivory.withAlpha (0.35f), at.x, at.y, Skin::ivory.withAlpha (0.0f), at.x + 26, at.y, true));
        g.fillEllipse (juce::Rectangle<float> (52, 52).withCentre (at));
        g.setColour (Skin::night);
        g.fillPath (Skin::lozenge (at, 9));
        g.setColour (Skin::ivory);
        g.strokePath (Skin::lozenge (at, 9), juce::PathStrokeType (1.8f));
        g.fillRect (juce::Rectangle<float> (7, 1.4f).withCentre (at));
        g.fillRect (juce::Rectangle<float> (1.4f, 7).withCentre (at));
    }
    if (const int i = now.dragged >= 0 ? now.dragged : now.hovered; i >= 0 && s.there[(size_t) (now.mode * P::bands + i)]) drawReadout (g, handle (s, now.mode, i), i);
    if (! any)
    {
        g.setColour (Skin::muted);
        g.setFont (Skin::font (14));
        g.drawText (now.mode == 0 ? "Click the line and drag to shape the decay at each frequency" : "Click the line and drag to shape the tone of the reverb", juce::Rectangle<float> (a.getWidth(), 20).withY (14), juce::Justification::centred);
    }
}
