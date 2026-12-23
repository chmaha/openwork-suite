#include "Editor.h"

using namespace openwork::gate;

static std::vector<Preset> factory()
{
    return { { "Default", {} },
             { "Kick, tight", { { "threshold", -26 }, { "range", 40 }, { "attack", 0.2f }, { "hold", 60 }, { "release", 90 }, { "lowcut", 40 }, { "highcut", 400 } } },
             { "Snare, less bleed", { { "threshold", -24 }, { "range", 24 }, { "attack", 0.1f }, { "hold", 50 }, { "release", 110 }, { "lowcut", 180 }, { "highcut", 6000 }, { "look", 1 } } },
             { "Toms ring out", { { "style", 1 }, { "threshold", -28 }, { "range", 30 }, { "hold", 120 }, { "release", 400 }, { "lowcut", 60 }, { "highcut", 1000 } } },
             { "Voice, quieter pauses", { { "style", 2 }, { "threshold", -42 }, { "ratio", 3 }, { "range", 12 }, { "hold", 80 }, { "release", 200 } } },
             { "Spoken word, room noise", { { "style", 1 }, { "threshold", -44 }, { "ratio", 2 }, { "range", 10 }, { "knee", 6 }, { "hold", 100 }, { "release", 250 } } },
             { "Guitar amp hiss", { { "style", 3 }, { "threshold", -50 }, { "ratio", 4 }, { "range", 50 }, { "attack", 1 }, { "release", 150 } } },
             { "More punch on drums", { { "style", 4 }, { "threshold", -18 }, { "ratio", 1.4f }, { "range", 6 }, { "attack", 1 }, { "release", 40 } } },
             { "Duck to the sidechain", { { "style", 5 }, { "external", 1 }, { "threshold", -30 }, { "ratio", 2 }, { "range", 10 }, { "attack", 5 }, { "hold", 40 }, { "release", 250 } } } };
}

// Display

Display::Display (GateProcessor& p) : processor (p), history (p) { setTooltip ("Drag the round handle to set the threshold and the square one to set the ratio. The wheel changes the knee"); }

juce::Point<float> Display::edge() const { const float t = processor.value ("threshold"); return { toX (t), toY (t) }; }

juce::Point<float> Display::slope() const
{
    if (processor.kind() != Kind::gate) return { -100, -100 };
    const auto s = processor.settings();
    const double fallen = juce::jmin ((double) reach, s.threshold - bottom - 3);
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
    held = grabAt (e.position);
    if (held == 0) return;
    processor.undo.beginNewTransaction();
    processor.tree.getParameter (held == 1 ? "threshold" : "ratio")->beginChangeGesture();
}

void Display::mouseDrag (const juce::MouseEvent& e)
{
    if (held == 1) processor.put ("threshold", (float) juce::jlimit ((double) bottom, 0.0, toLevel (e.position.x)));
    if (held != 2) return;
    const double t = processor.value ("threshold"), fallen = juce::jmin ((double) reach, t - bottom - 3);
    if (fallen > 1) processor.put ("ratio", (float) juce::jlimit (1.0, 100.0, fallen / juce::jmax (0.01, t - toLevel (e.position.x))));
}

void Display::mouseUp (const juce::MouseEvent&)
{
    if (held > 0) processor.tree.getParameter (held == 1 ? "threshold" : "ratio")->endChangeGesture();
    held = 0;
}

void Display::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (const int g = grabAt (e.position); g > 0) { auto* p = processor.tree.getParameter (g == 1 ? "threshold" : "ratio"); p->setValueNotifyingHost (p->getDefaultValue()); }
}

void Display::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (e.position.x < split()) processor.put ("knee", juce::jlimit (0.0f, 30.0f, processor.value ("knee") + w.deltaY * (e.mods.isShiftDown() ? 2.0f : 8.0f)));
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
    history.draw (g, area.withTrimmedLeft (past()), processor.kind() == Kind::raise, Skin::glass (4), Skin::glass (3));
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
    for (int db = -12; db > (int) bottom; db -= 12)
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
    : Frame (p, "Keeps the sound you want and closes on the rest", factory(), { "Gate", "Sidechain", "Levels" },
             { { "style", "Style", "How the gate opens and closes", 0, 0 },
               { "threshold", "Threshold", "The gate opens when the sound gets louder than this", 0, 0 }, { "ratio", "Ratio", "How fast the sound falls away below the threshold", 2, 0 }, { "range", "Range", "The most the volume may change. Lower it to leave some of the background", 2, 0 },
               { "knee", "Knee", "How gently the change begins at the threshold", 0, 0 }, { "attack", "Attack", "Time to open", 4, 0 }, { "hold", "Hold", "Keeps the gate open longer before it closes", 4, 0 }, { "release", "Release", "Time to close", 4, 0 },
               { "look", "Lookahead", "Opens this much before the sound arrives. Above zero it adds 10 ms of delay, which the host makes up for", 5, 0 },
               { "removed", "Removed", "Hear only what is taken away", 2, 0 },
               { "target", "Works on", "Which part of the stereo sound is gated, and listened to", 0, 1 }, { "external", "Sidechain input", "Listen to the sidechain input instead of this track", 3, 1, true },
               { "side", "Level", "Turns up what the gate listens to", 0, 1 }, { "lowcut", "Low cut", "The gate ignores what is below. The sound itself is not filtered", 3, 1 }, { "highcut", "High cut", "The gate ignores what is above. The sound itself is not filtered", 3, 1 },
               { "link", "Stereo link", "At 100 % both sides always open together", 5, 1 }, { "listen", "Hear sidechain", "Hear what the gate listens to", 3, 1 },
               { "input", "Input", "Level coming in, before the threshold", 3, 2 }, { "dry", "Dry", "Adds the sound from before the gate. All the way down it is off", 5, 2 }, { "output", "Output", "Level going out", 3, 2 } }),
      display (p)
{
    add (display);
    overlay.setTooltip ("Show the curve on top of the moving display, which then fills the whole width");
    overlay.setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
    overlay.onClick = [this] { base.show ("overlay", base.view ("overlay", 0) == 0); follow(); };
    addAndMakeVisible (overlay);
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
    enable ("link", base.pick ("target") == 0);
}

juce::String GateEditor::note() { return styles[(size_t) base.pick ("style")].purpose; }
