#include "Editor.h"

using namespace openwork::gate;

// Display

Display::Display (GateProcessor& p) : processor (p), history (p) { setTooltip ("Drag the round handle to set the threshold and the square one to set the ratio. The wheel changes the knee. Below the graph, drag the edges of the filter, or the space between them. Right-click for the scale"); }

juce::Point<float> Display::edge() const { const float t = processor.value (processor.threshold()); return { toX (t), toY (t) }; }

juce::Point<float> Display::slope() const
{
    if (processor.kind() != Kind::gate) return { -100, -100 };
    const auto s = processor.settings();
    const double fallen = juce::jmax (0.0, juce::jmin ((double) reach, s.threshold - bottom - 3));
    return { toX (s.threshold - fallen / s.ratio), toY (s.threshold - fallen) };
}

juce::Point<float> Display::grip (int which) const
{
    const auto a = lower();
    const float share = picture == 2 ? processor.value (which == 0 ? "lowshare" : "highshare") / 100 : 0.55f;
    return { juce::jlimit (a.getX() + 9, a.getRight() - 9, in.toX (a, processor.value (bound (which)))), juce::jmap (share, a.getBottom() - 26, a.getY() + 14) };
}

int Display::grabAt (juce::Point<float> p) const
{
    if (picture > 0 && p.y >= tall())
    {
        const float a = std::abs (p.x - grip (0).x), b = std::abs (p.x - grip (1).x);
        if (juce::jmin (a, b) < 12) return a < b || (juce::approximatelyEqual (a, b) && p.x < grip (0).x) ? 3 : 4;
        return p.x > grip (0).x && p.x < grip (1).x ? 5 : 0;
    }
    if (p.x > split()) return 0;
    const float a = p.getDistanceFrom (edge()), b = p.getDistanceFrom (slope());
    if (juce::jmin (a, b) > 16) return 0;
    return a <= b ? 1 : 2;
}

void Display::mouseMove (const juce::MouseEvent& e)
{
    over = grabAt (e.position);
    setMouseCursor (over == 5 ? juce::MouseCursor::DraggingHandCursor : over > 2 && picture == 2 ? juce::MouseCursor::UpDownLeftRightResizeCursor : over > 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void Display::mouseDown (const juce::MouseEvent& e)
{
    held = 0;
    if (e.mods.isPopupMenu())
    {
        juce::PopupMenu m;
        m.setLookAndFeel (&getLookAndFeel());
        Levels::scales (m, processor);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
        return;
    }
    held = grabAt (e.position);
    if (held == 0) return;
    processor.undo.beginNewTransaction();
    from = e.position;
    low = in.toX (lower(), processor.value (bound (0)));
    high = in.toX (lower(), processor.value (bound (1)));
    shares[0] = processor.value ("lowshare");
    shares[1] = processor.value ("highshare");
    gesture (true);
}

void Display::gesture (bool begins)
{
    const auto mark = [&] (const char* id) { auto* p = processor.tree.getParameter (id); if (begins) p->beginChangeGesture(); else p->endChangeGesture(); };
    if (held == 5) { mark (bound (0)); mark (bound (1)); }
    else if (held > 0) mark (named (held));
    if (picture == 2 && (held == 3 || held == 4)) mark (held == 3 ? "lowshare" : "highshare");
}

void Display::mouseDrag (const juce::MouseEvent& e)
{
    if (held > 2)
    {
        const auto a = lower();
        const auto write = [&] (int which, float x)
        {
            const auto range = processor.tree.getParameterRange (bound (which));
            processor.put (bound (which), juce::jlimit (range.start, range.end, (float) in.toHz (a, x)));
        };
        const float left = a.getX(), right = a.getRight(), gap = 14, x = e.position.x - from.x;
        if (held == 3) write (0, juce::jlimit (juce::jmin (left, low), high - gap, low + x));
        if (held == 4) write (1, juce::jlimit (low + gap, juce::jmax (right, high), high + x));
        if (held == 5)
        {
            const float d = juce::jlimit (juce::jmin (0.0f, left - low), juce::jmax (0.0f, right - high), x);
            write (0, low + d);
            write (1, high + d);
        }
        else if (picture == 2) processor.put (held == 3 ? "lowshare" : "highshare", juce::jlimit (0.0f, 100.0f, shares[held - 3] - (e.position.y - from.y) / (a.getHeight() - 40) * 100));
        return;
    }
    if (held == 1) processor.put (processor.threshold(), (float) juce::jlimit ((double) bottom.load(), 0.0, toLevel (e.position.x)));
    if (held != 2) return;
    const double t = processor.value (processor.threshold()), fallen = juce::jmin ((double) reach, t - bottom - 3);
    if (fallen > 1) processor.put ("ratio", (float) juce::jlimit (1.0, 100.0, fallen / juce::jmax (0.01, t - toLevel (e.position.x))));
}

void Display::mouseUp (const juce::MouseEvent&)
{
    gesture (false);
    held = 0;
}

void Display::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int g = grabAt (e.position);
    if (g == 3 || g == 4) return type (g - 3);
    if (g > 0 && g < 3) { auto* p = processor.tree.getParameter (named (g)); p->setValueNotifyingHost (p->getDefaultValue()); }
}

void Display::type (int which)
{
    const juce::String id = bound (which);
    auto& p = *processor.tree.getParameter (id);
    entry = std::make_unique<juce::TextEditor>();
    entry->setFont (Skin::font (14, Skin::bold));
    entry->setJustification (juce::Justification::centred);
    entry->setTitle (p.getName (40));
    entry->setText (p.getCurrentValueAsText(), false);
    addAndMakeVisible (*entry);
    entry->setBounds (juce::Rectangle<int> (92, 26).withCentre (grip (which).toInt()).constrainedWithin (getLocalBounds()));
    entry->selectAll();
    if (isShowing()) entry->grabKeyboardFocus();
    entry->setIndents (4, 6);
    const auto close = [this] { entry->setVisible (false); juce::MessageManager::callAsync ([safe = SafePointer<Display> (this)] { if (safe != nullptr) safe->entry.reset(); }); };
    entry->onReturnKey = [this, id, which, close]
    {
        auto& q = *processor.tree.getParameter (id);
        const auto text = entry->getText();
        entry->onFocusLost = nullptr;
        if (text.containsAnyOf ("0123456789"))
        {
            processor.undo.beginNewTransaction();
            q.beginChangeGesture();
            const float wanted = q.convertFrom0to1 (q.getValueForText (text)), other = processor.value (bound (1 - which));
            processor.put (id, which == 0 ? juce::jmin (wanted, other) : juce::jmax (wanted, other));
            q.endChangeGesture();
        }
        close();
    };
    entry->onEscapeKey = [this, close] { entry->onFocusLost = nullptr; close(); };
    entry->onFocusLost = [this] { if (entry != nullptr) entry->onReturnKey(); };
}

void Display::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (e.position.x >= split() || e.position.y >= tall()) return;
    if (const auto time = juce::Time::getMillisecondCounter(); time - std::exchange (wheeled, time) > 500) processor.undo.beginNewTransaction();
    processor.put ("knee", juce::jlimit (0.0f, 30.0f, processor.value ("knee") + w.deltaY * (e.mods.isShiftDown() ? 2.0f : 8.0f)));
}

void Display::advance (double passed)
{
    history.advance (passed, juce::jmax (10.0f, (float) getWidth() - past()));
    if (picture > 0)
    {
        in.advance (processor.before, passed);
        ear.advance (picture == 1 ? processor.ear : processor.after, passed);
    }
    const float now = processor.heard;
    if (now > ball) ball = now;
    else ball += (now - ball) * (float) (1 - std::exp (-passed / 0.06));
    moved += (processor.now - moved) * (float) (1 - std::exp (-passed / 0.03));
}

void Display::draw (juce::Graphics& g, juce::Rectangle<float> area, float)
{
    g.setGradientFill (juce::ColourGradient (Skin::dusk, area.getCentreX(), 0, Skin::night, area.getCentreX(), area.getBottom(), false));
    g.fillRect (area);
    const auto whole = area;
    area = area.withHeight (tall());
    history.draw (g, area.withTrimmedLeft (past()), processor.kind() == Kind::raise, Skin::glass (4), Skin::glass (3), -bottom);
    if (const float y = toY (processor.value (processor.threshold())); y < tall())
    {
        const float gaps[] { 3, 5 };
        g.setColour (Skin::glass (0).withAlpha (0.6f));
        g.drawDashedLine ({ past(), y, area.getRight(), y }, gaps, 2, 1.0f);
    }
    drawCurve (g, area.withWidth (split()));
    if (picture > 0) drawPicture (g, whole.withTrimmedTop (tall()));
}

void Display::drawPicture (juce::Graphics& g, juce::Rectangle<float> a)
{
    const juce::Graphics::ScopedSaveState keep (g);
    g.reduceClipRegion (a.toNearestInt());
    const double rate = juce::jmax (8000.0, processor.getSampleRate());
    const auto s = processor.settings();
    const bool parts = picture == 2;
    g.setColour (Skin::night);
    g.fillRect (a);
    in.grid (g, a);
    g.setColour (Skin::glass (4).withAlpha (0.3f));
    g.fillPath (in.path (a, rate, true));
    g.setColour (parts ? Skin::glass (3).withAlpha (0.35f) : Skin::glass (0).withAlpha (0.25f));
    g.fillPath (ear.path (a, rate, true));

    const auto height = [&] (double hz)
    {
        if (parts)
        {
            const double l = 1 / std::sqrt (1 + std::pow (hz / s.lowEdge, 4)), h = 1 / std::sqrt (1 + std::pow (juce::jmax (s.lowEdge, s.highEdge) / hz, 4));
            return juce::jlimit (0.0, 1.0, 1 + (s.lowShare - 1) * l + (s.highShare - 1) * h);
        }
        double down = 0;
        if (s.lowCut > 10.01) down += 10 * std::log10 (1 + std::pow (s.lowCut / hz, 16));
        if (s.highCut < 21990) down += 10 * std::log10 (1 + std::pow (hz / s.highCut, 16));
        return juce::jmax (0.0, 1 - down / 48);
    };
    const auto tint = Skin::glass (parts ? 2 : 0);
    juce::Path band;
    band.startNewSubPath (a.getX() - 2, a.getBottom() + 2);
    for (float x = a.getX() - 2; x <= a.getRight() + 3; x += 3) band.lineTo (x, juce::jmap ((float) height (in.toHz (a, x)), a.getBottom() - (parts ? 26.0f : 0.0f), a.getY() + 14));
    band.lineTo (a.getRight() + 3, a.getBottom() + 2);
    band.closeSubPath();
    const float push = parts ? juce::jlimit (0.0f, 1.0f, std::abs (moved) / juce::jmax (1.0f, (float) s.range)) : 0.0f;
    g.setGradientFill (juce::ColourGradient (tint.withAlpha (0.16f + 0.3f * push), 0, a.getY(), tint.withAlpha (0.03f), 0, a.getBottom(), false));
    g.fillPath (band);
    g.setColour (tint.withAlpha (0.9f));
    g.strokePath (band, juce::PathStrokeType (1.4f));
    for (int i = 0; i < 2; ++i)
    {
        const auto p = grip (i);
        g.setColour (tint.withAlpha (0.4f));
        g.fillRect (p.x - 0.5f, a.getY() + 8, 1.0f, a.getHeight() - 8);
        const auto shape = Skin::lozenge (p, 9);
        g.setColour (Skin::night);
        g.fillPath (shape);
        g.setColour (over == 3 + i ? Skin::ivory : tint);
        g.strokePath (shape, juce::PathStrokeType (2.2f));
    }
    g.setColour (Skin::rim);
    g.fillRect (a.getX(), a.getY(), a.getWidth(), 1.0f);
}

void Display::drawCurve (juce::Graphics& g, juce::Rectangle<float> area)
{
    const auto s = processor.settings();
    const bool clear = overlaid, gated = processor.kind() == Kind::gate;
    const float h = area.getHeight();
    if (clear) g.setColour (juce::Colour (0xff34353c).withAlpha (0.62f));
    else g.setGradientFill (juce::ColourGradient (Skin::dusk.brighter (0.05f), area.getCentreX(), area.getCentreY(), Skin::night, 0, h, true));
    g.fillRect (area);
    g.setFont (Skin::font (12));
    const int step = bottom < -50 ? 12 : bottom < -20 ? 6 : 3;
    for (int db = -step; db > (int) bottom; db -= step)
    {
        g.setColour (clear ? Skin::muted : Skin::faint);
        g.drawText (juce::String (db), juce::Rectangle<float> (8, toY (db) + 2, 34, 14), juce::Justification::left);
        g.drawText (juce::String (db), juce::Rectangle<float> (toX (db) + 4, h - 18, 34, 14), juce::Justification::left);
        g.setColour (Skin::rim.withAlpha (0.45f));
        g.fillRect (0.0f, toY (db), area.getWidth(), 1.0f);
        g.fillRect (toX (db), 0.0f, 1.0f, h);
    }
    g.setColour (Skin::rim);
    if (! clear) g.drawLine (0, h, area.getWidth(), 0, 1.2f);

    const juce::Graphics::ScopedSaveState keep (g);
    g.reduceClipRegion (area.toNearestInt());
    juce::Path line;
    const auto after = [&] (double in) { const double d = curve (s, in, gated && in >= s.threshold); return in + (gated ? std::min (0.0, d) : d); };
    for (float x = 0; x <= area.getWidth() + 1; x += 1)
    {
        const juce::Point<float> at (x, juce::jlimit (-20.0f, h + 20, toY (after (toLevel (x)))));
        if (x > 0) line.lineTo (at);
        else line.startNewSubPath (at);
    }
    if (! clear)
    {
        auto fill = line;
        fill.lineTo (area.getWidth() + 1, 0);
        fill.lineTo (0, h);
        fill.closeSubPath();
        g.setGradientFill (juce::ColourGradient (Skin::glass (2).withAlpha (0.36f), 0, h, Skin::glass (0).withAlpha (0.05f), area.getWidth(), 0, false));
        g.fillPath (fill);
    }
    if (gated && styles[(size_t) s.style].style.gap > 0)
    {
        const double low = s.threshold - styles[(size_t) s.style].style.gap;
        juce::Path stay, dashes;
        stay.startNewSubPath (toX (s.threshold), toY (s.threshold));
        stay.lineTo (toX (low), toY (low));
        stay.lineTo (toX (low), juce::jmin (h + 20, toY (after (low))));
        const float gaps[] { 4, 4 };
        juce::PathStrokeType (1.6f).createDashedStroke (dashes, stay, gaps, 2);
        g.setColour (Skin::ivory.withAlpha (0.55f));
        g.fillPath (dashes);
    }
    for (const auto& [width, alpha] : { std::pair { 11.0f, 0.05f }, { 6.0f, 0.09f }, { 2.4f, 1.0f } })
    {
        g.setColour (Skin::ivory.withAlpha (alpha));
        g.strokePath (line, juce::PathStrokeType (width, juce::PathStrokeType::curved));
    }
    if (ball > bottom)
    {
        const float level = juce::jmin (0.0f, ball);
        const juce::Point<float> at (toX (level), juce::jlimit (0.0f, h, toY (level - moved)));
        const auto light = processor.open ? Skin::glass (3) : Skin::glass (2);
        g.setGradientFill (juce::ColourGradient (light.withAlpha (0.75f), at.x, at.y, light.withAlpha (0.0f), at.x + 22, at.y, true));
        g.fillEllipse (juce::Rectangle<float> (44, 44).withCentre (at));
        g.setColour (light.brighter (0.6f));
        g.fillEllipse (juce::Rectangle<float> (9, 9).withCentre (at));
    }
    const auto k = edge(), r = slope();
    g.setColour (Skin::night);
    g.fillEllipse (juce::Rectangle<float> (18, 18).withCentre (k));
    g.fillPath (Skin::lozenge (r, 9));
    g.setColour (over == 1 ? Skin::ivory : Skin::glass (0));
    g.drawEllipse (juce::Rectangle<float> (18, 18).withCentre (k), 2.4f);
    g.setColour (over == 2 ? Skin::ivory : Skin::glass (2));
    g.strokePath (Skin::lozenge (r, 9), juce::PathStrokeType (2.2f));
    g.setColour (Skin::rim);
    g.fillRect (area.getRight() - 1, 0.0f, 1.0f, h);
}

// Editor

GateEditor::GateEditor (GateProcessor& p)
    : Frame (p, "Keeps the sound you want and closes on the rest", { "Gate", "Sidechain", "Levels", "Lows and highs" },
             { { "style", "Style", "How the gate opens and closes", 0, 0 },
               { "threshold", "Threshold", "The gate opens when the sound gets louder than this", 0, 0 }, { "ratio", "Ratio", "How fast the sound falls away below the threshold", 2, 0 }, { "range", "Range", "The most the volume may change. Lower it to leave some of the background", 2, 0 },
               { "upthreshold", "Threshold", "Sound above this is turned up", 0, 9 }, { "upratio", "Ratio", "How much louder the sound gets above the threshold", 2, 9 }, { "uprange", "Range", "The most it may be turned up", 2, 9 },
               { "knee", "Knee", "How gently the change begins at the threshold", 0, 0 }, { "attack", "Attack", "Time to open", 4, 0 }, { "hold", "Hold", "Keeps the gate open longer before it closes", 4, 0 }, { "release", "Release", "Time to close", 4, 0 },
               { "look", "Lookahead", "How long before the sound it opens. Works when Look ahead is on", 5, 0 }, { "ahead", "Look ahead", "Lets the gate open before the sound arrives. Adds 10 ms of delay, which the host makes up for", 5, 0 },
               { "removed", "Removed", "Hear only what is taken away", 2, 0 },
               { "target", "Works on", "Which part of the stereo sound is gated, and listened to. Mid and sides apart gates both, each with its own trigger", 0, 1 }, { "external", "Sidechain input", "Listen to the sidechain input instead of this track", 3, 1, Item::left },
               { "side", "Level", "Turns up what the gate listens to", 0, 1 }, { "side2", "Second level", "Turns up what the right side, or the sides, listen to", 0, 1 }, { "hears1", "Left hears", "What the left side, or the middle, reacts to. In the middle of the knob it is the louder of both sides, all the way left only itself, all the way right only the other one. Hold Alt to turn both knobs apart", 5, 1 }, { "hears2", "Right hears", "What the right side, or the sides, react to. In the middle of the knob it is the louder of both, all the way right only itself, all the way left only the other one. Hold Alt to turn both knobs apart", 5, 1 }, { "notes", "Notes open it", "A MIDI note holds the gate open, as if a very loud sound came in", 4, 1 }, { "lowcut", "Low cut", "The gate ignores what is below. The sound itself is not filtered", 3, 1 }, { "highcut", "High cut", "The gate ignores what is above. The sound itself is not filtered", 3, 1 },
               { "listen", "Hear sidechain", "Hear what the gate listens to", 3, 1 },
               { "over", "Oversampling", "Runs at a higher rate, for very fast attacks. Adds 3 or 4 samples of delay and uses more of the processor", 4, 2 },
               { "input", "Input", "Level coming in, before the threshold", 3, 2 }, { "inputbalance", "Input balance", "Turns down the left or right side on the way in", 3, 2 },
               { "wet", "Gated", "Level of the gated sound", 0, 2 }, { "wetbalance", "Gated balance", "Turns down the left or right side of the gated sound", 0, 2 },
               { "dry", "Dry", "Adds the sound from before the gate. All the way down it is off", 5, 2 }, { "drybalance", "Dry balance", "Turns down the left or right side of the dry sound", 5, 2 },
               { "output", "Output", "Level going out", 3, 2 }, { "outputbalance", "Output balance", "Turns down the left or right side on the way out", 3, 2 },
               { "lowedge", "Lows below", "Where the lows end", 3, 3 }, { "lowshare", "Lows gated", "How much of the change the lows get. At 0 % they always pass", 2, 3 }, { "highshare", "Highs gated", "How much of the change the highs get. At 0 % they always pass, so the air of the room stays", 2, 3 }, { "highedge", "Highs above", "Where the highs begin", 3, 3 } }),
      display (p), suggest (p, skin), picker (p, skin)
{
    add (display);
    addAndMakeVisible (suggest.door);
    addChildComponent (suggest);
    suggest.changed = [this] { if (suggest.open()) picker.turn (false); follow(); };
    addAndMakeVisible (picker.door);
    addChildComponent (picker);
    picker.changed = [this] { if (picker.open()) suggest.turn (false); follow(); };
    overlay.setTooltip ("Show the curve on top of the moving display, which then fills the whole width");
    overlay.setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
    overlay.onClick = [this] { base.show ("overlay", base.view ("overlay", 0) == 0); follow(); };
    addAndMakeVisible (overlay);
    for (const auto& [own, other] : { std::pair { "hears1", "hears2" }, { "hears2", "hears1" } })
        if (auto* knob = dynamic_cast<juce::Slider*> (&control (own)))
        {
            knob->setDoubleClickReturnValue (true, knob->getDoubleClickReturnValue(), {});
            knob->onValueChange = [this, knob, id = juce::String (other)] { if (knob->getThumbBeingDragged() >= 0 && juce::ModifierKeys::currentModifiers.isAltDown()) base.put (id, -(float) knob->getValue()); };
        }
    showsAll = true;
    slim = { 1040, 340 };
    briefly ({ "listen" });
    trade ("input", "output");
    begin (1120, 680);
}

void GateEditor::place (juce::Rectangle<int> area)
{
    display.setBounds (area);
    strip.removeFromRight (6);
    overlay.setBounds (strip.removeFromRight (84));
    strip.removeFromRight (6);
    suggest.door.setBounds (strip.removeFromRight (76));
    suggest.setBounds (area);
    strip.removeFromRight (6);
    picker.door.setBounds (strip.removeFromRight (88));
    picker.setBounds (area);
}

void GateEditor::follow()
{
    display.follow();
    overlay.setToggleState (base.view ("overlay", 0) != 0, juce::dontSendNotification);
    const int target = base.pick ("target");
    const bool both = target == 0 || target == 3, first = base.view ("page", 0) == 0, up = static_cast<GateProcessor&> (base).raises();
    for (const char* id : { "side2", "hears1", "hears2" }) enable (id, both && ! alone());
    if (std::exchange (told, target != 0 ? 1 : 0) != (target != 0 ? 1 : 0))
        for (const auto& [id, where] : { std::pair { "inputbalance", "on the way in" }, { "wetbalance", "of the gated sound" }, { "drybalance", "of the dry sound" }, { "outputbalance", "on the way out" } })
            static_cast<juce::Slider&> (control (id)).setTooltip ((target == 0 ? juce::String ("Turns down the left or right side ") : juce::String ("Turns down the middle or the sides ")) + where);
    enable ("look", base.on ("ahead"));
    for (const char* id : { "inputbalance", "wetbalance", "drybalance", "outputbalance" }) enable (id, ! alone());
    for (const auto& [usual, raised] : { std::pair { "threshold", "upthreshold" }, { "ratio", "upratio" }, { "range", "uprange" } })
    {
        set (raised, control (usual).getBounds().withTop (control (usual).getY() - 18));
        show (usual, first && ! up);
        show (raised, first && up);
    }
    if (compact()) { suggest.turn (false); picker.turn (false); }
    suggest.door.setVisible (! compact());
    picker.door.setVisible (! compact());
    display.setVisible (! compact() && ! suggest.open() && ! picker.open());
    overlay.setVisible (! compact());
    span.setVisible (! compact());
}

void GateEditor::moved (double) { suggest.advance(); picker.advance(); for (const char* id : { "threshold", "upthreshold" }) ring (id, static_cast<GateProcessor&> (base).heard); }

juce::String GateEditor::note() { return styles[(size_t) base.pick ("style")].purpose; }
