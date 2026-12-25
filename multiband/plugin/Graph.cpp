#include "Editor.h"

using namespace openwork;
using P = MultibandProcessor;

Graph::Graph (P& p) : processor (p)
{
    setWantsKeyboardFocus (true);
    setOpaque (true);
    setTitle ("Band graph");
    if (const auto all = inOrder(); ! all.empty()) choose (all.front());
    share();
}

// State

void Graph::follow()
{
    if (selected >= 0 && ! used (selected)) { watch (-1); selected = -1; group = {}; idle = false; }
    for (int i = 0; i < P::bands; ++i) group[(size_t) i] = group[(size_t) i] && used (i);
    if (selected < 0 && ! idle && held.band < 0)
        for (int i = P::bands; --i >= 0;)
            if (used (i)) { group = {}; group[(size_t) i] = true; selected = i; watch (i); }
    reach = processor.view ("reach", 20);
    shows = processor.view ("shows", 3);
    keeps = processor.view ("keeps", 0) != 0;
    for (auto* a : { &before, &analyser, &aside }) a->set (processor.view ("order", 12), (float) processor.view ("tilt", 45) / 10, std::array { 0.4f, 1.0f, 2.5f }[(size_t) juce::jlimit (0, 2, processor.view ("speed", 1))]);
    share();
}

void Graph::share()
{
    {
        const std::lock_guard lock (guard);
        shared = { selected, group, over, held, mouse, box, entry };
    }
    if (! ownThread()) repaint();
}

float Graph::toX (double hz) const
{
    const float x = analyser.toX (getLocalBounds().toFloat(), hz);
    return hz <= 20.4 ? juce::jmin (0.0f, x) : hz >= 19900 ? juce::jmax ((float) getWidth(), x) : x;
}

void Graph::zoom (double low, double high)
{
    const double least = std::log (2.0), all = std::log (22000 / 20.0), span = juce::jlimit (least, all, std::log (high / low));
    const double from = juce::jlimit (std::log (20.0), std::log (22000.0) - span, (std::log (low) + std::log (high) - span) / 2);
    lowest = std::exp (from);
    highest = std::exp (from + span);
    for (auto* a : { &before, &analyser, &aside }) a->view (lowest, highest);
    share();
}

juce::Point<float> Graph::node (int i) const
{
    const auto b = processor.band (i);
    const float a = juce::jmax (0.0f, toX (b.low)), c = juce::jmin ((float) getWidth(), toX (b.high));
    return { a < c ? (a + c) / 2 : (toX (b.low) + toX (b.high)) / 2, juce::jlimit (30.0f, (float) getHeight() - 40, toY (b.level)) };
}

juce::Point<float> Graph::rangeGrip (int i) const { const auto b = processor.band (i); return { node (i).x, juce::jlimit (18.0f, (float) getHeight() - 28, toY (b.level + b.range)) }; }

// Finding things

Graph::Hit Graph::hitAt (juce::Point<float> at) const
{
    if (at.y > (float) getHeight() - ruler) return { Grip::scale };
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
    if (selected >= 0 && used (selected) && processor.is (selected, P::ranged))
        if (const auto b = processor.band (selected); std::abs (at.y - ((float) getHeight() - ruler - 10)) < 8)
        {
            const float a = toX (b.sideLow), c = toX (b.sideHigh);
            if (juce::jmin (std::abs (at.x - a), std::abs (at.x - c)) < 9) return { std::abs (at.x - a) < std::abs (at.x - c) ? Grip::hearLow : Grip::hearHigh, selected };
            if (at.x > a && at.x < c) return { Grip::hearBody, selected };
        }
    for (int i = 0; i < P::bands; ++i)
    {
        if (! used (i)) continue;
        const int right = neighbour (i, true);
        if (! joined (i, right)) continue;
        const float off = std::abs (toX (processor.band (i).high) - at.x);
        if (off < 11 && at.y > 10 && at.y < 52) return { Grip::both, right == selected ? right : i, i, right };
        if (off < 11 && std::abs (at.y - 66) < 11 && room()) return { Grip::between, i, i, right };
        if (off < 11 && std::abs (at.y - 90) < 11) return { Grip::part, i, i, right };
        if (off < 7 && i != selected && right != selected) return { Grip::either, i, i, right };
    }
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < P::bands; ++i)
        {
            if (! used (i) || (i == selected) != (pass == 0)) continue;
            const auto b = processor.band (i);
            const float a = std::abs (toX (b.low) - at.x), c = std::abs (toX (b.high) - at.x);
            if (juce::jmin (a, c) >= 7) continue;
            const bool lower = a < c;
            const int other = neighbour (i, ! lower);
            Hit h { lower ? Grip::low : Grip::high, i };
            if (lower ? joined (other, i) : joined (i, other)) { h.left = lower ? other : i; h.right = lower ? i : other; }
            return h;
        }
    for (int i = 0; i < P::bands; ++i)
    {
        if (! used (i)) continue;
        const auto b = processor.band (i);
        const float a = toX (b.low), c = toX (b.high);
        if (at.x <= a || at.x >= c) continue;
        if (c - a > 76 && std::abs (at.y - buttons) < 11)
            for (const auto& [grip, x] : { std::pair { Grip::solo, -24.0f }, { Grip::mute, 0.0f }, { Grip::plus, 24.0f } })
                if (std::abs (at.x - node (i).x - x) < 11 && (grip != Grip::plus || room())) return { grip, i };
        if ((i == selected || std::abs (b.range) > 0.05) && std::abs (at.y - toY (multiband::shape (b, b.level + b.range, toHz (at.x), rate(), processor.settings().phase))) < 6) return { Grip::range, i };
        return { Grip::body, i };
    }
    double low = 0, high = 0;
    if (! gap (toHz (at.x), low, high)) return {};
    if (std::abs (at.y - buttons) < 14) return { Grip::fresh };
    std::array<double, P::bands> gain {};
    const auto s = processor.settings();
    for (size_t i = 0; i < P::bands; ++i) gain[i] = s.band[i].level * s.mix + (s.band[i].active() ? processor.moved[i].load() : 0);
    if (std::abs (at.y - toY (multiband::response (s, gain, toHz (at.x), rate()))) < 6) return { Grip::line };
    return {};
}

// Menus

static void options (juce::PopupMenu& m, Graph& g, MultibandProcessor& p, int band, P::Field f)
{
    const auto words = p.parameter (band, f).getAllValueStrings();
    for (int k = 0; k < words.size(); ++k) m.addItem (words[k], true, k == (int) p.value (band, f), [&g, f, k] { g.apply (f, (float) k); });
}

void Graph::slopes (juce::Component& under, P::Field f)
{
    if (selected < 0) return;
    juce::PopupMenu m;
    m.setLookAndFeel (&getLookAndFeel());
    options (m, *this, processor, selected, f);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (under));
}

void Graph::scales (juce::PopupMenu& m)
{
    const auto put = [this] (const char* name, int v) { return [this, name, v] { processor.show (name, v); follow(); }; };
    m.addSectionHeader ("Scale");
    for (int db : { 5, 10, 20, 35 }) m.addItem (juce::String::fromUTF8 ("\xc2\xb1") + juce::String (db) + " dB", true, reach == db, put ("reach", db));
    const int fits = processor.view ("fits", 1);
    m.addItem ("Grow while dragging", true, fits != 0, put ("fits", fits ? 0 : 1));
    m.addItem ("Show all frequencies", highest / lowest < 1090, false, [this] { zoom (20, 22000); });
    m.addSectionHeader ("Spectrum");
    const char* words[] { "Sound going in", "Sound coming out", "Sidechain input" };
    for (int k = 0; k < 3; ++k) m.addItem (words[k], true, (shows & (1 << k)) != 0, put ("shows", shows ^ (1 << k)));
    m.addItem ("Hold the highest", true, keeps, put ("keeps", keeps ? 0 : 1));
    juce::PopupMenu detail, speed, tilt;
    const auto choices = [&] (juce::PopupMenu& to, const char* name, int start, std::initializer_list<std::pair<const char*, int>> all) { for (const auto& [text, v] : all) to.addItem (text, true, processor.view (name, start) == v, put (name, v)); };
    choices (detail, "order", 12, { { "Low", 11 }, { "Medium", 12 }, { "High", 13 }, { "Highest", 14 } });
    choices (speed, "speed", 1, { { "Slow", 0 }, { "Medium", 1 }, { "Fast", 2 } });
    choices (tilt, "tilt", 45, { { "None", 0 }, { "3 dB per octave", 30 }, { "4.5 dB per octave", 45 }, { "6 dB per octave", 60 } });
    m.addSubMenu ("Detail", detail);
    m.addSubMenu ("Speed", speed);
    m.addSubMenu ("Tilt", tilt);
}

void Graph::background()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&getLookAndFeel());
    const bool any = ! inOrder().empty();
    m.addItem ("Select all bands", any, false, [this] { chooseAll(); });
    m.addItem ("Spread bands evenly", any, false, [this] { spread(); });
    m.addSeparator();
    scales (m);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
}

void Graph::menu (int i)
{
    juce::PopupMenu m, lower, upper, place, graph, own, gone;
    m.setLookAndFeel (&getLookAndFeel());
    const bool many = picked() > 1;
    options (m, *this, processor, i, P::mode);
    m.addSeparator();
    options (lower, *this, processor, i, P::lowSlope);
    options (upper, *this, processor, i, P::highSlope);
    options (place, *this, processor, i, P::place);
    m.addSubMenu ("Lower slope", lower, many || ! processor.band (i).fromBottom());
    m.addSubMenu ("Upper slope", upper, many || ! processor.band (i).toTop());
    m.addSubMenu ("Works on", place);
    auto files = shelf().findChildFiles (juce::File::findFiles, false, "*.xml");
    files.sort();
    for (const auto& f : files)
    {
        own.addItem (f.getFileNameWithoutExtension(), [this, f] { loadBand (f); });
        gone.addItem (f.getFileNameWithoutExtension(), [f] { f.moveToTrash(); });
    }
    if (! files.isEmpty()) own.addSeparator();
    own.addItem ("Save this band...", [this, i] { type (Typed::name, i); });
    if (! files.isEmpty()) own.addSubMenu ("Remove", gone);
    own.addSeparator();
    own.addItem ("Use for new bands", [this] { saveUsual(); });
    own.addItem ("New bands as delivered", usual().existsAsFile(), false, [] { usual().deleteFile(); });
    m.addSubMenu ("Band presets", own);
    m.addSeparator();
    const auto flip = [this, i] (P::Field f) { return [this, i, f] { apply (f, processor.is (i, f) ? 0.0f : 1.0f); }; };
    m.addItem ("Solo", true, processor.is (i, P::solo), flip (P::solo));
    m.addItem ("Mute", true, processor.is (i, P::mute), flip (P::mute));
    m.addItem ("Switched on", true, processor.is (i, P::on), flip (P::on));
    m.addItem ("Reset level", [this] { apply (P::level, 0); });
    if (many) m.addItem ("All listen to their whole range", [this] { listenTogether(); });
    m.addSeparator();
    m.addItem ("Split band", room(), false, [this, i] { split (i); });
    m.addItem (many ? "Remove bands" : "Remove band", [this] { removeGroup(); });
    m.addItem ("Select all bands", [this] { chooseAll(); });
    m.addItem ("Spread bands evenly", [this] { spread(); });
    m.addSeparator();
    scales (graph);
    m.addSubMenu ("Graph", graph);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
}

// Mouse

void Graph::grab (Hit h, juce::Point<float> at)
{
    release();
    held = h;
    origin = at;
    axis = 0;
    keep();
    startPer = per();
    if (h.band >= 0)
    {
        const int below = neighbour (h.band, false), above = neighbour (h.band, true);
        floor = below >= 0 ? processor.band (below).high : 20;
        ceiling = above >= 0 ? processor.band (above).low : 20000;
    }
    if (h.grip == Grip::both)
    {
        floor = processor.band (h.left).low * narrowest;
        ceiling = processor.band (h.right).high / narrowest;
    }
    share();
}

void Graph::mouseMove (const juce::MouseEvent& e)
{
    mouse = e.position;
    over = hitAt (e.position);
    const auto g = over.grip;
    using C = juce::MouseCursor;
    const bool points = g == Grip::node || g == Grip::body || g == Grip::solo || g == Grip::mute || g == Grip::plus || g == Grip::fresh || g == Grip::between || g == Grip::part;
    setMouseCursor (g == Grip::none ? C::NormalCursor : g == Grip::line ? C::CrosshairCursor : g == Grip::range ? C::UpDownResizeCursor : g == Grip::scale ? C::UpDownLeftRightResizeCursor : points ? C::PointingHandCursor : C::LeftRightResizeCursor);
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
    finish (true);
    mouse = e.position;
    later = 0;
    pressed = juce::Time::getMillisecondCounter();
    const auto h = hitAt (e.position);
    const bool twice = e.getNumberOfClicks() > 1;
    if (e.mods.isPopupMenu())
    {
        if (h.band < 0) return background();
        if (! inGroup (h.band)) choose (h.band);
        return menu (h.band);
    }
    if (h.grip == Grip::scale)
    {
        if (twice) return zoom (20, 22000);
        startLowest = lowest;
        startHighest = highest;
        return grab (h, e.position);
    }
    if (h.band < 0)
    {
        if (twice || h.grip == Grip::fresh || h.grip == Grip::line || inOrder().empty())
        {
            if (const int made = add (toHz (e.position.x)); made >= 0) grab ({ Grip::node, made }, e.position);
            return;
        }
        choose (-1, true);
        return grab ({ Grip::box }, e.position);
    }
    if (h.grip == Grip::between) { between (h.left, h.right); return; }
    if (h.grip == Grip::part) return unsnap (h.left, h.right);
    if (h.grip == Grip::plus) return split (h.band);
    if (h.grip == Grip::solo || h.grip == Grip::mute)
    {
        const auto f = h.grip == Grip::solo ? P::solo : P::mute;
        processor.undo.beginNewTransaction();
        grab (h, e.position);
        const bool on = ! processor.is (h.band, f);
        if (e.mods.isCommandDown())
            for (int i = 0; i < P::bands; ++i)
                if (i != h.band && used (i)) processor.put (i, f, 0);
        processor.put (h.band, f, on || e.mods.isCommandDown() ? 1.0f : 0.0f);
        return;
    }
    if (twice && h.grip != Grip::body && h.grip != Grip::either && h.grip != Grip::both)
        if (h.grip == Grip::node || h.grip == Grip::range || h.grip == Grip::low || h.grip == Grip::high)
            return type (h.grip == Grip::node ? Typed::level : h.grip == Grip::range ? Typed::range : h.grip == Grip::low ? Typed::low : Typed::high, h.band);
    const bool whole = h.grip == Grip::node || h.grip == Grip::body;
    if (whole && e.mods.isCommandDown()) later = 1;
    else if (whole && e.mods.isShiftDown()) later = 2;
    else if (whole && inGroup (h.band) && picked() > 1) later = 3;
    else if (h.grip != Grip::either && ! (h.grip == Grip::range && inGroup (h.band))) choose (h.band);
    processor.undo.beginNewTransaction();
    grab (h, e.position);
}

void Graph::mouseDrag (const juce::MouseEvent& e)
{
    if (held.grip == Grip::none || e.mods.isPopupMenu()) return;
    mouse = e.position;
    const auto moved = e.position - origin;
    const float fine = e.mods.isShiftDown() ? 0.2f : 1.0f;
    const int i = held.band;
    if (held.grip == Grip::scale)
    {
        const double wide = std::log (startHighest / startLowest), at = juce::jlimit (0.0, 1.0, (double) origin.x / getWidth()), hz = std::log (startLowest) + at * wide;
        const double span = juce::jlimit (std::log (2.0), std::log (1100.0), wide * std::exp (moved.y * fine / 120)), from = hz - at * span - moved.x * fine / getWidth() * span;
        return zoom (std::exp (from), std::exp (from + span));
    }
    if (held.grip == Grip::body || held.grip == Grip::box)
    {
        if (held.grip == Grip::body && moved.getDistanceFromOrigin() < 5) return;
        later = 0;
        held.grip = Grip::box;
        box = juce::Rectangle<float> (origin, e.position);
        Group inside {};
        int lead = -1;
        for (int k : inOrder())
            if (const auto b = processor.band (k); toX (b.low) < box.getRight() && toX (b.high) > box.getX()) { inside[(size_t) k] = true; if (lead < 0) lead = k; }
        if (lead >= 0 && (inside != group || selected < 0)) chooseGroup (inside[(size_t) juce::jmax (0, selected)] && selected >= 0 ? selected : lead, inside);
        else if (lead < 0 && selected >= 0) choose (-1, true);
        return share();
    }
    if (held.grip == Grip::either)
    {
        if (std::abs (moved.x) < 3) return;
        const bool left = moved.x < 0;
        const Hit next { left ? Grip::high : Grip::low, left ? held.left : held.right };
        choose (next.band);
        grab (next, origin);
        return mouseDrag (e);
    }
    const double decibels = -moved.y * fine / (getHeight() * startPer), times = toHz (moved.x * fine) / toHz (0);
    const auto first = [this] (int band, P::Field f) { return (double) start[(size_t) band][(size_t) f]; };
    const auto at = [&] (P::Field f) { return juce::jlimit (20.0, 20000.0, first (i, f) * times); };
    if (held.grip == Grip::range)
    {
        for (int k = 0; k < P::bands; ++k) if (inGroup (k) && used (k)) move (k, P::range, first (k, P::range) + decibels);
        fit (processor.value (i, P::level) + processor.value (i, P::range));
    }
    if (held.grip == Grip::low)
    {
        const double hz = at (P::low);
        move (i, P::low, toX (hz) - toX (floor) < 6 ? floor : juce::jmin (hz, first (i, P::high) / narrowest));
    }
    if (held.grip == Grip::high)
    {
        const double hz = at (P::high);
        move (i, P::high, toX (ceiling) - toX (hz) < 6 ? ceiling : juce::jmax (hz, first (i, P::low) * narrowest));
    }
    if (held.grip == Grip::both)
    {
        const double hz = juce::jlimit (floor, juce::jmax (floor, ceiling), at (held.band == held.left ? P::high : P::low));
        move (held.left, P::high, hz);
        move (held.right, P::low, hz);
    }
    if (held.grip == Grip::hearLow) move (i, P::sideLow, juce::jmin (at (P::sideLow), first (i, P::sideHigh) / narrowest));
    if (held.grip == Grip::hearHigh) move (i, P::sideHigh, juce::jmax (at (P::sideHigh), first (i, P::sideLow) * narrowest));
    if (held.grip == Grip::hearBody)
    {
        const double by = juce::jlimit (20 / first (i, P::sideLow), 20000 / first (i, P::sideHigh), times);
        move (i, P::sideLow, first (i, P::sideLow) * by);
        move (i, P::sideHigh, first (i, P::sideHigh) * by);
    }
    if (held.grip == Grip::node)
    {
        if (axis == 0 && later != 0 && moved.getDistanceFromOrigin() < 4) return;
        if (axis == 0)
        {
            if (moved.getDistanceFromOrigin() < 3) return;
            axis = std::abs (moved.x) > std::abs (moved.y) ? 1 : 2;
            if (! inGroup (i)) choose (i);
            later = 0;
        }
        if (e.mods.isCommandDown()) widen (std::pow (toHz ((std::abs (moved.x) > std::abs (moved.y) ? moved.x : -moved.y) * fine) / toHz (0), 0.5));
        else
        {
            const bool free = e.mods.isAltDown();
            shift (free || axis == 1 ? times : 1, std::abs (moved.x) > 6);
            for (int k = 0; k < P::bands; ++k) if (inGroup (k) && used (k)) move (k, P::level, first (k, P::level) + (free || axis == 2 ? decibels : 0));
            fit (processor.value (i, P::level));
        }
    }
    share();
}

void Graph::mouseUp (const juce::MouseEvent& e)
{
    release();
    const auto h = std::exchange (held, {});
    if ((h.grip == Grip::solo || h.grip == Grip::mute) && juce::Time::getMillisecondCounter() - pressed > 400)
    {
        const auto f = h.grip == Grip::solo ? P::solo : P::mute;
        for (int i = 0; i < P::bands; ++i)
            if (used (i)) processor.put (i, f, start[(size_t) i][(size_t) f]);
    }
    if (later == 1)
    {
        auto all = group;
        all[(size_t) h.band] = ! all[(size_t) h.band];
        if (all[(size_t) h.band]) chooseGroup (h.band, all);
        else if (picked() > 1) chooseGroup (h.band == selected ? (int) (std::find (all.begin(), all.end(), true) - all.begin()) : selected, all);
    }
    if (later == 2) chooseRun (h.band);
    if (later == 3) choose (h.band);
    later = 0;
    box = {};
    over = hitAt (e.position);
    share();
}

void Graph::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const auto h = hitAt (e.position);
    if (h.grip == Grip::scale)
    {
        const double at = std::log (toHz (e.position.x)), by = std::pow (2.0, -w.deltaY), a = std::log (lowest.load()), b = std::log (highest.load());
        return zoom (std::exp (at + (a - at) * by), std::exp (at + (b - at) * by));
    }
    const int i = h.band >= 0 ? h.band : selected;
    if (i < 0) return;
    if (const auto time = juce::Time::getMillisecondCounter(); time - std::exchange (wheeled, time) > 500) processor.undo.beginNewTransaction();
    const auto was = group;
    if (! inGroup (i)) { group = {}; group[(size_t) i] = true; }
    keep();
    if (e.mods.isCommandDown()) widen (std::pow (2.0, w.deltaY * 0.5));
    else
        for (int k = 0; k < P::bands; ++k)
            if (inGroup (k) && used (k)) move (k, P::range, start[(size_t) k][P::range] + w.deltaY * (e.mods.isShiftDown() ? 1.0f : 6.0f));
    release();
    group = was;
}

bool Graph::keyPressed (const juce::KeyPress& k)
{
    const auto command = juce::ModifierKeys::commandModifier;
    if (typing())
    {
        const auto c = k.getTextCharacter();
        if (k == juce::KeyPress::escapeKey) finish (false);
        else if (k == juce::KeyPress::returnKey) finish (true);
        else if (k.getKeyCode() == juce::KeyPress::tabKey && entry.what != Typed::name)
        {
            const auto [what, band, text, fresh] = entry;
            finish (true);
            type (what == Typed::level ? Typed::centre : what == Typed::centre ? Typed::range : what == Typed::low ? Typed::high : what == Typed::high ? Typed::low : Typed::level, band);
        }
        else if (k == juce::KeyPress::backspaceKey) { entry.text = entry.fresh ? juce::String() : entry.text.dropLastCharacters (1); entry.fresh = false; }
        else if (c >= 32 && c != 127 && ! k.getModifiers().isCommandDown() && entry.text.length() < 40) { entry.text = (entry.fresh ? juce::String() : entry.text) + juce::String::charToString (c); entry.fresh = false; }
        share();
        return true;
    }
    if (selected >= 0 && (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey)) { removeGroup(); return true; }
    if (k == juce::KeyPress ('a', command, 0)) { chooseAll(); return true; }
    if (k == juce::KeyPress ('z', command, 0)) return processor.undo.undo();
    if (k == juce::KeyPress ('z', command | juce::ModifierKeys::shiftModifier, 0)) return processor.undo.redo();
    return false;
}
