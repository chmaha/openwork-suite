#include "Editor.h"

using namespace openwork::gate;

// Display

Display::Display (GateProcessor& p) : processor (p), history (p) { setTooltip ("Drag the round handle to set the threshold and the square one to set the ratio. The wheel changes the knee. Right-click for the scale"); }

juce::Point<float> Display::edge() const { const float t = processor.value ("threshold"); return { toX (t), toY (t) }; }

juce::Point<float> Display::slope() const
{
    if (processor.kind() != Kind::gate) return { -100, -100 };
    const auto s = processor.settings();
    const double fallen = juce::jmax (0.0, juce::jmin ((double) reach, s.threshold - bottom - 3));
    return { toX (s.threshold - fallen / s.ratio), toY (s.threshold - fallen) };
}

int Display::grabAt (juce::Point<float> p) const
{
    if (p.x > split()) return 0;
    const float a = p.getDistanceFrom (edge()), b = p.getDistanceFrom (slope());
    if (juce::jmin (a, b) > 16) return 0;
    return a <= b ? 1 : 2;
}

void Display::mouseMove (const juce::MouseEvent& e)
{
    over = grabAt (e.position);
    setMouseCursor (over > 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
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
    processor.tree.getParameter (held == 1 ? "threshold" : processor.ratio())->beginChangeGesture();
}

void Display::mouseDrag (const juce::MouseEvent& e)
{
    if (held == 1) processor.put ("threshold", (float) juce::jlimit ((double) bottom.load(), 0.0, toLevel (e.position.x)));
    if (held != 2) return;
    const double t = processor.value ("threshold"), fallen = juce::jmin ((double) reach, t - bottom - 3);
    if (fallen > 1) processor.put ("ratio", (float) juce::jlimit (1.0, 100.0, fallen / juce::jmax (0.01, t - toLevel (e.position.x))));
}

void Display::mouseUp (const juce::MouseEvent&)
{
    if (held > 0) processor.tree.getParameter (held == 1 ? "threshold" : processor.ratio())->endChangeGesture();
    held = 0;
}

void Display::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (const int g = grabAt (e.position); g > 0) { auto* p = processor.tree.getParameter (g == 1 ? "threshold" : processor.ratio()); p->setValueNotifyingHost (p->getDefaultValue()); }
}

void Display::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (e.position.x >= split()) return;
    if (const auto time = juce::Time::getMillisecondCounter(); time - std::exchange (wheeled, time) > 500) processor.undo.beginNewTransaction();
    processor.put ("knee", juce::jlimit (0.0f, 30.0f, processor.value ("knee") + w.deltaY * (e.mods.isShiftDown() ? 2.0f : 8.0f)));
}

void Display::advance (double passed)
{
    history.advance (passed, juce::jmax (10.0f, (float) getWidth() - past()));
    const float in = processor.heard;
    if (in > ball) ball = in;
    else ball += (in - ball) * (float) (1 - std::exp (-passed / 0.06));
    moved += (processor.now - moved) * (float) (1 - std::exp (-passed / 0.03));
}

void Display::draw (juce::Graphics& g, juce::Rectangle<float> area, float)
{
    g.setGradientFill (juce::ColourGradient (Skin::dusk, area.getCentreX(), 0, Skin::night, area.getCentreX(), area.getBottom(), false));
    g.fillRect (area);
    history.draw (g, area.withTrimmedLeft (past()), processor.kind() == Kind::raise, Skin::glass (4), Skin::glass (3), -bottom);
    if (const float y = toY (processor.value ("threshold")); y < (float) getHeight())
    {
        const float gaps[] { 3, 5 };
        g.setColour (Skin::glass (0).withAlpha (0.6f));
        g.drawDashedLine ({ past(), y, area.getRight(), y }, gaps, 2, 1.0f);
    }
    drawCurve (g, area.withWidth (split()));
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
    : Frame (p, "Keeps the sound you want and closes on the rest", { "Gate", "Sidechain", "Levels" },
             { { "style", "Style", "How the gate opens and closes", 0, 0 },
               { "threshold", "Threshold", "The gate opens when the sound gets louder than this", 0, 0 }, { "ratio", "Ratio", "How fast the sound falls away below the threshold", 2, 0 }, { "range", "Range", "The most the volume may change. Lower it to leave some of the background", 2, 0 },
               { "upratio", "Ratio", "How much louder the sound gets above the threshold", 2, 9 }, { "uprange", "Range", "The most it may be turned up", 2, 9 },
               { "knee", "Knee", "How gently the change begins at the threshold", 0, 0 }, { "attack", "Attack", "Time to open", 4, 0 }, { "hold", "Hold", "Keeps the gate open longer before it closes", 4, 0 }, { "release", "Release", "Time to close", 4, 0 },
               { "look", "Lookahead", "Opens this much before the sound arrives. Above zero it adds 10 ms of delay, which the host makes up for", 5, 0 },
               { "removed", "Removed", "Hear only what is taken away", 2, 0 },
               { "target", "Works on", "Which part of the stereo sound is gated, and listened to. Mid and sides apart gates both, each with its own trigger", 0, 1 }, { "external", "Sidechain input", "Listen to the sidechain input instead of this track", 3, 1, Item::left },
               { "side", "Level", "Turns up what the gate listens to", 0, 1 }, { "side2", "Second level", "Turns up what the right side, or the sides, listen to", 0, 1 }, { "hears1", "Left hears", "What the left side, or the middle, reacts to: all the way left itself, all the way right the other one", 5, 1 }, { "hears2", "Right hears", "What the right side, or the sides, react to: all the way right itself, all the way left the other one", 5, 1 }, { "notes", "Notes open it", "A MIDI note holds the gate open, as if a very loud sound came in", 4, 1 }, { "lowcut", "Low cut", "The gate ignores what is below. The sound itself is not filtered", 3, 1 }, { "highcut", "High cut", "The gate ignores what is above. The sound itself is not filtered", 3, 1 },
               { "link", "Stereo link", "At 100 % both sides always open together", 5, 1 }, { "listen", "Hear sidechain", "Hear what the gate listens to", 3, 1 },
               { "input", "Input", "Level coming in, before the threshold", 3, 2 }, { "inputbalance", "Input balance", "Turns down the left or right side on the way in", 3, 2 },
               { "wet", "Gated", "Level of the gated sound", 0, 2 }, { "wetbalance", "Gated balance", "Turns down the left or right side of the gated sound", 0, 2 },
               { "dry", "Dry", "Adds the sound from before the gate. All the way down it is off", 5, 2 }, { "drybalance", "Dry balance", "Turns down the left or right side of the dry sound", 5, 2 },
               { "output", "Output", "Level going out", 3, 2 }, { "outputbalance", "Output balance", "Turns down the left or right side on the way out", 3, 2 } }),
      display (p)
{
    add (display);
    overlay.setTooltip ("Show the curve on top of the moving display, which then fills the whole width");
    overlay.setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
    overlay.onClick = [this] { base.show ("overlay", base.view ("overlay", 0) == 0); follow(); };
    addAndMakeVisible (overlay);
    showsAll = true;
    slim = { 1040, 340 };
    begin (1120, 680);
}

void GateEditor::place (juce::Rectangle<int> area)
{
    display.setBounds (area);
    strip.removeFromRight (6);
    overlay.setBounds (strip.removeFromRight (84));
}

void GateEditor::follow()
{
    display.follow();
    overlay.setToggleState (base.view ("overlay", 0) != 0, juce::dontSendNotification);
    const int target = base.pick ("target");
    const bool both = target == 0 || target == 3, first = base.view ("page", 0) == 0, up = static_cast<GateProcessor&> (base).raises();
    for (const char* id : { "link", "side2", "hears1", "hears2" }) enable (id, both);
    for (const auto& [usual, raised] : { std::pair { "ratio", "upratio" }, { "range", "uprange" } })
    {
        set (raised, control (usual).getBounds().withTop (control (usual).getY() - 18));
        show (usual, first && ! up);
        show (raised, first && up);
    }
    display.setVisible (! compact());
    overlay.setVisible (! compact());
    span.setVisible (! compact());
}

void GateEditor::moved (double) { ring ("threshold", static_cast<GateProcessor&> (base).heard); }

juce::String GateEditor::note() { return styles[(size_t) base.pick ("style")].purpose; }
