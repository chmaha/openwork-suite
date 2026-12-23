#include "Graph.h"

using namespace openwork::eq;
using juce::Colour;

Graph::Graph (EqProcessor& p) : processor (p), work ((size_t) length * 2), pre ((size_t) length / 2 + 1, -160.0f), post (pre), single ((size_t) maxBands)
{
    setWantsKeyboardFocus (true);
    setOpaque (true);
}

// Editing

void Graph::choose (int band)
{
    selected = band;
    group = {};
    if (band >= 0) group[(size_t) band] = true;
    if (changed) changed();
    show();
}

void Graph::set (int band, EqProcessor::Field f, float v)
{
    auto& p = processor.parameter (band, f);
    p.setValueNotifyingHost (p.convertTo0to1 (v));
}

juce::Point<float> Graph::handle (int i) const
{
    const auto b = processor.band (i);
    return { toX (b.frequency), toY (hasGain (b.shape) ? juce::jlimit (-span * 0.97, span * 0.97, b.gain) : 0) };
}

juce::Point<float> Graph::onLine (float x) const
{
    const double r = rate(), w = 2 * std::numbers::pi * std::min (toHz (x), r * 0.4999) / r;
    const bool linear = processor.linearPhase();
    double sum = 0;
    for (int i = 0; i < maxBands; ++i)
    {
        const auto b = processor.band (i);
        if (! b.on) continue;
        const double gain = b.gain + processor.liveGain (i);
        sum += 10 * std::log10 ((linear ? analoguePower (prototype (b.shape, b.order, b.frequency, gain, b.q, r), w) : digitalPower (design (b.shape, b.order, b.frequency, gain, b.q, r), w)) + 1e-14);
    }
    return { x, toY (sum) };
}

int Graph::bandAt (juce::Point<float> at) const
{
    int best = -1;
    float nearest = 17;
    for (int i = 0; i < maxBands; ++i)
    {
        if (processor.value (i, EqProcessor::on) < 0.5f) continue;
        const float d = handle (i).getDistanceFrom (at) - (i == selected ? 3.0f : 0.0f);
        if (d < nearest) { nearest = d; best = i; }
    }
    return best;
}

int Graph::add (Shape shape, double hz, double gain)
{
    for (int i = 0; i < maxBands; ++i)
    {
        if (processor.value (i, EqProcessor::on) > 0.5f) continue;
        processor.undo.beginNewTransaction();
        set (i, EqProcessor::shape, (float) shape);
        set (i, EqProcessor::frequency, (float) juce::jlimit (10.0, 20000.0, hz));
        set (i, EqProcessor::gain, (float) juce::jlimit (-30.0, 30.0, gain / std::max (0.1, processor.gainScale())));
        set (i, EqProcessor::on, 1);
        choose (i);
        return i;
    }
    return -1;
}

// Groups

void Graph::removeGroup()
{
    processor.undo.beginNewTransaction();
    const auto doomed = group;
    for (int i = 0; i < maxBands; ++i)
        if (doomed[(size_t) i] && used (i)) remove (i);
    choose (-1);
}

void Graph::selectAll()
{
    int first = -1;
    for (int i = maxBands; --i >= 0;)
        if (used (i)) first = i;
    choose (first);
    for (int i = 0; i < maxBands; ++i) group[(size_t) i] = used (i);
}

void Graph::copy() const
{
    juce::XmlElement all ("OpenworkEQBands");
    for (int i = 0; i < maxBands; ++i)
    {
        if (! inGroup (i) || ! used (i)) continue;
        auto* one = all.createNewChildElement ("Band");
        for (int f = 0; f < EqProcessor::fields; ++f) one->setAttribute (EqProcessor::id (0, (EqProcessor::Field) f).fromFirstOccurrenceOf ("_", false, false), processor.value (i, (EqProcessor::Field) f));
    }
    if (all.getNumChildElements() > 0) juce::SystemClipboard::copyTextToClipboard (all.toString());
}

void Graph::paste()
{
    const auto all = juce::parseXML (juce::SystemClipboard::getTextFromClipboard());
    if (all == nullptr || ! all->hasTagName ("OpenworkEQBands")) return;
    processor.undo.beginNewTransaction();
    std::array<bool, maxBands> made {};
    int first = -1, slot = 0;
    for (const auto* one : all->getChildIterator())
    {
        while (slot < maxBands && used (slot)) ++slot;
        if (slot == maxBands) break;
        for (int f = EqProcessor::fields; --f >= 0;)
        {
            const auto name = EqProcessor::id (0, (EqProcessor::Field) f).fromFirstOccurrenceOf ("_", false, false);
            if (! one->hasAttribute (name)) continue;
            auto& q = processor.parameter (slot, (EqProcessor::Field) f);
            const auto& r = q.getNormalisableRange();
            set (slot, (EqProcessor::Field) f, juce::jlimit (r.start, r.end, (float) one->getDoubleAttribute (name)));
        }
        made[(size_t) slot] = used (slot);
        if (first < 0) first = slot;
        ++slot;
    }
    if (first < 0) return;
    choose (first);
    group = made;
}

void Graph::background()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&getLookAndFeel());
    m.addItem ("Paste bands", juce::SystemClipboard::getTextFromClipboard().contains ("OpenworkEQBands"), false, [this] { paste(); });
    m.addItem ("Select all", [this] { selectAll(); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
}

void Graph::remove (int band)
{
    if (band < 0) return;
    for (int f = 0; f < EqProcessor::fields; ++f)
    {
        auto& p = processor.parameter (band, (EqProcessor::Field) f);
        p.beginChangeGesture();
        p.setValueNotifyingHost (p.getDefaultValue());
        p.endChangeGesture();
    }
    hovered = -1;
    if (selected == band) choose (-1);
}

void Graph::menu (int band)
{
    juce::PopupMenu m, shapes;
    m.setLookAndFeel (&getLookAndFeel());
    const auto names = processor.parameter (band, EqProcessor::shape).getAllValueStrings();
    for (int i = 0; i < names.size(); ++i)
        shapes.addItem (names[i], true, i == (int) processor.value (band, EqProcessor::shape), [this, band, i] { processor.undo.beginNewTransaction(); set (band, EqProcessor::shape, (float) i); choose (band); });
    m.addSubMenu ("Shape", shapes);
    const bool lit = processor.value (band, EqProcessor::active) > 0.5f;
    const auto each = [this] (EqProcessor::Field f, float v)
    {
        processor.undo.beginNewTransaction();
        for (int i = 0; i < maxBands; ++i)
            if (inGroup (i) && used (i)) set (i, f, v);
    };
    m.addItem (lit ? "Turn off" : "Turn on", [each, lit] { each (EqProcessor::active, lit ? 0.0f : 1.0f); });
    m.addItem ("Reset gain", [each] { each (EqProcessor::gain, 0); });
    m.addItem ("Copy", [this] { copy(); });
    m.addSeparator();
    m.addItem (std::count (group.begin(), group.end(), true) > 1 ? "Remove bands" : "Remove band", [this] { removeGroup(); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
}

int Graph::edgeAt (juce::Point<float> at) const
{
    if (selected < 0 || ! used (selected) || processor.value (selected, EqProcessor::ranged) < 0.5f) return -1;
    const float y = (float) getHeight() - 42, a = toX (processor.value (selected, EqProcessor::low)), b = toX (processor.value (selected, EqProcessor::high));
    if (std::abs (at.y - y) > 13) return -1;
    const float da = std::abs (at.x - std::max (8.0f, a)), db = std::abs (at.x - std::min ((float) getWidth() - 8, b));
    return std::min (da, db) > 13 ? -1 : da < db ? 0 : 1;
}

void Graph::look (juce::Point<float> at)
{
    if (edgeAt (at) >= 0)
    {
        setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
        hovered = -1;
        ghost = -1;
        show();
        return;
    }
    const int hit = bandAt (at);
    float line = -1;
    if (hit < 0 && std::abs (onLine (at.x).y - at.y) < 11)
        for (int i = 0; i < maxBands && line < 0; ++i)
            if (processor.value (i, EqProcessor::on) < 0.5f) line = at.x;
    setMouseCursor (hit >= 0 || line >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    if (hit == hovered && juce::approximatelyEqual (line, ghost)) return;
    hovered = hit;
    ghost = line;
    show();
}

void Graph::mouseMove (const juce::MouseEvent& e) { look (e.position); }

void Graph::mouseExit (const juce::MouseEvent&)
{
    hovered = -1;
    ghost = -1;
    show();
}

void Graph::grab (int band)
{
    dragged = band;
    for (int i = 0; i < maxBands; ++i)
    {
        if (! inGroup (i)) continue;
        startFrequency[(size_t) i] = processor.value (i, EqProcessor::frequency);
        startGain[(size_t) i] = processor.value (i, EqProcessor::gain);
        processor.parameter (i, EqProcessor::frequency).beginChangeGesture();
        processor.parameter (i, EqProcessor::gain).beginChangeGesture();
    }
}

void Graph::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    look (e.position);
    edge = e.mods.isPopupMenu() ? -1 : edgeAt (e.position);
    if (edge >= 0)
    {
        processor.undo.beginNewTransaction();
        processor.parameter (selected, edge == 0 ? EqProcessor::low : EqProcessor::high).beginChangeGesture();
        return;
    }
    const bool more = e.mods.isShiftDown() || e.mods.isCommandDown();
    if (hovered < 0 && ghost >= 0 && ! e.mods.isPopupMenu() && ! more)
    {
        ghost = -1;
        if (const int made = add (Shape::bell, toHz (e.position.x), 0); made >= 0) grab (made);
        return;
    }
    const int hit = hovered;
    if (hit < 0)
    {
        if (e.mods.isPopupMenu()) return background();
        if (! more) choose (-1);
        lasso = { e.position, e.position };
        return;
    }
    if (more && ! e.mods.isPopupMenu())
    {
        auto next = group;
        next[(size_t) hit] = ! next[(size_t) hit];
        int lead = next[(size_t) hit] ? hit : -1;
        for (int i = 0; i < maxBands && lead < 0; ++i)
            if (next[(size_t) i]) lead = i;
        choose (lead);
        group = next;
        if (! inGroup (hit)) return;
    }
    else if (! inGroup (hit)) choose (hit);
    else if (hit != selected)
    {
        const auto keep = group;
        choose (hit);
        group = keep;
    }
    if (e.mods.isPopupMenu()) return menu (hit);
    processor.undo.beginNewTransaction();
    grab (hit);
}

void Graph::mouseDrag (const juce::MouseEvent& e)
{
    if (edge >= 0)
    {
        const float hz = (float) toHz (e.position.x), low = processor.value (selected, EqProcessor::low), high = processor.value (selected, EqProcessor::high);
        if (edge == 0) set (selected, EqProcessor::low, juce::jlimit (10.0f, std::max (10.0f, high / 1.2f), hz));
        else set (selected, EqProcessor::high, juce::jlimit (std::min (20000.0f, low * 1.2f), 20000.0f, hz));
        show();
        return;
    }
    if (dragged < 0)
    {
        if (! e.mouseWasDraggedSinceMouseDown() || e.mods.isPopupMenu()) return;
        lasso = { e.mouseDownPosition, e.position };
        int lead = -1;
        std::array<bool, maxBands> inside {};
        for (int i = 0; i < maxBands; ++i)
            if (used (i) && lasso.contains (handle (i))) { inside[(size_t) i] = true; lead = lead < 0 ? i : lead; }
        if (inside != group)
        {
            choose (lead);
            group = inside;
        }
        show();
        return;
    }
    const float fine = e.mods.isShiftDown() ? 0.2f : 1.0f;
    const auto moved = (e.position - e.mouseDownPosition) * fine;
    const float lift = moved.y * (float) (2 * span / std::max (0.1, processor.gainScale())) / (float) getHeight();
    for (int i = 0; i < maxBands; ++i)
    {
        if (! inGroup (i) || ! used (i)) continue;
        if (! e.mods.isAltDown()) set (i, EqProcessor::frequency, juce::jlimit (10.0f, 20000.0f, (float) toHz (toX (startFrequency[(size_t) i]) + moved.x)));
        if (hasGain (processor.band (i).shape)) set (i, EqProcessor::gain, juce::jlimit (-30.0f, 30.0f, startGain[(size_t) i] - lift));
    }
    show();
}

void Graph::mouseUp (const juce::MouseEvent& e)
{
    if (edge >= 0)
    {
        processor.parameter (selected, edge == 0 ? EqProcessor::low : EqProcessor::high).endChangeGesture();
        edge = -1;
        look (e.position);
        return;
    }
    lasso = {};
    show();
    if (dragged < 0) return;
    for (int i = 0; i < maxBands; ++i)
    {
        if (! inGroup (i)) continue;
        processor.parameter (i, EqProcessor::frequency).endChangeGesture();
        processor.parameter (i, EqProcessor::gain).endChangeGesture();
    }
    dragged = -1;
    look (e.position);
}

void Graph::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (const int hit = bandAt (e.position); hit >= 0)
    {
        set (hit, EqProcessor::gain, 0);
        return;
    }
    const double hz = toHz (e.position.x);
    const auto kind = hz < 40 ? Shape::lowCut : hz > 14000 ? Shape::highCut : hz < 110 ? Shape::lowShelf : hz > 7000 ? Shape::highShelf : Shape::bell;
    add (kind, hz, hasGain (kind) ? toDb (e.position.y) : 0);
}

void Graph::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int hit = bandAt (e.position), band = hit >= 0 ? hit : selected;
    if (band < 0) return;
    set (band, EqProcessor::q, juce::jlimit (0.05f, 40.0f, processor.value (band, EqProcessor::q) * std::pow (2.0f, w.deltaY * (e.mods.isShiftDown() ? 0.3f : 1.5f))));
}

bool Graph::keyPressed (const juce::KeyPress& k)
{
    if (selected >= 0 && (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey)) { removeGroup(); return true; }
    if (k == juce::KeyPress::escapeKey && selected >= 0) { choose (-1); return true; }
    if (k == juce::KeyPress ('c', juce::ModifierKeys::commandModifier, 0)) { copy(); return true; }
    if (k == juce::KeyPress ('v', juce::ModifierKeys::commandModifier, 0)) { paste(); return true; }
    if (k == juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0)) { selectAll(); return true; }
    if (k == juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0)) return processor.undo.undo();
    if (k == juce::KeyPress ('z', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0)) return processor.undo.redo();
    return false;
}

// Measuring

void Graph::analyse (const Tap& tap, Spectrum& s, double passed)
{
    std::fill (work.begin(), work.end(), 0.0f);
    tap.latest (work.data(), length);
    hann.multiplyWithWindowingTable (work.data(), (size_t) length);
    fft.performFrequencyOnlyForwardTransform (work.data(), true);
    const auto over = [passed] (double each) { return (float) (1 - std::pow (1 - each, 40 * passed)); };
    const int speed = scene.speed;
    const float rise = over (speed <= 0 ? 0.2 : speed == 1 ? 0.45 : 0.8), fall = over (speed <= 0 ? 0.035 : speed == 1 ? 0.09 : 0.25);
    for (size_t i = 0; i < s.size(); ++i)
    {
        const float db = juce::Decibels::gainToDecibels (work[i] * 2.0f / (float) length, -160.0f);
        s[i] += (db - s[i]) * (db > s[i] ? rise : fall);
    }
}

void Graph::measure()
{
    const auto columns = (size_t) getWidth() / 2 + 2;
    total.assign (columns, 0);
    const bool linear = processor.linearPhase();
    const double r = rate();
    for (int i = 0; i < maxBands; ++i)
    {
        const auto b = processor.band (i);
        auto& own = single[(size_t) i];
        own.clear();
        if (! b.on) continue;
        own.resize (columns);
        const double gain = b.gain + processor.liveGain (i);
        const auto d = linear ? prototype (b.shape, b.order, b.frequency, gain, b.q, r) : design (b.shape, b.order, b.frequency, gain, b.q, r);
        for (size_t c = 0; c < columns; ++c)
        {
            const double w = 2 * std::numbers::pi * std::min (toHz ((float) c * 2), r * 0.4999) / r;
            total[c] += own[c] = 10 * std::log10 ((linear ? analoguePower (d, w) : digitalPower (d, w)) + 1e-14);
        }
    }
}

void Graph::show()
{
    {
        const std::lock_guard lock (guard);
        shared = { selected, dragged, hovered, ghost, group, lasso, frozen, processor.view ("before", 1) != 0, processor.view ("after", 1) != 0, processor.view ("speed", 1), processor.view ("range", 90), processor.view ("tilt", 45), processor.view ("span", 0) };
    }
    if (! ownThread()) repaint();
}

void Graph::follow()
{
    if (selected >= 0 && ! used (selected)) choose (-1);
    show();
}

void Graph::advance (double passed)
{
    {
        const std::lock_guard lock (guard);
        scene = shared;
    }
    if (! scene.frozen)
    {
        analyse (processor.before, pre, passed);
        analyse (processor.after, post, passed);
    }
    double most = 0;
    for (int i = 0; i < maxBands; ++i)
        if (const auto b = processor.band (i); b.on && hasGain (b.shape)) most = std::max ({ most, std::abs (b.gain), std::abs (b.gain + b.range) });
    if (scene.span > 0) wantedSpan = scene.span * 1.2;
    else if (scene.dragged < 0) wantedSpan = most > 13.5 ? 36 : 14.4;
    if (const double off = wantedSpan - span; off != 0) span = std::abs (off) < 0.05 ? wantedSpan : span + off * (1 - std::exp (-passed * 11.5));
    measure();
}

juce::Path Graph::trace (const Spectrum& s) const
{
    const double bin = rate() / length, tilt = scene.tilt / 10.0;
    const float bottom = (float) -scene.range - 6;
    const float h = (float) getHeight();
    juce::Path p;
    std::vector<juce::Point<float>> points;
    for (float x = 0; x <= (float) getWidth() + 3; x += 3)
    {
        const double hz = toHz (x), centre = hz / bin, reach = std::max (1.4, centre * 0.018);
        if (centre + 1 >= length / 2) break;
        double sum = 0, weight = 0;
        for (int i = std::max (1, (int) std::ceil (centre - reach)); i <= std::min (length / 2, (int) (centre + reach)); ++i)
        {
            const double w = 0.5 + 0.5 * std::cos (std::numbers::pi * (i - centre) / reach);
            sum += w * s[(size_t) i];
            weight += w;
        }
        const double db = (weight > 0 ? sum / weight : -160) + tilt * std::log2 (std::max (20.0, hz) / 1000);
        points.push_back ({ x, juce::jmap (juce::jlimit (bottom, 6.0f, (float) db), bottom, 6.0f, h + 2, h * 0.05f) });
    }
    if (points.size() < 3) return p;
    p.startNewSubPath (points[0]);
    for (size_t i = 1; i + 1 < points.size(); ++i) p.quadraticTo (points[i], (points[i] + points[i + 1]) / 2);
    p.lineTo (points.back());
    return p;
}

// Drawing

void Graph::drawBackdrop (float scale)
{
    const auto w = (float) getWidth(), h = (float) getHeight();
    backdropSpan = span;
    backdrop = juce::Image (juce::Image::RGB, juce::roundToInt (w * scale), juce::roundToInt (h * scale), false);
    juce::Graphics g (backdrop);
    g.addTransform (juce::AffineTransform::scale (scale));
    g.setGradientFill (juce::ColourGradient (Skin::dusk, w / 2, h * 0.42f, Skin::night, w / 2, h * 1.25f, true));
    g.fillAll();
    juce::Path lead;
    const float cell = 56;
    for (float x = -h; x < w; x += cell)
    {
        lead.startNewSubPath (x, 0);
        lead.lineTo (x + h, h);
        lead.startNewSubPath (x, h);
        lead.lineTo (x + h, 0);
    }
    g.setColour (juce::Colours::white.withAlpha (0.014f));
    g.strokePath (lead, juce::PathStrokeType (1));
    g.setFont (Skin::font (12));
    for (int decade = 10; decade <= 10000; decade *= 10)
        for (int m = 1; m < 10; ++m)
        {
            const int hz = decade * m;
            if (hz > 20000) break;
            const bool named = m == 1 || m == 2 || m == 5;
            const float x = toX (hz);
            g.setColour (juce::Colours::white.withAlpha (m == 1 ? 0.085f : named ? 0.05f : 0.022f));
            g.fillRect (x, 0.0f, 1.0f, h);
            if (! named || hz < 20) continue;
            g.setColour (Skin::faint);
            g.drawText (hz < 1000 ? juce::String (hz) : juce::String (hz / 1000) + "k", juce::Rectangle<float> (x - 24, h - 24, 48, 16), juce::Justification::centred);
        }
    const int unit = span > 22 ? 10 : span > 10 ? 6 : span > 5 ? 2 : 1;
    for (int db = -30; db <= 30; db += unit)
    {
        const float y = toY (db);
        if (y < 14 || y > h - 30) continue;
        g.setColour (juce::Colours::white.withAlpha (db == 0 ? 0.17f : 0.05f));
        g.fillRect (0.0f, y, w, 1.0f);
        if (y < 60) continue;
        g.setColour (Skin::faint);
        g.drawText ((db > 0 ? "+" : "") + juce::String (db), juce::Rectangle<float> (w - 46, y - 18, 36, 16), juce::Justification::right);
    }
}

void Graph::drawReadout (juce::Graphics& g, int band) const
{
    const auto at = handle (band);
    juce::String text = processor.parameter (band, EqProcessor::frequency).getCurrentValueAsText();
    if (hasGain (processor.band (band).shape)) text << "    " << processor.parameter (band, EqProcessor::gain).getCurrentValueAsText();
    text << "    Q " << processor.parameter (band, EqProcessor::q).getCurrentValueAsText();
    const auto font = Skin::font (13);
    const float wide = juce::GlyphArrangement::getStringWidth (font, text) + 26;
    auto box = juce::Rectangle<float> (wide, 28).withCentre ({ at.x, at.y - 36 });
    if (box.getY() < 8) box.setY (at.y + 22);
    box.setX (juce::jlimit (8.0f, (float) getWidth() - wide - 8, box.getX()));
    g.setColour (Skin::panel.withAlpha (0.94f));
    g.fillRoundedRectangle (box, 8);
    g.setColour (Skin::glass (band).withAlpha (0.65f));
    g.drawRoundedRectangle (box, 8, 1);
    g.setColour (Skin::ivory);
    g.setFont (font);
    g.drawText (text, box, juce::Justification::centred);
}

void Graph::drawRange (juce::Graphics& g) const
{
    if (scene.selected < 0 || ! used (scene.selected) || processor.value (scene.selected, EqProcessor::ranged) < 0.5f) return;
    const auto tint = Skin::glass (scene.selected);
    const float y = (float) getHeight() - 42, a = std::max (8.0f, toX (processor.value (scene.selected, EqProcessor::low))), b = std::min ((float) getWidth() - 8, toX (processor.value (scene.selected, EqProcessor::high)));
    g.setColour (tint.withAlpha (0.10f));
    g.fillRect (juce::Rectangle<float> (a, y - 13, b - a, 26));
    g.setColour (tint.withAlpha (0.8f));
    g.fillRect (juce::Rectangle<float> (a, y - 1, b - a, 2));
    for (float x : { a, b })
    {
        g.setColour (Skin::night);
        g.fillPath (Skin::lozenge ({ x, y }, 8));
        g.setColour (tint);
        g.strokePath (Skin::lozenge ({ x, y }, 8), juce::PathStrokeType (2));
    }
    if (b - a < 190) return;
    g.setFont (Skin::font (12));
    const auto label = processor.parameter (scene.selected, EqProcessor::low).getCurrentValueAsText() + "  to  " + processor.parameter (scene.selected, EqProcessor::high).getCurrentValueAsText();
    const float wide = juce::GlyphArrangement::getStringWidth (Skin::font (12), label) + 20;
    const auto box = juce::Rectangle<float> (wide, 20).withCentre ({ (a + b) / 2, y });
    g.setColour (Skin::night);
    g.fillRoundedRectangle (box, 6);
    g.setColour (Skin::ivory);
    g.drawText (label, box, juce::Justification::centred);
}

void Graph::draw (juce::Graphics& g, juce::Rectangle<float> area, float scale)
{
    const auto w = (float) getWidth(), h = (float) getHeight();
    if (backdrop.isNull() || std::abs (backdropSpan - span) > 0 || backdrop.getWidth() != juce::roundToInt (w * scale) || backdrop.getHeight() != juce::roundToInt (h * scale)) drawBackdrop (scale);
    g.drawImage (backdrop, area);
    if (total.empty()) return;

    // Spectrum

    if (auto fill = trace (pre); ! fill.isEmpty() && scene.before)
    {
        fill.lineTo (fill.getCurrentPosition().x, h + 4);
        fill.lineTo (0, h + 4);
        fill.closeSubPath();
        g.setGradientFill (juce::ColourGradient (Colour (0xff8088c8).withAlpha (0.24f), 0, h * 0.25f, Colour (0xff8088c8).withAlpha (0.03f), 0, h, false));
        g.fillPath (fill);
    }
    if (scene.after)
    {
        g.setColour (Colour (0xffb9c0f5).withAlpha (0.5f));
        g.strokePath (trace (post), juce::PathStrokeType (1.2f, juce::PathStrokeType::curved));
    }

    // Glass

    const auto curve = [&] (auto&& value)
    {
        juce::Path p;
        for (size_t c = 0; c < total.size(); ++c)
        {
            const float y = juce::jlimit (-20.0f, h + 20, toY (value (c)));
            if (c == 0) p.startNewSubPath (0, y);
            else p.lineTo ((float) c * 2, y);
        }
        return p;
    };
    const float zero = toY (0);
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < maxBands; ++i)
        {
            const auto& own = single[(size_t) i];
            const bool strong = i == scene.selected || i == scene.hovered;
            if (own.empty() || strong != (pass == 1)) continue;
            const auto tint = Skin::glass (i);
            auto p = curve ([&] (size_t c) { return own[c]; });
            const auto line = p;
            p.lineTo (w + 4, zero);
            p.lineTo (0, zero);
            p.closeSubPath();
            const auto b = processor.band (i);
            const double tall = hasGain (b.shape) ? std::max (3.0, std::abs (b.gain + processor.liveGain (i))) : span.load();
            const float reach = (float) (tall / (2 * span)) * h;
            juce::ColourGradient light (tint.withAlpha (strong ? 0.62f : 0.36f), 0, zero - reach, tint.withAlpha (strong ? 0.62f : 0.36f), 0, zero + reach, false);
            light.addColour (0.5, tint.withAlpha (strong ? 0.10f : 0.04f));
            g.setGradientFill (light);
            g.fillPath (p);
            const auto strength = [&] (size_t c)
            {
                const float away = juce::jlimit (0.0f, 1.0f, std::abs (toY (own[c]) - zero) / 14);
                return tint.withAlpha ((strong ? 0.95f : 0.5f) * std::sqrt (away) * (1.5f - 0.5f * away));
            };
            juce::ColourGradient along (strength (0), 0, 0, strength (own.size() - 1), w, 0, false);
            for (int k = 1; k < 64; ++k) along.addColour (k / 64.0, strength ((own.size() - 1) * (size_t) k / 64));
            g.setGradientFill (along);
            g.strokePath (line, juce::PathStrokeType (strong ? 1.5f : 1.0f));
            if (std::abs (b.range) > 0.01 && hasGain (b.shape))
            {
                const float x = toX (b.frequency), a = toY (b.gain), y = juce::jlimit (6.0f, h - 6, toY (b.gain + b.range));
                g.setColour (tint.withAlpha (strong ? 0.9f : 0.5f));
                const float dash[] { 2, 4 };
                g.drawDashedLine ({ x, a, x, y }, dash, 2, 1.5f);
                g.strokePath (Skin::lozenge ({ x, y }, 5), juce::PathStrokeType (1.5f));
            }
        }

    // Curve

    bool spectral = false;
    for (int i = 0; i < maxBands; ++i) spectral = spectral || (processor.value (i, EqProcessor::on) > 0.5f && processor.value (i, EqProcessor::spectral) > 0.5f);
    if (spectral)
    {
        g.setColour (Skin::ivory.withAlpha (0.55f));
        g.strokePath (curve ([&] (size_t c) { return total[c] + processor.spectralGain (toHz ((float) c * 2)); }), juce::PathStrokeType (1.1f));
    }
    const auto sum = curve ([&] (size_t c) { return total[c]; });
    for (const auto& [width, alpha] : { std::pair { 12.0f, 0.045f }, { 7.0f, 0.08f }, { 2.4f, 1.0f } })
    {
        g.setColour (Skin::ivory.withAlpha (alpha));
        g.strokePath (sum, juce::PathStrokeType (width, juce::PathStrokeType::curved));
    }

    // Handles

    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < maxBands; ++i)
        {
            if (processor.value (i, EqProcessor::on) < 0.5f || (i == scene.selected) != (pass == 1)) continue;
            const auto at = handle (i);
            const bool chosenOne = i == scene.selected, over = i == scene.hovered, lit = processor.value (i, EqProcessor::active) > 0.5f, joined = scene.group[(size_t) i];
            const auto tint = lit ? Skin::glass (i) : Colour (0xff5b5f7c);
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
        }
    drawRange (g);
    if (! scene.lasso.isEmpty())
    {
        g.setColour (Skin::ivory.withAlpha (0.06f));
        g.fillRect (scene.lasso);
        g.setColour (Skin::ivory.withAlpha (0.4f));
        g.drawRect (scene.lasso, 1);
    }
    if (scene.ghost >= 0 && scene.dragged < 0 && scene.lasso.isEmpty())
    {
        const auto at = onLine (scene.ghost);
        g.setGradientFill (juce::ColourGradient (Skin::ivory.withAlpha (0.35f), at.x, at.y, Skin::ivory.withAlpha (0.0f), at.x + 26, at.y, true));
        g.fillEllipse (juce::Rectangle<float> (52, 52).withCentre (at));
        g.setColour (Skin::night);
        g.fillPath (Skin::lozenge (at, 9));
        g.setColour (Skin::ivory);
        g.strokePath (Skin::lozenge (at, 9), juce::PathStrokeType (1.8f));
        g.fillRect (juce::Rectangle<float> (7, 1.4f).withCentre (at));
        g.fillRect (juce::Rectangle<float> (1.4f, 7).withCentre (at));
    }
    if (const int band = scene.dragged >= 0 ? scene.dragged : scene.hovered; band >= 0 && processor.value (band, EqProcessor::on) > 0.5f) drawReadout (g, band);
}
