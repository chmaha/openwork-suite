#include "Editor.h"
#include "Numbers.h"

using namespace openwork;
using juce::Colour;

static double middle (const multiband::Band& b) { return std::sqrt (b.low * b.high); }

Graph::Graph (P& p) : processor (p)
{
    setWantsKeyboardFocus (true);
    setOpaque (true);
    setTitle ("Band graph");
    for (int i = P::bands; --i >= 0;)
        if (used (i)) selected = i;
    share();
}

// State

void Graph::follow()
{
    if (selected >= 0 && ! used (selected)) selected = -1;
    if (selected < 0 && held.band < 0)
        for (int i = P::bands; --i >= 0;)
            if (used (i)) selected = i;
    reach = processor.view ("reach", 20);
    shows = processor.view ("shows", 3);
    keeps = processor.view ("keeps", 0) != 0;
    share();
}

void Graph::share()
{
    {
        const std::lock_guard lock (guard);
        shared = { selected, over, held };
    }
    if (! ownThread()) repaint();
}

void Graph::choose (int band)
{
    selected = band;
    share();
    if (changed) changed();
}

bool Graph::room() const
{
    for (int i = 0; i < P::bands; ++i)
        if (! used (i)) return true;
    return false;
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
juce::Point<float> Graph::node (int i) const { const auto b = processor.band (i); return { (toX (b.low) + toX (b.high)) / 2, juce::jlimit (30.0f, (float) getHeight() - 40, toY (b.level)) }; }
juce::Point<float> Graph::rangeGrip (int i) const { const auto b = processor.band (i); return { node (i).x, juce::jlimit (18.0f, (float) getHeight() - 28, toY (b.level + b.range)) }; }

Graph::Hit Graph::hitAt (juce::Point<float> at) const
{
    Hit best;
    float nearest = 17;
    for (int i = 0; i < P::bands; ++i)
    {
        if (! used (i)) continue;
        if (const float d = node (i).getDistanceFrom (at) - (i == selected ? 2.0f : 0.0f); d < nearest) { nearest = d; best = { Grip::node, i }; }
        if (i == selected)
            if (const float d = rangeGrip (i).getDistanceFrom (at); d < nearest) { nearest = d; best = { Grip::range, i }; }
    }
    if (best.band >= 0) return best;
    for (int i = 0; i < P::bands; ++i)
    {
        if (! used (i)) continue;
        const int right = neighbour (i, true);
        if (! joined (i, right)) continue;
        const float off = std::abs (toX (processor.band (i).high) - at.x);
        if (off < 11 && at.y > 10 && at.y < 52) return { Grip::both, right == selected ? right : i, i, right };
        if (off < 7 && i != selected && right != selected) return { Grip::either, i, i, right };
    }
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < P::bands; ++i)
        {
            if (! used (i) || (i == selected) != (pass == 0)) continue;
            const auto b = processor.band (i);
            const float a = std::abs (toX (b.low) - at.x), c = std::abs (toX (b.high) - at.x);
            if (juce::jmin (a, c) < 7) return { a < c ? Grip::low : Grip::high, i };
        }
    for (int i = 0; i < P::bands; ++i)
        if (used (i) && at.x > toX (processor.band (i).low) && at.x < toX (processor.band (i).high)) return { Grip::body, i };
    return {};
}

// Editing

int Graph::add (double hz)
{
    int slot = -1;
    double low = juce::jmax (20.0, hz / 1.9), high = juce::jmin (20000.0, hz * 1.9);
    for (int i = P::bands; --i >= 0;)
    {
        if (! used (i)) { slot = i; continue; }
        const auto b = processor.band (i);
        if (b.low < hz && b.high > hz) return -1;
        if (b.high <= hz) low = juce::jmax (low, b.high);
        else high = juce::jmin (high, b.low);
    }
    if (slot < 0 || high < low * 1.12) return -1;
    processor.undo.beginNewTransaction();
    for (int f = P::on; f < P::fields; ++f)
    {
        auto& p = processor.parameter (slot, (P::Field) f);
        p.setValueNotifyingHost (p.getDefaultValue());
    }
    for (auto f : { P::low, P::sideLow }) processor.put (slot, f, (float) low);
    for (auto f : { P::high, P::sideHigh }) processor.put (slot, f, (float) high);
    processor.put (slot, P::used, 1);
    choose (slot);
    return slot;
}

void Graph::split (int i)
{
    if (i < 0) return;
    const auto b = processor.band (i);
    const double at = middle (b);
    if (b.high < b.low * 1.3) return;
    int slot = -1;
    for (int k = P::bands; --k >= 0;)
        if (! used (k)) slot = k;
    if (slot < 0) return;
    processor.undo.beginNewTransaction();
    for (int f = P::on; f < P::fields; ++f) processor.parameter (slot, (P::Field) f).setValueNotifyingHost (processor.parameter (i, (P::Field) f).getValue());
    processor.put (i, P::high, (float) at);
    processor.put (slot, P::low, processor.value (i, P::high));
    processor.put (slot, P::used, 1);
    choose (slot);
}

void Graph::remove (int i)
{
    if (i < 0) return;
    processor.undo.beginNewTransaction();
    processor.put (i, P::used, 0);
    processor.put (i, P::solo, 0);
    processor.put (i, P::hear, 0);
    over = held = {};
    choose (-1);
}

static void options (juce::PopupMenu& m, MultibandProcessor& p, int band, Graph::P::Field f)
{
    const auto words = p.parameter (band, f).getAllValueStrings();
    for (int k = 0; k < words.size(); ++k) m.addItem (words[k], true, k == (int) p.value (band, f), [&p, band, f, k] { p.undo.beginNewTransaction(); p.put (band, f, (float) k); });
}

void Graph::slopes (juce::Component& under, P::Field f)
{
    if (selected < 0) return;
    juce::PopupMenu m;
    m.setLookAndFeel (&getLookAndFeel());
    options (m, processor, selected, f);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (under));
}

void Graph::scales (juce::PopupMenu& m)
{
    const auto put = [this] (const char* name, int v) { return [this, name, v] { processor.show (name, v); follow(); }; };
    m.addSectionHeader ("Scale");
    for (int db : { 5, 10, 20, 35 }) m.addItem (juce::String::fromUTF8 ("\xc2\xb1") + juce::String (db) + " dB", true, reach == db, put ("reach", db));
    m.addSectionHeader ("Spectrum");
    const char* words[] { "Sound going in", "Sound coming out", "Sidechain input" };
    for (int k = 0; k < 3; ++k) m.addItem (words[k], true, (shows & (1 << k)) != 0, put ("shows", shows ^ (1 << k)));
    m.addItem ("Hold the highest", true, keeps, put ("keeps", keeps ? 0 : 1));
}

void Graph::menu (int i)
{
    juce::PopupMenu m, lower, upper, place, graph;
    m.setLookAndFeel (&getLookAndFeel());
    options (m, processor, i, P::mode);
    m.addSeparator();
    options (lower, processor, i, P::lowSlope);
    options (upper, processor, i, P::highSlope);
    options (place, processor, i, P::place);
    m.addSubMenu ("Lower slope", lower, ! processor.band (i).fromBottom());
    m.addSubMenu ("Upper slope", upper, ! processor.band (i).toTop());
    m.addSubMenu ("Works on", place);
    m.addSeparator();
    const auto flip = [this, i] (P::Field f) { return [this, i, f] { processor.undo.beginNewTransaction(); processor.put (i, f, processor.is (i, f) ? 0 : 1); }; };
    m.addItem ("Solo", true, processor.is (i, P::solo), flip (P::solo));
    m.addItem ("Mute", true, processor.is (i, P::mute), flip (P::mute));
    m.addItem ("Switched on", true, processor.is (i, P::on), flip (P::on));
    m.addItem ("Reset level", [this, i] { processor.undo.beginNewTransaction(); processor.put (i, P::level, 0); });
    m.addSeparator();
    m.addItem ("Split band", room(), false, [this, i] { split (i); });
    m.addItem ("Remove band", [this, i] { remove (i); });
    m.addSeparator();
    scales (graph);
    m.addSubMenu ("Graph", graph);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
}

// Mouse

void Graph::mark (bool begin)
{
    for (size_t k = 0; k < dragged.size(); ++k)
    {
        auto& p = processor.parameter (draggedBands[k], dragged[k]);
        if (begin) p.beginChangeGesture();
        else p.endChangeGesture();
    }
    if (! begin)
    {
        dragged.clear();
        draggedBands.clear();
    }
}

void Graph::grab (Hit h, juce::Point<float> at)
{
    held = h;
    origin = at;
    dragged.clear();
    draggedBands.clear();
    const auto take = [this] (int band, P::Field f) { draggedBands.push_back (band); dragged.push_back (f); };
    const auto b = processor.band (h.band);
    startLow = b.low;
    startHigh = b.high;
    startLevel = b.level;
    startRange = b.range;
    const int below = neighbour (h.band, false), above = neighbour (h.band, true);
    floor = below >= 0 ? processor.band (below).high : 20;
    ceiling = above >= 0 ? processor.band (above).low : 20000;
    if (h.grip == Grip::node) for (auto f : { P::level, P::low, P::high }) take (h.band, f);
    if (h.grip == Grip::range) take (h.band, P::range);
    if (h.grip == Grip::low) take (h.band, P::low);
    if (h.grip == Grip::high) take (h.band, P::high);
    if (h.grip == Grip::both)
    {
        take (h.left, P::high);
        take (h.right, P::low);
        floor = processor.band (h.left).low * 1.12;
        ceiling = processor.band (h.right).high / 1.12;
    }
    mark (true);
    share();
}

void Graph::mouseMove (const juce::MouseEvent& e)
{
    over = hitAt (e.position);
    const auto g = over.grip;
    setMouseCursor (g == Grip::none ? juce::MouseCursor::CrosshairCursor : g == Grip::range ? juce::MouseCursor::UpDownResizeCursor : g == Grip::node || g == Grip::body ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::LeftRightResizeCursor);
    share();
}

void Graph::mouseExit (const juce::MouseEvent&)
{
    over = {};
    share();
}

void Graph::mouseDown (const juce::MouseEvent& e)
{
    if (isShowing()) grabKeyboardFocus();
    const auto h = hitAt (e.position);
    if (h.band < 0)
    {
        if (! e.mods.isPopupMenu()) return;
        juce::PopupMenu m;
        m.setLookAndFeel (&getLookAndFeel());
        scales (m);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
        return;
    }
    if (h.grip != Grip::either) choose (h.band);
    if (e.mods.isPopupMenu()) return menu (h.band);
    processor.undo.beginNewTransaction();
    grab (h, e.position);
}

void Graph::mouseDrag (const juce::MouseEvent& e)
{
    if (held.band < 0 || e.mods.isPopupMenu()) return;
    const auto moved = e.position - origin;
    const float fine = e.mods.isShiftDown() ? 0.2f : 1.0f;
    if (held.grip == Grip::either)
    {
        if (std::abs (moved.x) < 3) return;
        const bool left = moved.x < 0;
        const Hit next { left ? Grip::high : Grip::low, left ? held.left : held.right };
        choose (next.band);
        grab (next, origin);
    }
    const int i = held.band;
    const double decibels = -moved.y * fine / (getHeight() * per());
    const auto at = [&] (double start) { return juce::jlimit (20.0, 20000.0, start * toHz (moved.x * fine) / toHz (0)); };
    if (held.grip == Grip::range) processor.put (i, P::range, (float) juce::jlimit (-30.0, 30.0, startRange + decibels));
    if (held.grip == Grip::low)
    {
        const double hz = at (startLow);
        processor.put (i, P::low, (float) (toX (hz) - toX (floor) < 6 ? floor : juce::jmin (hz, startHigh / 1.12)));
    }
    if (held.grip == Grip::high)
    {
        const double hz = at (startHigh);
        processor.put (i, P::high, (float) (toX (ceiling) - toX (hz) < 6 ? ceiling : juce::jmax (hz, startLow * 1.12)));
    }
    if (held.grip == Grip::both)
    {
        const double hz = juce::jlimit (floor, juce::jmax (floor, ceiling), at (held.band == held.left ? startHigh : startLow));
        processor.put (held.left, P::high, (float) hz);
        processor.put (held.right, P::low, (float) hz);
    }
    if (held.grip == Grip::node && e.mods.isCommandDown())
    {
        const double wider = std::pow (toHz (moved.x * fine) / toHz (0), 0.5), least = std::sqrt (juce::jmin (1.0, startLow * 1.12 / startHigh));
        processor.put (i, P::low, (float) juce::jmax (floor, startLow / juce::jmax (least, wider)));
        processor.put (i, P::high, (float) juce::jmin (ceiling, startHigh * juce::jmax (least, wider)));
    }
    else if (held.grip == Grip::node)
    {
        processor.put (i, P::level, (float) juce::jlimit (-30.0, 30.0, startLevel + decibels));
        const double least = floor / startLow, most = juce::jmax (least, ceiling / startHigh);
        double times = e.mods.isAltDown() ? 1 : juce::jlimit (least, most, toHz (moved.x * fine) / toHz (0));
        if (! e.mods.isAltDown() && std::abs (moved.x) > 6)
        {
            if (toX (startLow * times) - toX (floor) < 6) times = least;
            else if (toX (ceiling) - toX (startHigh * times) < 6) times = most;
        }
        processor.put (i, P::low, (float) (startLow * times));
        processor.put (i, P::high, (float) (startHigh * times));
    }
    share();
}

void Graph::mouseUp (const juce::MouseEvent& e)
{
    mark (false);
    held = {};
    over = hitAt (e.position);
    share();
}

void Graph::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto h = hitAt (e.position);
    if (h.band < 0) add (toHz (e.position.x));
    else if (h.grip == Grip::node) { processor.undo.beginNewTransaction(); processor.put (h.band, P::level, 0); }
    else if (h.grip == Grip::range) { processor.undo.beginNewTransaction(); processor.put (h.band, P::range, processor.parameter (h.band, P::range).convertFrom0to1 (processor.parameter (h.band, P::range).getDefaultValue())); }
}

void Graph::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const auto h = hitAt (e.position);
    const int i = h.band >= 0 ? h.band : selected;
    if (i < 0) return;
    if (const auto time = juce::Time::getMillisecondCounter(); time - std::exchange (wheeled, time) > 500) processor.undo.beginNewTransaction();
    if (e.mods.isCommandDown())
    {
        const auto b = processor.band (i);
        const int left = neighbour (i, false), right = neighbour (i, true);
        const double times = std::pow (2.0, w.deltaY * 0.5);
        if (b.high * times < b.low / times * 1.12) return;
        processor.put (i, P::low, (float) juce::jmax (left >= 0 ? processor.band (left).high : 20.0, b.low / times));
        processor.put (i, P::high, (float) juce::jmin (right >= 0 ? processor.band (right).low : 20000.0, b.high * times));
        return;
    }
    processor.put (i, P::range, juce::jlimit (-30.0f, 30.0f, processor.value (i, P::range) + w.deltaY * (e.mods.isShiftDown() ? 1.0f : 6.0f)));
}

bool Graph::keyPressed (const juce::KeyPress& k)
{
    const auto command = juce::ModifierKeys::commandModifier;
    if (selected >= 0 && (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey)) { remove (selected); return true; }
    if (k == juce::KeyPress ('z', command, 0)) return processor.undo.undo();
    if (k == juce::KeyPress ('z', command | juce::ModifierKeys::shiftModifier, 0)) return processor.undo.redo();
    return false;
}

// Drawing

void Graph::advance (double passed)
{
    {
        const std::lock_guard lock (guard);
        now = shared;
    }
    sight.settings = processor.settings();
    for (size_t i = 0; i < P::bands; ++i)
    {
        const auto& b = sight.settings.band[i];
        const double goal = b.active() ? processor.moved[i].load() : 0;
        sight.moved[i] += (goal - sight.moved[i]) * (1 - std::exp (-passed / 0.018));
        sight.gain[i] = b.level * sight.settings.mix + sight.moved[i];
    }
    const auto area = getLocalBounds().toFloat();
    const auto low = area.withTrimmedTop (area.getHeight() * 0.3f).withTrimmedBottom (38);
    for (const auto& [bit, eye, tap, path] : { std::tuple { 1, &before, &processor.before, &input }, { 2, &analyser, &processor.after, &result }, { 4, &aside, &processor.outside, &outside } })
    {
        path->clear();
        if ((shows & bit) == 0) continue;
        eye->advance (*tap, passed, keeps);
        *path = eye->path (low, rate(), false, -90, 0);
    }
}

juce::Path Graph::line (const std::function<double (double)>& level) const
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

void Graph::drawBackdrop (float scale)
{
    const auto a = getLocalBounds().toFloat();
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
    const int gap = reach < 8 ? 2 : reach < 15 ? 3 : reach < 25 ? 6 : 10;
    drawn = reach;
    for (int db = -4 * gap; db <= 3 * gap; db += gap)
    {
        g.setColour (Skin::rim.withAlpha (db == 0 ? 0.8f : 0.3f));
        g.fillRect (0.0f, toY (db), a.getWidth(), 1.0f);
        g.setColour (Skin::muted);
        g.drawText ((db > 0 ? "+" : "") + juce::String (db) + (db == 0 ? " dB" : ""), juce::Rectangle<float> (a.getRight() - 64, toY (db) - 16, 54, 14), juce::Justification::right);
    }
}

void Graph::drawBand (juce::Graphics& g, int i)
{
    const auto& b = sight.settings.band[(size_t) i];
    const auto tint = Skin::glass (i);
    const bool chosenOne = i == now.selected, busy = chosenOne || i == now.over.band;
    bool any = false;
    for (const auto& other : sight.settings.band) any = any || (other.active() && other.solo);
    const float fade = ! b.on || b.mute || (any && ! b.solo) ? 0.3f : 1.0f, left = toX (b.low), right = toX (b.high), tall = (float) getHeight();
    g.setGradientFill (juce::ColourGradient (tint.withAlpha ((busy ? 0.15f : 0.06f) * fade), 0, 0, tint.withAlpha (0.0f), 0, tall, false));
    g.fillRect (left, 0.0f, right - left, tall);
    const auto curve = [&] (double db) { return line ([&, db] (double hz) { return multiband::shape (b, db, hz, rate(), sight.settings.phase); }); };
    const auto rest = curve (b.level * sight.settings.mix), reach = curve ((b.level + b.range) * sight.settings.mix);
    auto fill = rest;
    std::vector<juce::Point<float>> back;
    for (juce::Path::Iterator it (reach); it.next();) back.push_back ({ it.x1, it.y1 });
    for (size_t k = back.size(); k-- > 0;) fill.lineTo (back[k]);
    fill.closeSubPath();
    g.setColour (tint.withAlpha ((busy ? 0.24f : 0.12f) * fade));
    g.fillPath (fill);
    juce::Path dashes;
    const float gaps[] { 4, 5 };
    juce::PathStrokeType (1.3f).createDashedStroke (dashes, reach, gaps, 2);
    g.setColour (tint.withAlpha ((busy ? 0.75f : 0.4f) * fade));
    g.fillPath (dashes);
    g.setColour (tint.withAlpha ((busy ? 1.0f : 0.6f) * fade));
    g.strokePath (rest, juce::PathStrokeType (1.4f));
}

void Graph::drawGrips (juce::Graphics& g)
{
    const float bottom = (float) getHeight() - 26;
    const auto wide = [&] (int i) { return i == now.selected || i == now.over.band || i == now.over.left || i == now.over.right; };
    for (int i = 0; i < P::bands; ++i)
    {
        const auto& b = sight.settings.band[(size_t) i];
        if (! b.used) continue;
        const auto tint = Skin::glass (i);
        const int above = neighbour (i, true), below = neighbour (i, false);
        for (int end = 0; end < 2; ++end)
        {
            if (end == 0 ? b.fromBottom() : b.toTop()) continue;
            const float x = toX (end == 0 ? b.low : b.high);
            const bool lit = (now.over.grip == Grip::both || now.over.grip == Grip::either) && (end == 0 ? now.over.right : now.over.left) == i;
            const bool mine = now.over.band == i && now.over.grip == (end == 0 ? Grip::low : Grip::high);
            g.setColour (tint.withAlpha (lit || mine ? 1.0f : i == now.selected ? 0.7f : wide (i) ? 0.5f : 0.32f));
            const float shift = end == 0 ? 0.5f : -1.5f;
            g.fillRect (x + shift, 0.0f, lit || mine ? 2.0f : 1.2f, bottom);
            g.setColour (tint);
            if (end == 0 ? joined (below, i) : joined (i, above))
            {
                const float w = now.over.grip == Grip::both && lit ? 9.0f : 7.0f;
                juce::Path half;
                half.addRoundedRectangle (end == 0 ? x + 1 : x - 1 - w, 16.0f, w, 28.0f, 4.0f, 4.0f, end == 1, end == 0, end == 1, end == 0);
                g.fillPath (half);
            }
            else g.fillRoundedRectangle (juce::Rectangle<float> (mine ? 8.0f : 6.0f, 24).withCentre ({ x, 30 }), 3);
        }
    }
}

void Graph::drawNodes (juce::Graphics& g)
{
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < P::bands; ++i)
        {
            const auto& b = sight.settings.band[(size_t) i];
            const bool chosenOne = i == now.selected, hovered = now.over.band == i && now.over.grip == Grip::node;
            if (! b.used || chosenOne != (pass == 1)) continue;
            const auto tint = Skin::glass (i).withMultipliedAlpha (b.on ? 1.0f : 0.45f);
            const auto at = node (i);
            if (chosenOne || hovered)
            {
                g.setGradientFill (juce::ColourGradient (tint.withAlpha (0.5f), at.x, at.y, tint.withAlpha (0.0f), at.x + 32, at.y, true));
                g.fillEllipse (juce::Rectangle<float> (64, 64).withCentre (at));
            }
            if (chosenOne)
            {
                const auto end = rangeGrip (i);
                g.setColour (Skin::night);
                g.fillPath (Skin::lozenge (end, 7.5f));
                g.setColour (tint);
                g.strokePath (Skin::lozenge (end, 7.5f), juce::PathStrokeType (now.over.grip == Grip::range ? 2.8f : 2.0f));
                g.setFont (Skin::font (12));
                if (std::abs (end.y - at.y) > 16) g.drawText ("Range " + processor.parameter (i, P::range).getCurrentValueAsText(), juce::Rectangle<float> (130, 16).withCentre ({ end.x, end.y + (end.y > at.y ? 19.0f : -19.0f) }), juce::Justification::centred);
            }
            const float r = chosenOne ? 13.0f : hovered ? 12.0f : 10.5f;
            const auto pane = Skin::lozenge (at, r);
            g.setGradientFill (juce::ColourGradient (tint.brighter (0.45f), at.x, at.y - r, tint.darker (0.12f), at.x, at.y + r, false));
            g.fillPath (pane);
            g.setColour (chosenOne ? Skin::ivory : Skin::night.withAlpha (0.85f));
            g.strokePath (pane, juce::PathStrokeType (chosenOne ? 2.0f : 1.5f));
            g.setColour (Skin::night);
            g.setFont (Skin::font (11.5f, Skin::bold));
            g.drawText (juce::String (i + 1), juce::Rectangle<float> (26, 16).withCentre (at), juce::Justification::centred);
            const double moved = sight.moved[(size_t) i];
            g.setColour (chosenOne ? tint : Skin::muted);
            g.setFont (Skin::font (13, Skin::bold));
            g.drawText (! b.on ? juce::String ("Off") : b.mute ? juce::String ("Muted") : (moved > 0.05 ? "+" : "") + fixed (moved, 1), juce::Rectangle<float> (60, 16).withCentre ({ at.x, 13 }), juce::Justification::centred);
        }
}

void Graph::drawReadout (juce::Graphics& g, juce::Point<float> at, int i) const
{
    const auto text = [&] (P::Field f) { return processor.parameter (i, f).getCurrentValueAsText(); };
    const auto& b = sight.settings.band[(size_t) i];
    const auto grip = now.held.grip;
    juce::String words;
    if (grip == Grip::range) words = "Range " + text (P::range);
    else if (grip == Grip::both || grip == Grip::high || grip == Grip::low) words = text (grip == Grip::low ? P::low : P::high);
    else words = (b.fromBottom() ? "Lowest" : text (P::low)) + " to " + (b.toTop() ? "highest" : text (P::high)) + "    " + text (P::level);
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

void Graph::draw (juce::Graphics& g, juce::Rectangle<float> a, float scale)
{
    if (backdrop.isNull() || drawn != reach || backdrop.getWidth() != juce::roundToInt (a.getWidth() * scale) || backdrop.getHeight() != juce::roundToInt (a.getHeight() * scale)) drawBackdrop (scale);
    g.drawImage (backdrop, a);
    for (const auto& [path, tint, solid, edge] : { std::tuple { &outside, Skin::glass (4), 0.05f, 0.5f }, { &input, Skin::glass (1), 0.1f, 0.0f }, { &result, Skin::glass (6), 0.12f, 0.45f } })
    {
        if (path->isEmpty()) continue;
        auto fill = *path;
        fill.lineTo (a.getRight() + 4, a.getBottom());
        fill.lineTo (a.getX(), a.getBottom());
        fill.closeSubPath();
        g.setColour (tint.withAlpha (solid));
        g.fillPath (fill);
        g.setColour (tint.withAlpha (edge));
        if (edge > 0) g.strokePath (*path, juce::PathStrokeType (1.2f));
    }
    bool any = false;
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < P::bands; ++i)
            if (sight.settings.band[(size_t) i].used && (i == now.selected) == (pass == 1)) { drawBand (g, i); any = true; }
    drawGrips (g);
    const auto total = line ([&] (double hz) { return multiband::response (sight.settings, sight.gain, hz, rate()); });
    for (const auto& [width, alpha] : { std::pair { 11.0f, 0.05f }, { 6.0f, 0.08f }, { 2.4f, 1.0f } })
    {
        g.setColour (Skin::ivory.withAlpha (alpha));
        g.strokePath (total, juce::PathStrokeType (width, juce::PathStrokeType::curved));
    }
    drawNodes (g);
    if (now.held.band >= 0 && now.held.grip != Grip::body && now.held.grip != Grip::either)
    {
        const auto grip = now.held.grip;
        const int i = grip == Grip::both ? now.held.left : now.held.band;
        const auto& b = sight.settings.band[(size_t) i];
        drawReadout (g, grip == Grip::range ? rangeGrip (i) : grip == Grip::node ? node (i) : juce::Point<float> (toX (grip == Grip::low ? b.low : b.high), 84), i);
    }
    if (! any)
    {
        g.setColour (Skin::muted);
        g.setFont (Skin::font (15));
        g.drawText ("Double-click where you want a band", juce::Rectangle<float> (a.getWidth(), 24).withY (toY (0) - 44), juce::Justification::centred);
    }
}
