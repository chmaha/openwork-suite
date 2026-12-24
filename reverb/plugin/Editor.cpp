#include "Editor.h"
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
    tail = processor.view ("tail", 1) != 0;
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
        shared = { mode, selected, dragged, hovered, ghost, group, lasso, tail };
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
            if (b.on) s.one[g * P::bands + i] = eq::prototype (b.shape, b.order, b.frequency, b.gain, b.q, rate());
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

int Curves::bandAt (juce::Point<float> at) const
{
    const auto s = scene (processor.settings());
    int best = -1;
    float nearest = 17;
    for (int i = 0; i < P::bands; ++i)
    {
        if (! used (i)) continue;
        if (const float d = handle (s, mode, i).getDistanceFrom (at) - (i == selected ? 3.0f : 0.0f); d < nearest) { nearest = d; best = i; }
    }
    return best;
}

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
    const int shape = mode == 1 && hz < 40 ? 3 : mode == 1 && hz > 14000 ? 4 : hz < 90 ? 1 : hz > 7000 ? 2 : 0;
    return make (shape, hz, shape == 0 ? over : shape < 3 ? 2 * over : 0);
}

void Curves::remove (int i)
{
    if (i < 0) return;
    for (int f = 0; f < (mode == 0 ? P::slope : P::fields); ++f)
    {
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
        for (int f = P::shape; f < (mode == 0 ? P::slope : P::fields); ++f) one->setAttribute (P::id (0, 0, (P::Field) f).fromFirstOccurrenceOf ("_", false, false), processor.value (mode, i, (P::Field) f));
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
        for (int f = P::shape; f < (mode == 0 ? P::slope : P::fields); ++f)
        {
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
    juce::PopupMenu m, kinds, steps, parts;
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
    if (mode == 1)
    {
        m.addSectionHeader ("Scale");
        for (int db : { 6, 12, 24, 36 }) m.addItem (juce::String::fromUTF8 ("\xc2\xb1") + juce::String (db) + " dB", true, span == db, [this, db] { processor.show ("tonescale", db); follow(); });
    }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
}

// Mouse

void Curves::look (juce::Point<float> at)
{
    const int hit = bandAt (at);
    float line = -1;
    if (hit < 0 && at.x >= toX (20) && at.x <= toX (20000) && std::abs (onLine (at.x).y - at.y) < 11)
        for (int i = 0; i < P::bands && line < 0; ++i)
            if (! used (i)) line = at.x;
    setMouseCursor (hit >= 0 || line >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    hovered = hit;
    ghost = line;
    share();
}

void Curves::mouseExit (const juce::MouseEvent&)
{
    hovered = -1;
    ghost = -1;
    share();
}

void Curves::grab (int band)
{
    dragged = band;
    const auto s = scene (processor.settings());
    for (int i = 0; i < P::bands; ++i)
    {
        if (! inGroup (i) || ! used (i)) continue;
        const double hz = processor.value (mode, i, P::frequency);
        startX[(size_t) i] = toX (hz);
        startY[(size_t) i] = toY (mode, total (s, mode, hz));
        startGain[(size_t) i] = processor.band (mode, i).gain;
        for (auto f : { P::frequency, P::amount }) processor.tree.getParameter (P::id (mode, i, f))->beginChangeGesture();
    }
    share();
}

void Curves::mouseDown (const juce::MouseEvent& e)
{
    if (isShowing()) grabKeyboardFocus();
    look (e.position);
    origin = e.position;
    const bool more = e.mods.isShiftDown() || e.mods.isCommandDown(), popup = e.mods.isPopupMenu();
    if (hovered < 0 && ghost >= 0 && ! popup && ! more)
    {
        ghost = -1;
        if (const int made = addOnLine (e.position.x); made >= 0) grab (made);
        return;
    }
    const int hit = hovered;
    if (hit < 0)
    {
        if (popup) return background();
        if (! more) choose (-1);
        lasso = { e.position, e.position };
        return;
    }
    if (more && ! popup)
    {
        auto next = group;
        next[(size_t) hit] = ! next[(size_t) hit];
        int lead = next[(size_t) hit] ? hit : -1;
        for (int i = 0; i < P::bands && lead < 0; ++i)
            if (next[(size_t) i]) lead = i;
        choose (lead);
        group = next;
        share();
        if (! inGroup (hit)) return;
    }
    else if (! inGroup (hit)) choose (hit);
    else if (hit != selected)
    {
        const auto keep = group;
        choose (hit);
        group = keep;
    }
    if (popup) return menu (hit);
    processor.undo.beginNewTransaction();
    grab (hit);
}

void Curves::mouseDrag (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    const auto moved = (e.position - origin) * (e.mods.isShiftDown() ? 0.2f : 1.0f);
    if (dragged < 0)
    {
        if (moved.getDistanceFromOrigin() < 3 && lasso.isEmpty()) return;
        lasso = { origin, e.position };
        const auto s = scene (processor.settings());
        int lead = -1;
        Set inside {};
        for (int i = 0; i < P::bands; ++i)
            if (used (i) && lasso.contains (handle (s, mode, i))) { inside[(size_t) i] = true; lead = lead < 0 ? i : lead; }
        if (inside != group)
        {
            choose (lead);
            group = inside;
        }
        share();
        return;
    }
    if (moved.getDistanceFromOrigin() < 3 && e.mods.isAltDown()) return;
    const bool alone = std::count (group.begin(), group.end(), true) == 1;
    for (int i = 0; i < P::bands; ++i)
    {
        if (! inGroup (i) || ! used (i)) continue;
        const auto n = (size_t) i;
        const double hz = e.mods.isAltDown() ? toHz (startX[n]) : juce::jlimit (20.0, 20000.0, toHz (startX[n] + moved.x));
        processor.put (mode, i, P::frequency, (float) hz);
        if (! hasGain (i)) continue;
        const double times = processor.band (mode, i).shape == eq::Shape::bell ? 1 : 2, goal = toLevel (mode, startY[n] + moved.y);
        setGain (i, alone ? times * (goal - total (scene (processor.settings()), mode, hz, i)) : startGain[n] + times * (goal - toLevel (mode, startY[n])));
    }
    share();
}

void Curves::mouseUp (const juce::MouseEvent& e)
{
    lasso = {};
    const bool tapped = dragged >= 0 && e.mods.isAltDown() && e.position.getDistanceFrom (origin) < 3;
    if (dragged >= 0)
        for (int i = 0; i < P::bands; ++i)
            if (inGroup (i) && used (i))
                for (auto f : { P::frequency, P::amount }) processor.tree.getParameter (P::id (mode, i, f))->endChangeGesture();
    dragged = -1;
    if (tapped) flip();
    look (e.position);
}

void Curves::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (const int i = bandAt (e.position); i < 0) add (e.position);
    else setGain (i, 0);
    look (e.position);
}

void Curves::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int hit = bandAt (e.position), i = hit >= 0 ? hit : selected;
    if (i < 0) return;
    if (const auto time = juce::Time::getMillisecondCounter(); time - std::exchange (wheeled, time) > 500) processor.undo.beginNewTransaction();
    for (int k = 0; k < P::bands; ++k)
        if (used (k) && (k == i || (inGroup (i) && inGroup (k)))) processor.put (mode, k, P::q, juce::jlimit (0.1f, mode == 0 ? 2.0f : 18.0f, processor.value (mode, k, P::q) * std::pow (2.0f, w.deltaY * (e.mods.isShiftDown() ? 0.3f : 1.5f))));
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
        g.setColour (Skin::faint);
        g.drawText (hz < 1000 ? juce::String (hz) : juce::String (hz / 1000) + "k", juce::Rectangle<float> (x - 20, a.getHeight() - 21, 40, 14), juce::Justification::centred);
    }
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
    if (backdrop.isNull() || backdropMode != now.mode || (now.mode == 1 && backdropSpan != span) || backdrop.getWidth() != juce::roundToInt (a.getWidth() * scale) || backdrop.getHeight() != juce::roundToInt (a.getHeight() * scale)) drawBackdrop (scale);
    g.drawImage (backdrop, a);
    measure();

    // Tail

    if (now.tail && ! live.isEmpty())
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
            if (part == 0) continue;
            g.setColour (tint);
            g.setFont (Skin::font (12, Skin::bold));
            const char* words[] { "", "Left", "Right", "Mid", "Side" };
            g.drawText (words[part], juce::Rectangle<float> (50, 14).withCentre ({ at.x, at.y + 23 }), juce::Justification::centred);
        }
    if (! now.lasso.isEmpty())
    {
        g.setColour (Skin::ivory.withAlpha (0.06f));
        g.fillRect (now.lasso);
        g.setColour (Skin::ivory.withAlpha (0.4f));
        g.drawRect (now.lasso, 1);
    }
    if (now.ghost >= 0 && now.dragged < 0 && now.lasso.isEmpty())
    {
        const juce::Point<float> at (now.ghost, y (now.mode, total (s, now.mode, toHz (now.ghost))));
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

// Editor

ReverbEditor::ReverbEditor (ReverbProcessor& p)
    : Frame (p, "A dense, smooth reverb whose decay you can draw", { "Reverb", "Levels" },
             { { "decay", "Decay", "How long the reverb lasts. The curve in the graph shows it for every frequency", 0, 0 },
               { "distance", "Distance", "Close: more of the first reflections. Far: the sound builds up slowly and sits further back", 2, 0 }, { "build", "Build-up", "Left: the reverb is there at once. Right: it swells slowly. Its length stays the same", 2, 0 }, { "predelay", "Predelay", "Time before the reverb starts", 2, 0 }, { "sync", "Sync to tempo", "Set the predelay as a note length at the tempo of the song", 2, 0 }, { "beat", "Predelay note", "Predelay as a note length. D is dotted, T is a triplet", 2, 0 },
               { "brightness", "Brightness", "Brighter and longer at the top, or darker", 1, 0 }, { "body", "Body", "Up: quiet parts of the reverb are lifted and warmed. Down: they fall away", 5, 0 }, { "movement", "Movement", "Slow changes inside the reverb that keep the tail alive. At zero it stands still", 4, 0 }, { "width", "Width", "0 % is mono. At 100 % each side only answers its own side", 6, 0 },
               { "freeze", "Freeze", "Hold the tail for as long as this is on. New sound is kept out", 6, 0 },
               { "ducking", "Ducking", "Turns the reverb down while the sound plays, so it opens up in the gaps", 3, 0 }, { "gate", "Auto gate", "Cuts the reverb off a set time after the sound stops", 3, 0 }, { "mix", "Mix", "Balance of the original sound and the reverb", 7, 0 },
               { "hold", "Gate time", "How long the reverb rings after the sound stops, before the gate cuts it off", 3, 1 }, { "gatesync", "Gate to tempo", "Set the gate time as a note length at the tempo of the song", 3, 1 }, { "gatebeat", "Gate note", "Gate time as a note length. D is dotted, T is a triplet", 3, 1 },
               { "centre", "Mono below", "Below this the reverb is the same on both sides, for a firm bass", 6, 1 }, { "input", "Input", "Level going into the reverb. The original sound stays as it is", 1, 1 }, { "inputbalance", "Input balance", "Which side feeds the reverb", 1, 1 },
               { "level", "Reverb level", "Level of the reverb only", 1, 1 }, { "output", "Output", "Level of everything", 1, 1 } }, false, false),
      curves (p), processor (p), hertz (p), amount (p), q (p)
{
    add (curves);
    levels.setVisible (false);
    slim.setTitle ("Output level");
    for (auto* page : pages) page->setVisible (false);
    static_cast<juce::Slider&> (control ("mix")).setColour (juce::Slider::rotarySliderFillColourId, Skin::ivory);
    decay.setColour (juce::TextButton::buttonOnColourId, Skin::glass (0));
    tone.setColour (juce::TextButton::buttonOnColourId, Skin::glass (1));
    for (auto* t : { &tail, &clean, &vintage, &plate, &levelPage, &lock }) t->setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
    decay.setTooltip ("Draw how long the reverb lasts at each frequency");
    tone.setTooltip ("Draw the tone of the reverb. The loudness is kept the same");
    tail.setTooltip ("Show the reverb as it fades, newest in front");
    levelPage.setTooltip ("Levels and gate time");
    lock.setTooltip ("Keep Mix as it is when another preset is loaded");
    decay.onClick = [this] { base.show ("graph", 0); follow(); };
    tone.onClick = [this] { base.show ("graph", 1); follow(); };
    tail.onClick = [this] { base.show ("tail", 1 - base.view ("tail", 1)); follow(); };
    remove.onClick = [this] { curves.removeGroup(); };
    curves.changed = [this] { follow(); };
    shape.onClick = [this] { curves.options (ReverbProcessor::shape, shape); };
    slope.onClick = [this] { curves.options (ReverbProcessor::slope, slope); };
    where.onClick = [this] { curves.options (ReverbProcessor::place, where); };
    where.setTooltip ("Which part of the reverb this point changes");
    levelPage.onClick = [this] { turnTo (1 - base.view ("page", 0)); };
    lock.onClick = [this] { base.show ("lockmix", 1 - base.view ("lockmix", 0)); follow(); };
    clean.setTooltip ("Dense and even");
    vintage.setTooltip ("Grainy, warm and always drifting");
    for (auto* t : { &clean, &vintage, &plate }) t->onClick = [this, v = t == &clean ? 0 : t == &vintage ? 1 : 2] { base.undo.beginNewTransaction(); base.put ("style", (float) v); follow(); };
    plate.setTooltip ("Bright and dense at once, with high notes arriving first, like a sheet of steel");
    const char* words[] { "", "Frequency", "Decay", "Q" };
    for (size_t i = 0; i < names.size(); ++i)
    {
        names[i].setText (words[i], juce::dontSendNotification);
        names[i].setFont (Skin::font (13.5f));
        names[i].setColour (juce::Label::textColourId, Skin::muted);
        names[i].setMinimumHorizontalScale (1);
        addAndMakeVisible (names[i]);
    }
    for (auto* c : std::initializer_list<juce::Component*> { &decay, &tone, &remove, &tail, &shape, &slope, &where, &clean, &vintage, &plate, &levelPage, &lock, &hertz, &amount, &q, &slim }) addAndMakeVisible (*c);
    begin (1260, 740, 1200, 600);
}

bool ReverbEditor::arrange (juce::Rectangle<int> area)
{
    dock = area.removeFromBottom (202);
    strip = area.removeFromBottom (46);
    curves.setBounds (area);
    auto row = strip.reduced (18, 8);
    const auto left = [&] (juce::Component& c, int wide, int gap) { c.setBounds (row.removeFromLeft (wide)); row.removeFromLeft (gap); };
    left (decay, 76, 6);
    left (tone, 70, 16);
    left (names[0], 58, 4);
    left (shape, 92, 12);
    left (names[1], 74, 0);
    left (hertz, 84, 8);
    const auto fourth = row;
    left (names[2], 52, 0);
    left (amount, 124, 8);
    left (names[3], 24, 0);
    left (q, 56, 0);
    row.removeFromLeft (10);
    left (where, 84, 0);
    slope.setBounds (juce::Rectangle<int> (fourth).withWidth (100));
    tail.setBounds (row.removeFromRight (92));
    row.removeFromRight (8);
    remove.setBounds (row.removeFromRight (112));

    const int top = dock.getY() + 14;
    int x = 18;
    for (auto* t : { &clean, &vintage, &plate }) { t->setBounds (x, top + 6 + 39 * (int) (t == &clean ? 0 : t == &vintage ? 1 : 2), 170, 32); }
    notes.setBounds (x - 4, top + 126, 182, 44);
    const float room = (float) (getWidth() - 1258);
    const auto spread = [room] (int at, float share) { return at + juce::roundToInt (room * share); };
    dividers.clear();
    const auto divide = [&] (int at) { dividers.push_back (at); };
    const auto knob = [&] (const char* id, int at) { set (id, { at, top, 80, 116 }); };
    set ("decay", { spread (206, 0.1f), top - 4, 136, 178 });
    divide (spread (354, 0.2f));
    const int near = spread (366, 0.25f), sound = spread (616, 0.45f), duck = spread (964, 0.75f), blend = spread (1104, 0.9f);
    knob ("distance", near);
    knob ("build", near + 78);
    knob ("predelay", near + 156);
    set ("beat", { near + 158, top + 42, 76, 34 });
    set ("sync", { near + 51, top + 134, 136, 32 });
    divide (spread (608, 0.4f));
    const int step = 84 + juce::roundToInt (room * 0.03f);
    int k = 0;
    for (const char* id : { "brightness", "body", "movement", "width" }) knob (id, sound + step * k++);
    control ("freeze").setBounds (sound + step * 2 - 108, top + 134, 100, 32);
    levelPage.setBounds (sound + step * 2 + 4, top + 134, 100, 32);
    divide (spread (956, 0.68f));
    knob ("ducking", duck + 24);
    set ("gate", { duck + 10, top + 134, 108, 32 });
    divide (spread (1096, 0.85f));
    knob ("mix", blend + 4);
    lock.setBounds (blend - 2, top + 134, 92, 32);
    slim.setBounds (getWidth() - 12 - Slim::wide, top - 6, Slim::wide, 176);

    knob ("hold", near + 10);
    set ("gatebeat", { near + 12, top + 42, 76, 34 });
    set ("gatesync", { near, top + 134, 136, 32 });
    knob ("centre", near + 156);
    k = 0;
    for (const char* id : { "input", "inputbalance", "level", "output" }) knob (id, sound + step * k++);
    return true;
}

void ReverbEditor::follow()
{
    using P = ReverbProcessor;
    if (following) return;
    const juce::ScopedValueSetter<bool> once (following, true);
    curves.follow();
    clean.setToggleState (base.pick ("style") == 0, juce::dontSendNotification);
    vintage.setToggleState (base.pick ("style") == 1, juce::dontSendNotification);
    plate.setToggleState (base.pick ("style") == 2, juce::dontSendNotification);
    const int g = curves.graph(), i = curves.chosen(), page = base.view ("page", 0);
    decay.setToggleState (g == 0, juce::dontSendNotification);
    tone.setToggleState (g == 1, juce::dontSendNotification);
    tail.setToggleState (base.view ("tail", 1) != 0, juce::dontSendNotification);
    levelPage.setToggleState (page == 1, juce::dontSendNotification);
    lock.setToggleState (base.view ("lockmix", 0) != 0, juce::dontSendNotification);
    library.locked = base.view ("lockmix", 0) != 0 ? "mix" : "";
    const bool any = i >= 0;
    const auto form = any ? processor.band (g, i).shape : eq::Shape::bell;
    const bool cut = form == eq::Shape::lowCut || form == eq::Shape::highCut;
    for (auto* c : std::initializer_list<juce::Component*> { &names[0], &names[1], &shape, &hertz, &remove }) c->setVisible (any);
    for (auto* c : std::initializer_list<juce::Component*> { &names[2], &amount }) c->setVisible (any && ! cut && form != eq::Shape::notch);
    for (auto* c : std::initializer_list<juce::Component*> { &names[3], &q }) c->setVisible (any && ! cut);
    slope.setVisible (any && cut);
    where.setVisible (any && g == 1);
    if (any)
    {
        const auto text = [&] (P::Field f) { return base.tree.getParameter (P::id (g, i, f))->getCurrentValueAsText(); };
        names[0].setText ("Point " + juce::String (i + 1), juce::dontSendNotification);
        names[0].setColour (juce::Label::textColourId, Skin::glass (i));
        remove.setButtonText (curves.several() ? "Remove points" : "Remove point");
        names[2].setText (g == 0 ? "Decay" : "Gain", juce::dontSendNotification);
        shape.setButtonText (text (P::shape));
        if (g == 1)
        {
            slope.setButtonText (text (P::slope));
            where.setButtonText (text (P::place));
        }
        reverb::Shape made;
        made.set (processor.settings(), base.getSampleRate() > 0 ? base.getSampleRate() : 48000);
        const auto put = [] (Value& v, const juce::String& id, const juce::String& t) { v.bind (id); if (! v.isBeingEdited()) v.setText (t, juce::dontSendNotification); };
        put (hertz, P::id (g, i, P::frequency), text (P::frequency));
        put (amount, P::id (g, i, P::amount), text (P::amount) + (g == 0 ? juce::String::fromUTF8 (" \xc2\xb7 ") + fixed (made.seconds (processor.value (g, i, P::frequency)), 2) + " s" : juce::String()));
        put (q, P::id (g, i, P::q), text (P::q));
    }
    const bool first = page == 0;
    show ("predelay", first && ! base.on ("sync"));
    show ("beat", first && base.on ("sync"));
    show ("hold", ! first && ! base.on ("gatesync"));
    show ("gatebeat", ! first && base.on ("gatesync"));
    for (const char* id : { "decay", "mix", "ducking", "gate", "freeze" }) show (id, true);
}

void ReverbEditor::paint (juce::Graphics& g)
{
    Frame::paint (g);
    g.setColour (Skin::night);
    g.fillRect (strip);
    g.setColour (Skin::rim.withAlpha (0.8f));
    for (int x : dividers) g.fillRect (x, dock.getY() + 20, 1, dock.getHeight() - 40);
}
