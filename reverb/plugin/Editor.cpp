#include "Editor.h"

using namespace openwork;
using juce::Colour;

static constexpr double quickest = 0.15, slowest = 32;

static std::vector<Preset> factory() { return { { "Large Hall", {} } }; }

// Graph

Curves::Curves (ReverbProcessor& p) : processor (p)
{
    setWantsKeyboardFocus (true);
    setTitle ("Decay and tone graph");
    for (int i = 0; i < P::bands && selected < 0; ++i)
        if (p.value (0, i, P::on) > 0.5f) selected = i;
}

void Curves::follow()
{
    const int now = processor.view ("graph", 0);
    tail = processor.view ("tail", 1) != 0;
    if (now != mode) { mode = now; selected = -1; hovered = -1; }
    if (selected >= 0 && processor.value (mode, selected, P::on) < 0.5f) selected = -1;
    if (selected < 0)
        for (int i = P::bands; --i >= 0;)
            if (processor.value (mode, i, P::on) > 0.5f) selected = i;
}

Curves::Scene Curves::scene() const
{
    Scene s;
    const auto settings = processor.settings();
    s.decay.set (settings, rate());
    for (size_t g = 0; g < 2; ++g)
        for (size_t i = 0; i < P::bands; ++i)
        {
            const auto& b = g == 0 ? settings.times[i] : settings.tones[i];
            s.on[g * P::bands + i] = b.on;
            if (b.on) s.one[g * P::bands + i] = eq::prototype (b.shape, b.order, b.frequency, b.gain, b.q, rate());
        }
    return s;
}

double Curves::level (const eq::Design& d, double hz, double rate) { return 10 * std::log10 (eq::analoguePower (d, 2 * std::numbers::pi * hz / rate) + 1e-20); }

double Curves::total (const Scene& s, int g, double hz, int without) const
{
    if (g == 0 && without < 0) return 20 * std::log10 (s.decay.seconds (hz));
    double sum = 0;
    for (int i = 0; i < P::bands; ++i)
        if (i != without && s.on[(size_t) (g * P::bands + i)]) sum += level (s.one[(size_t) (g * P::bands + i)], hz, rate());
    return sum + base (s, g, hz);
}

double Curves::base (const Scene& s, int g, double hz) const
{
    if (g == 1) return 0;
    double sum = 20 * std::log10 (s.decay.seconds (hz));
    for (int i = 0; i < P::bands; ++i)
        if (s.on[(size_t) i]) sum -= level (s.one[(size_t) i], hz, rate());
    return sum;
}

float Curves::toY (int g, double db) const
{
    const float h = (float) getHeight() - 26;
    if (g == 1) return h * (float) (0.5 - db / 48);
    return (float) juce::jmap (db, 20 * std::log10 (quickest), 20 * std::log10 (slowest), (double) h, 8.0);
}

double Curves::toLevel (int g, float y) const
{
    const float h = (float) getHeight() - 26;
    if (g == 1) return (0.5 - y / h) * 48;
    return juce::jmap ((double) y, (double) h, 8.0, 20 * std::log10 (quickest), 20 * std::log10 (slowest));
}

juce::Point<float> Curves::handle (int i) const
{
    const auto s = scene();
    const double hz = processor.value (mode, i, P::frequency);
    return { toX (hz), juce::jlimit (12.0f, (float) getHeight() - 34, toY (mode, total (s, mode, hz))) };
}

int Curves::bandAt (juce::Point<float> at) const
{
    int best = -1;
    float least = 18;
    for (int i = 0; i < P::bands; ++i)
    {
        if (processor.value (mode, i, P::on) < 0.5f) continue;
        if (const float d = handle (i).getDistanceFrom (at) - (i == selected ? 1.0f : 0.0f); d < least) { least = d; best = i; }
    }
    return best;
}

int Curves::add (juce::Point<float> at)
{
    for (int i = 0; i < P::bands; ++i)
    {
        if (processor.value (mode, i, P::on) > 0.5f) continue;
        const double hz = juce::jlimit (20.0, 20000.0, toHz (at.x)), over = toLevel (mode, at.y) - total (scene(), mode, hz);
        const int shape = hz < 90 ? 1 : hz > 7000 ? 2 : 0;
        const double gain = shape == 0 ? over : 2 * over;
        processor.undo.beginNewTransaction();
        processor.put (mode, i, P::shape, (float) shape);
        processor.put (mode, i, P::frequency, (float) hz);
        processor.put (mode, i, P::q, 0.71f);
        processor.put (mode, i, P::amount, mode == 0 ? (float) juce::jlimit (12.5, 400.0, 100 * std::pow (10, gain / 20)) : (float) juce::jlimit (-30.0, 30.0, gain));
        processor.put (mode, i, P::on, 1);
        selected = i;
        return i;
    }
    return -1;
}

void Curves::remove (int i)
{
    if (i < 0) return;
    processor.undo.beginNewTransaction();
    processor.put (mode, i, P::on, 0);
    follow();
}

void Curves::shapes (int i, juce::Component& under)
{
    if (i < 0) return;
    juce::PopupMenu m;
    m.setLookAndFeel (&getLookAndFeel());
    const int g = mode;
    const auto names = processor.tree.getParameter (P::id (g, i, P::shape))->getAllValueStrings();
    for (int k = 0; k < names.size(); ++k)
        m.addItem (names[k], true, k == (int) processor.value (g, i, P::shape), [this, g, i, k] { processor.undo.beginNewTransaction(); processor.put (g, i, P::shape, (float) k); });
    if (&under == this)
    {
        m.addSeparator();
        m.addItem ("Remove point", [this, i] { remove (i); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (under).withMousePosition());
    }
    else m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (under));
}

void Curves::mouseMove (const juce::MouseEvent& e)
{
    hovered = bandAt (e.position);
    setMouseCursor (hovered >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void Curves::mouseDown (const juce::MouseEvent& e)
{
    held = bandAt (e.position);
    if (held < 0) return;
    selected = held;
    if (e.mods.isPopupMenu()) { const int i = held; held = -1; shapes (i, *this); return; }
    grip = handle (held) - e.position;
    processor.undo.beginNewTransaction();
    for (auto f : { P::frequency, P::amount }) processor.tree.getParameter (P::id (mode, held, f))->beginChangeGesture();
}

void Curves::mouseDrag (const juce::MouseEvent& e)
{
    if (held < 0) return;
    const auto at = e.position + grip;
    const double hz = juce::jlimit (20.0, 20000.0, toHz (at.x));
    processor.put (mode, held, P::frequency, (float) hz);
    const auto shape = processor.band (mode, held).shape;
    if (! eq::hasGain (shape)) return;
    const double over = toLevel (mode, at.y) - total (scene(), mode, hz, held), gain = shape == eq::Shape::bell ? over : 2 * over;
    processor.put (mode, held, P::amount, mode == 0 ? (float) juce::jlimit (12.5, 400.0, 100 * std::pow (10, gain / 20)) : (float) juce::jlimit (-30.0, 30.0, gain));
}

void Curves::mouseUp (const juce::MouseEvent&)
{
    if (held >= 0)
        for (auto f : { P::frequency, P::amount }) processor.tree.getParameter (P::id (mode, held, f))->endChangeGesture();
    held = -1;
}

void Curves::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (const int i = bandAt (e.position); i < 0) add (e.position);
    else { processor.undo.beginNewTransaction(); processor.put (mode, i, P::amount, mode == 0 ? 100.0f : 0.0f); }
}

void Curves::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int i = bandAt (e.position) >= 0 ? bandAt (e.position) : selected.load();
    if (i < 0) return;
    selected = i;
    processor.put (mode, i, P::q, juce::jlimit (0.1f, mode == 0 ? 2.0f : 18.0f, processor.value (mode, i, P::q) * std::pow (2.0f, w.deltaY * (e.mods.isShiftDown() ? 0.3f : 1.5f))));
}

bool Curves::keyPressed (const juce::KeyPress& k)
{
    if (k != juce::KeyPress::deleteKey && k != juce::KeyPress::backspaceKey) return false;
    remove (selected);
    return true;
}

// Drawing

void Curves::advance (double passed)
{
    analyser.advance (processor.tail, passed);
    since += passed;
    if (since < 0.16) return;
    since = 0;
    layers.insert (layers.begin(), analyser.path (area().withTrimmedBottom (20).withTrimmedTop (30), rate(), false, -96, -6));
    if (layers.size() > 10) layers.pop_back();
}

void Curves::grid (juce::Graphics& g, juce::Rectangle<float> a, int graph) const
{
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
        const float y = toY (graph, db);
        g.setColour (Skin::rim.withAlpha (0.3f));
        g.fillRect (0.0f, y, a.getWidth(), 1.0f);
        g.setColour (Skin::muted);
        g.drawText (text, juce::Rectangle<float> (a.getRight() - 64, y - 16, 54, 14), juce::Justification::right);
    };
    if (graph == 0)
        for (double t : { 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0 }) line (20 * std::log10 (t), juce::String (t, t < 0.5 ? 2 : t < 1 ? 1 : 0) + " s");
    else
        for (int db : { -18, -12, -6, 0, 6, 12, 18 }) line (db, (db > 0 ? "+" : "") + juce::String (db) + " dB");
}

void Curves::draw (juce::Graphics& g, juce::Rectangle<float> a, float)
{
    g.setGradientFill (juce::ColourGradient (Colour (0xff1b1d2d), a.getCentreX(), a.getCentreY(), Skin::night, a.getCentreX() + a.getWidth() * 0.52f, a.getCentreY(), true));
    g.fillRect (a);
    const int now = mode, other = 1 - now, picked = selected, over = hovered;
    grid (g, a, now);
    if (tail)
        for (size_t k = 0; k < layers.size(); ++k)
        {
            const auto tint = Skin::glass (k < 3 ? 6 : k < 7 ? 1 : 4);
            const float fade = 1 - (float) k / 11;
            if (layers[k].isEmpty()) continue;
            auto fill = layers[k];
            fill.lineTo (a.getRight() + 4, a.getBottom());
            fill.lineTo (a.getX(), a.getBottom());
            fill.closeSubPath();
            g.setColour (tint.withAlpha (0.05f * fade));
            g.fillPath (fill);
            g.setColour (tint.withAlpha (0.42f * fade));
            g.strokePath (layers[k], juce::PathStrokeType (1.1f));
        }
    const auto s = scene();
    const auto curve = [&] (int graph)
    {
        juce::Path p;
        for (float x = a.getX(); x <= a.getRight() + 3; x += 3)
        {
            const float y = juce::jlimit (-30.0f, a.getBottom() + 30, toY (graph, total (s, graph, toHz (x))));
            if (x == a.getX()) p.startNewSubPath (x, y);
            else p.lineTo (x, y);
        }
        return p;
    };
    const Colour own[] { Skin::glass (0), Skin::glass (1) };
    {
        juce::Path dashes;
        const float gaps[] { 5, 5 };
        const auto line = curve (other);
        juce::PathStrokeType (1.6f).createDashedStroke (dashes, line, gaps, 2);
        g.setColour (own[other].withAlpha (0.6f));
        g.fillPath (dashes);
        g.setFont (Skin::font (12.5f));
        g.setColour (own[other]);
        g.drawText (other == 0 ? "Decay" : "Tone", juce::Rectangle<float> (12, juce::jlimit (4.0f, a.getBottom() - 44, toY (other, total (s, other, toHz (30)))) - 18, 60, 14), juce::Justification::left);
    }
    for (int i = 0; i < P::bands; ++i)
    {
        if (! s.on[(size_t) (now * P::bands + i)]) continue;
        juce::Path fill;
        for (float x = a.getX(); x <= a.getRight() + 4; x += 4)
        {
            const double hz = toHz (x), under = base (s, now, hz);
            const float y = juce::jlimit (-30.0f, a.getBottom() + 30, toY (now, under + level (s.one[(size_t) (now * P::bands + i)], hz, rate())));
            if (x == a.getX()) fill.startNewSubPath (x, y);
            else fill.lineTo (x, y);
        }
        for (float x = a.getRight() + 4; x >= a.getX(); x -= 4) fill.lineTo (x, toY (now, base (s, now, toHz (x))));
        fill.closeSubPath();
        g.setColour (Skin::glass (i).withAlpha (i == picked ? 0.25f : 0.11f));
        g.fillPath (fill);
    }
    const auto line = curve (now);
    for (const auto& [width, alpha] : { std::pair { 11.0f, 0.05f }, { 6.0f, 0.08f }, { 2.4f, 1.0f } })
    {
        g.setColour (Skin::ivory.withAlpha (alpha));
        g.strokePath (line, juce::PathStrokeType (width, juce::PathStrokeType::curved));
    }
    bool any = false;
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < P::bands; ++i)
        {
            if (! s.on[(size_t) (now * P::bands + i)] || (i == picked) != (pass == 1)) continue;
            any = true;
            const double hz = processor.value (now, i, P::frequency);
            const juce::Point<float> at (toX (hz), juce::jlimit (12.0f, a.getBottom() - 34, toY (now, total (s, now, hz))));
            const auto tint = Skin::glass (i);
            const float r = i == picked ? 14.0f : i == over ? 12.5f : 11.0f;
            if (i == picked)
            {
                g.setGradientFill (juce::ColourGradient (tint.withAlpha (0.55f), at.x, at.y, tint.withAlpha (0.0f), at.x + 34, at.y, true));
                g.fillEllipse (juce::Rectangle<float> (68, 68).withCentre (at));
            }
            g.setColour (tint);
            g.fillPath (Skin::lozenge (at, r));
            if (i == picked || i == over) { g.setColour (Skin::ivory); g.strokePath (Skin::lozenge (at, r), juce::PathStrokeType (1.8f)); }
            g.setColour (Skin::night);
            g.setFont (Skin::font (12.5f, Skin::bold));
            g.drawText (juce::String (i + 1), juce::Rectangle<float> (20, 16).withCentre (at), juce::Justification::centred);
        }
    if (! any)
    {
        g.setColour (Skin::muted);
        g.setFont (Skin::font (14));
        g.drawText (now == 0 ? "Double-click to add a point and shape the decay at each frequency" : "Double-click to add a point and shape the tone of the reverb", juce::Rectangle<float> (a.getWidth(), 20).withY (14), juce::Justification::centred);
    }
}

// Point values

void Value::mouseDown (const juce::MouseEvent& e)
{
    if (id.isEmpty() || ! isEnabled() || e.getNumberOfClicks() > 1) return;
    from = base.tree.getParameter (id)->getValue();
    base.undo.beginNewTransaction();
    base.tree.getParameter (id)->beginChangeGesture();
    dragging = true;
}

void Value::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging) base.tree.getParameter (id)->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, from - (float) e.getDistanceFromDragStartY() / (e.mods.isShiftDown() ? 1500.0f : 300.0f)));
}

void Value::mouseUp (const juce::MouseEvent&)
{
    if (dragging) base.tree.getParameter (id)->endChangeGesture();
    dragging = false;
}

void Value::textWasEdited()
{
    if (id.isEmpty() || ! getText().containsAnyOf ("0123456789")) return;
    auto* p = base.tree.getParameter (id);
    base.undo.beginNewTransaction();
    p->setValueNotifyingHost (p->getValueForText (getText()));
}

// Meter

void Slim::feed (Base& b, double passed)
{
    for (size_t c = 0; c < 2; ++c) level[c] = juce::jmax (juce::Decibels::gainToDecibels (b.peak (2 + (int) c), -80.0f), level[c] - (float) (40 * passed));
    repaint();
}

void Slim::paint (juce::Graphics& g)
{
    const auto a = getLocalBounds().toFloat();
    for (size_t c = 0; c < 2; ++c)
    {
        const auto bar = juce::Rectangle<float> (a.getX() + (float) c * 10, a.getY(), 7, a.getHeight());
        g.setColour (Skin::raised);
        g.fillRoundedRectangle (bar, 3);
        juce::ColourGradient light (Skin::glass (2), 0, bar.getY(), Skin::glass (6), 0, bar.getBottom(), false);
        light.addColour (0.12, Skin::glass (0));
        light.addColour (0.35, Skin::glass (3));
        g.setGradientFill (light);
        g.fillRoundedRectangle (bar.withTop (juce::jmap (juce::jlimit (-60.0f, 0.0f, level[c]), -60.0f, 0.0f, bar.getBottom(), bar.getY())), 3);
    }
}

// Editor

ReverbEditor::ReverbEditor (ReverbProcessor& p)
    : Frame (p, "A dense, smooth reverb whose decay you can draw", factory(), { "Reverb", "Levels" },
             { { "decay", "Decay", "How long the reverb lasts. The curve in the graph shows it for every frequency", 0, 0 },
               { "distance", "Distance", "Close: more of the first reflections. Far: the sound builds up slowly and sits further back", 2, 0 }, { "predelay", "Predelay", "Time before the reverb starts", 2, 0 }, { "sync", "Sync to tempo", "Set the predelay as a note length at the tempo of the song", 2, 0 }, { "beat", "Predelay note", "Predelay as a note length", 2, 0 },
               { "brightness", "Brightness", "Brighter and longer at the top, or darker", 1, 0 }, { "body", "Body", "Up: quiet parts of the reverb are lifted and warmed. Down: they fall away", 5, 0 }, { "movement", "Movement", "Slow changes inside the reverb that keep the tail alive. At zero it stands still", 4, 0 }, { "width", "Width", "0 % is mono. At 100 % each side only answers its own side", 6, 0 },
               { "freeze", "Freeze", "Hold the tail for as long as this is on. New sound is kept out", 6, 0 },
               { "ducking", "Ducking", "Turns the reverb down while the sound plays, so it opens up in the gaps", 3, 0 }, { "gate", "Auto gate", "Cuts the reverb off a set time after the sound stops", 3, 0 }, { "mix", "Mix", "Balance of the original sound and the reverb", 7, 0 },
               { "hold", "Gate time", "How long the reverb rings after the sound stops, before the gate cuts it off", 3, 1 }, { "gatesync", "Gate to tempo", "Set the gate time as a note length at the tempo of the song", 3, 1 }, { "gatebeat", "Gate note", "Gate time as a note length", 3, 1 },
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
    for (auto* t : { &tail, &clean, &levelPage, &lock }) t->setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
    decay.setTooltip ("Draw how long the reverb lasts at each frequency");
    tone.setTooltip ("Draw the tone of the reverb. The loudness is kept the same");
    tail.setTooltip ("Show the reverb as it fades, newest in front");
    levelPage.setTooltip ("Levels and gate time");
    lock.setTooltip ("Keep Mix as it is when another preset is loaded");
    decay.onClick = [this] { base.show ("graph", 0); follow(); };
    tone.onClick = [this] { base.show ("graph", 1); follow(); };
    tail.onClick = [this] { base.show ("tail", 1 - base.view ("tail", 1)); follow(); };
    remove.onClick = [this] { curves.remove (curves.chosen()); };
    shape.onClick = [this] { curves.shapes (curves.chosen(), shape); };
    slope.onClick = [this]
    {
        const int i = curves.chosen();
        if (i < 0) return;
        const auto id = ReverbProcessor::id (1, i, ReverbProcessor::slope);
        const auto options = base.tree.getParameter (id)->getAllValueStrings();
        juce::PopupMenu m;
        m.setLookAndFeel (&skin);
        for (int k = 0; k < options.size(); ++k) m.addItem (options[k], true, k == base.pick (id), [this, id, k] { base.undo.beginNewTransaction(); base.put (id, (float) k); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (slope));
    };
    levelPage.onClick = [this] { turnTo (1 - base.view ("page", 0)); };
    lock.onClick = [this] { base.show ("lockmix", 1 - base.view ("lockmix", 0)); follow(); };
    clean.setToggleState (true, juce::dontSendNotification);
    for (auto* t : { &vintage, &plate }) { t->setEnabled (false); t->setTooltip ("Not built yet"); }
    const char* words[] { "", "Frequency", "Decay", "Q" };
    for (size_t i = 0; i < names.size(); ++i)
    {
        names[i].setText (words[i], juce::dontSendNotification);
        names[i].setFont (Skin::font (13.5f));
        names[i].setColour (juce::Label::textColourId, Skin::muted);
        names[i].setMinimumHorizontalScale (1);
        addAndMakeVisible (names[i]);
    }
    for (auto* c : std::initializer_list<juce::Component*> { &decay, &tone, &remove, &tail, &shape, &slope, &clean, &vintage, &plate, &levelPage, &lock, &hertz, &amount, &q, &slim }) addAndMakeVisible (*c);
    begin (1180, 740, 1120, 600);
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
    slope.setBounds (juce::Rectangle<int> (fourth).withWidth (100));
    tail.setBounds (row.removeFromRight (92));
    row.removeFromRight (8);
    remove.setBounds (row.removeFromRight (112));

    const int top = dock.getY() + 14;
    int x = 18;
    for (auto* t : { &clean, &vintage, &plate }) { t->setBounds (x, top + 6 + 39 * (int) (t == &clean ? 0 : t == &vintage ? 1 : 2), 170, 32); }
    notes.setBounds (x - 4, top + 126, 182, 44);
    const float room = (float) (getWidth() - 1180);
    const auto spread = [room] (int at, float share) { return at + juce::roundToInt (room * share); };
    dividers.clear();
    const auto divide = [&] (int at) { dividers.push_back (at); };
    const auto knob = [&] (const char* id, int at) { set (id, { at, top, 80, 116 }); };
    set ("decay", { spread (206, 0.1f), top - 4, 136, 178 });
    divide (spread (354, 0.2f));
    const int near = spread (366, 0.25f), sound = spread (538, 0.45f), duck = spread (886, 0.75f), blend = spread (1026, 0.9f);
    knob ("distance", near);
    knob ("predelay", near + 78);
    set ("beat", { near + 80, top + 42, 76, 34 });
    set ("sync", { near + 12, top + 134, 136, 32 });
    divide (spread (530, 0.4f));
    const int step = 84 + juce::roundToInt (room * 0.03f);
    int k = 0;
    for (const char* id : { "brightness", "body", "movement", "width" }) knob (id, sound + step * k++);
    control ("freeze").setBounds (sound + step * 2 - 108, top + 134, 100, 32);
    levelPage.setBounds (sound + step * 2 + 4, top + 134, 100, 32);
    divide (spread (878, 0.68f));
    knob ("ducking", duck + 24);
    set ("gate", { duck + 10, top + 134, 108, 32 });
    divide (spread (1018, 0.85f));
    knob ("mix", blend + 4);
    lock.setBounds (blend - 2, top + 134, 92, 32);
    slim.setBounds (getWidth() - 36, top + 6, 17, 160);

    knob ("hold", near + 10);
    set ("gatebeat", { near + 12, top + 42, 76, 34 });
    set ("gatesync", { near, top + 134, 136, 32 });
    knob ("level", sound + step / 2);
    knob ("output", sound + step / 2 + step * 2);
    return true;
}

void ReverbEditor::follow()
{
    using P = ReverbProcessor;
    curves.follow();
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
    if (any)
    {
        const auto text = [&] (P::Field f) { return base.tree.getParameter (P::id (g, i, f))->getCurrentValueAsText(); };
        names[0].setText ("Point " + juce::String (i + 1), juce::dontSendNotification);
        names[0].setColour (juce::Label::textColourId, Skin::glass (i));
        names[2].setText (g == 0 ? "Decay" : "Gain", juce::dontSendNotification);
        shape.setButtonText (text (P::shape));
        if (g == 1) slope.setButtonText (text (P::slope));
        reverb::Shape made;
        made.set (processor.settings(), base.getSampleRate() > 0 ? base.getSampleRate() : 48000);
        const auto put = [] (Value& v, const juce::String& id, const juce::String& t) { v.bind (id); if (! v.isBeingEdited()) v.setText (t, juce::dontSendNotification); };
        put (hertz, P::id (g, i, P::frequency), text (P::frequency));
        put (amount, P::id (g, i, P::amount), text (P::amount) + (g == 0 ? juce::String::fromUTF8 (" \xc2\xb7 ") + juce::String (made.seconds (processor.value (g, i, P::frequency)), 2) + " s" : juce::String()));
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
