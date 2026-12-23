#include "Editor.h"

using juce::Colour;
using namespace openwork::compressor;

static float decibels (float x) { return juce::Decibels::gainToDecibels (x, -100.0f); }

// Display

Display::Display (CompressorProcessor& p) : processor (p) { setTooltip ("Drag the round handle to set the threshold and the square one to set the ratio. The wheel changes the knee"); }

double Display::offset() const { return processor.value ("follow") > 0.5f ? processor.threshold.load() - processor.value ("threshold") : 0; }

double Display::after (const Settings& s, double in) const
{
    const double t = s.threshold + (s.follow ? offset() : 0);
    return in - target (s, in, t) * s.depth;
}

juce::Point<float> Display::knee() const
{
    const auto s = processor.settings();
    const double t = juce::jlimit ((double) bottom, 0.0, s.threshold + (s.follow ? offset() : 0));
    return { toX (t), toY (after (s, t)) };
}

juce::Point<float> Display::slope() const { return { split() - 9, juce::jlimit (9.0f, (float) getHeight() - 9, toY (after (processor.settings(), -9.0 / split() * (top - bottom)))) }; }

int Display::grabAt (juce::Point<float> p) const
{
    if (p.x > split()) return 0;
    if (p.getDistanceFrom (slope()) < 14) return 2;
    return p.getDistanceFrom (knee()) < 16 ? 1 : 0;
}

void Display::set (const char* id, float v)
{
    auto* p = processor.tree.getParameter (id);
    p->setValueNotifyingHost (p->convertTo0to1 (v));
}

void Display::mouseMove (const juce::MouseEvent& e)
{
    over = grabAt (e.position);
    setMouseCursor (over == 1 ? juce::MouseCursor::LeftRightResizeCursor : over == 2 ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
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
    if (held == 1) set ("threshold", juce::jlimit (-60.0f, 0.0f, (float) (juce::jmap ((double) e.position.x, 0.0, (double) split(), (double) bottom, (double) top) - offset())));
    if (held != 2) return;
    const auto s = processor.settings();
    const double t = s.threshold + (s.follow ? offset() : 0), out = juce::jmap ((double) e.position.y, (double) getHeight(), 0.0, (double) bottom, (double) top);
    if (t > -1) return;
    const double share = juce::jlimit (0.0, 0.99, out / t / juce::jmax (0.1, s.depth));
    set ("ratio", (float) (1 / (1 - share)));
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
    if (e.position.x < split()) set ("knee", juce::jlimit (0.0f, 72.0f, processor.value ("knee") + w.deltaY * (e.mods.isShiftDown() ? 4.0f : 16.0f)));
}

void Display::advance (double passed)
{
    const int width = juce::jmax (10, getWidth() - (int) past());
    const int end = processor.trace.written(), span = juce::jmin (seconds * Trace::perSecond, Trace::size - 2048);
    constexpr double behind = 12;
    const double ahead = clock + passed * Trace::perSecond, off = end - behind - ahead;
    clock = juce::jlimit (0.0, (double) end, std::abs (off) > Trace::perSecond / 2 ? end - behind : ahead + off * (1 - std::exp (-passed / 0.6)));
    const int each = juce::jmax (1, 2 * span / width), first = juce::jmax (0, (int) clock - span) / each;
    const float scale = (float) width / (float) span;
    wide = scale * (float) each;
    start = past() + (float) width - (float) (scale * (clock - first * each));
    shown.assign ((size_t) ((end + each - 1) / each - first), {});
    float deep = 0;
    for (int i = juce::jmax (first * each, end - Trace::size + 32); i < end; ++i)
    {
        const auto m = processor.trace.at (i);
        auto& s = shown[(size_t) (i / each - first)];
        s = { juce::jmax (s.in, m.in), juce::jmax (s.out, m.out), std::abs (m.down) > std::abs (s.down) ? m.down : s.down, 0 };
        if (i > end - Trace::perSecond / 2 && std::abs (m.down) > std::abs (deep)) deep = m.down;
    }
    hold -= passed;
    if (std::abs (deep) >= std::abs (strongest) || hold < 0) { strongest = deep; hold = 1; }
    const auto near = [passed] (float& v, float to, double time) { v += (to - v) * (float) (1 - std::exp (-passed / time)); };
    const float in = processor.heard;
    if (in > ball) ball = in; else near (ball, in, 0.06);
    near (heard, processor.now, 0.03);
}

void Display::draw (juce::Graphics& g, juce::Rectangle<float> area, float)
{
    g.setGradientFill (juce::ColourGradient (Skin::dusk, area.getCentreX(), 0, Skin::night, area.getCentreX(), area.getBottom(), false));
    g.fillRect (area);
    drawHistory (g, area);
    drawCurve (g, area.withWidth (split()));
}

void Display::drawHistory (juce::Graphics& g, juce::Rectangle<float> area)
{
    const float left = past(), base = area.getBottom();
    g.setFont (Skin::font (12));
    for (int db = -12; db > (int) bottom; db -= 12)
    {
        g.setColour (Skin::rim.withAlpha (0.4f));
        g.fillRect (0.0f, toY (db), area.getWidth(), 1.0f);
    }
    if (shown.size() < 2) return;
    juce::Path in, out, down;
    const auto drop = [&] (float v) { return juce::jlimit (0.0f, base, area.getHeight() * 0.25f + v * area.getHeight() / 60); };
    const bool raises = processor.settings().style.lift > 0;
    const auto shift = [&] (float v) { return raises ? drop (v) : juce::jlimit (0.0f, base, v * area.getHeight() / 60); };
    in.startNewSubPath (start, base);
    out.startNewSubPath (start, base);
    down.startNewSubPath (start, shift (0));
    for (size_t i = 0; i <= shown.size(); ++i)
    {
        const auto& m = shown[juce::jmin (i, shown.size() - 1)];
        const float x = i < shown.size() ? start + (float) i * wide : juce::jmax (area.getRight(), start + (float) i * wide);
        in.lineTo (x, toY (juce::jmax (bottom, decibels (m.in))));
        out.lineTo (x, toY (juce::jmax (bottom, decibels (m.out))));
        down.lineTo (x, shift (m.down));
    }
    const float last = in.getCurrentPosition().x;
    const auto rim = out;
    for (auto* p : { &in, &out }) { p->lineTo (last, base); p->closeSubPath(); }
    const auto edge = down;
    down.lineTo (last, shift (0));
    down.closeSubPath();
    g.setGradientFill (juce::ColourGradient (Skin::glass (4).withAlpha (0.42f), 0, 0, Skin::glass (4).withAlpha (0.02f), 0, base, false));
    g.fillPath (in);
    g.setGradientFill (juce::ColourGradient (Skin::glass (3).withAlpha (0.62f), 0, 0, Skin::glass (4).withAlpha (0.03f), 0, base, false));
    g.fillPath (out);
    g.setColour (Skin::glass (3).brighter (0.3f).withAlpha (0.8f));
    g.strokePath (rim, juce::PathStrokeType (1.1f));
    g.setGradientFill (juce::ColourGradient (Skin::glass (2).withAlpha (0.75f), 0, 0, Skin::glass (0).withAlpha (0.5f), 0, area.getHeight() * 0.4f, false));
    g.fillPath (down);
    g.setColour (Skin::glass (0));
    g.strokePath (edge, juce::PathStrokeType (1.5f));
    g.setColour (Skin::ivory);
    g.setFont (Skin::font (28, Skin::light));
    g.drawText ((strongest < -0.05f ? "+" : "") + juce::String (std::abs (strongest) < 0.05f ? 0.0f : -strongest, 1) + " dB", juce::Rectangle<float> ((left + area.getRight()) / 2 - 100, base - 52, 200, 34), juce::Justification::centred);
}

void Display::drawCurve (juce::Graphics& g, juce::Rectangle<float> area)
{
    const auto s = processor.settings();
    const float h = area.getHeight();
    const bool clear = overlaid;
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
    juce::Path line, fill;
    for (float x = 0; x <= area.getWidth() + 2; x += 2)
    {
        const double in = juce::jmap ((double) x, 0.0, (double) split(), (double) bottom, (double) top);
        const float y = toY (after (s, in));
        if (x > 0) line.lineTo (x, y);
        else line.startNewSubPath (x, y);
    }
    fill = line;
    fill.lineTo (area.getWidth() + 2, 0);
    fill.lineTo (0, h);
    fill.closeSubPath();
    juce::Graphics::ScopedSaveState keep (g);
    g.reduceClipRegion (area.toNearestInt());
    g.setGradientFill (juce::ColourGradient (Skin::glass (2).withAlpha (0.42f), area.getWidth(), 0, Skin::glass (0).withAlpha (0.05f), 0, h, false));
    if (! clear) g.fillPath (fill);
    for (const auto& [width, alpha] : { std::pair { 11.0f, 0.05f }, { 6.0f, 0.09f }, { 2.4f, 1.0f } })
    {
        g.setColour (Skin::ivory.withAlpha (alpha));
        g.strokePath (line, juce::PathStrokeType (width, juce::PathStrokeType::curved));
    }
    if (ball > bottom)
    {
        const juce::Point<float> at (toX (juce::jmin (0.0f, ball)), juce::jlimit (0.0f, h, toY (juce::jmin (0.0f, ball) - heard)));
        g.setColour (Skin::glass (3).withAlpha (0.5f));
        if (! clear) g.fillRect (at.x - 0.5f, at.y, 1.0f, h - at.y);
        g.setGradientFill (juce::ColourGradient (Skin::glass (3).withAlpha (0.75f), at.x, at.y, Skin::glass (3).withAlpha (0.0f), at.x + 22, at.y, true));
        g.fillEllipse (juce::Rectangle<float> (44, 44).withCentre (at));
        g.setColour (Skin::glass (3).brighter (0.6f));
        g.fillEllipse (juce::Rectangle<float> (9, 9).withCentre (at));
    }
    const auto k = knee(), r = slope();
    g.setColour (Skin::night);
    g.fillEllipse (juce::Rectangle<float> (18, 18).withCentre (k));
    g.setColour (over == 1 ? Skin::ivory : Skin::glass (0));
    g.drawEllipse (juce::Rectangle<float> (18, 18).withCentre (k), 2.4f);
    g.setColour (Skin::night);
    g.fillPath (Skin::lozenge (r, 9));
    g.setColour (over == 2 ? Skin::ivory : Skin::glass (2));
    g.strokePath (Skin::lozenge (r, 9), juce::PathStrokeType (2.2f));
    g.setColour (Skin::rim);
    g.fillRect (area.getRight() - 1, 0.0f, 1.0f, h);
}

// Editor

CompressorEditor::CompressorEditor (CompressorProcessor& p)
    : Frame (p, "A compressor for tracks, buses and mastering", { "Compress", "Sidechain", "Colour and mix" },
             { { "style", "Style", "How it reacts", 4, 0 },
               { "threshold", "Threshold", "Sound above this level is turned down", 0, 0 },
               { "ratio", "Ratio", "How strongly. At 4:1, 4 dB over the threshold comes out as 1 dB", 2, 0 },
               { "knee", "Knee", "How gradually compression sets in around the threshold", 0, 0 },
               { "range", "Range", "The most the volume may change", 2, 0 },
               { "attack", "Attack", "Time to reach 90 % of the reduction", 4, 0 },
               { "hold", "Hold", "Keeps the reduction this long before letting go", 4, 0 },
               { "release", "Release", "Time to recover 90 % of the way", 4, 0 },
               { "look", "Lookahead", "Reacts this much before the sound arrives. Adds delay, which the host makes up for", 5, 0 },
               { "autorelease", "Auto release", "Lets go quickly after single hits and slowly after long loud parts", 4, 0 },
               { "follow", "Follow level", "The threshold moves with the overall level, so quiet and loud recordings are treated alike", 0, 0 },
               { "source", "Listens to", "What the compressor listens to", 4, 1 },
               { "target", "Works on", "Which part of the stereo sound is turned down", 4, 1 },
               { "listen", "Hear sidechain", "Hear what the compressor hears", 3, 1, Item::left },
               { "link", "Stereo link", "At 100 % both sides always turn down together", 5, 1 },
               { "side", "Level", "Turns up what the compressor listens to", 0, 1 },
               { "lowcut", "Low cut", "The compressor ignores what is below. The sound itself is not filtered", 3, 1 },
               { "highcut", "High cut", "The compressor ignores what is above. The sound itself is not filtered", 3, 1 },
               { "bellhz", "Bell", "Where to make the compressor more or less sensitive", 4, 1 },
               { "bellgain", "Bell gain", "Positive values react more strongly there", 4, 1 },
               { "bellq", "Bell Q", "How narrow the bell is", 4, 1 },
               { "beat", "Beat interval", "How often it ducks when it follows the beat", 4, 1, Item::row },
               { "shift", "Beat shift", "Moves the ducking earlier or later", 2, 1 },
               { "length", "Beat length", "How long each hit lasts", 2, 1 },
               { "colour", "Colour", "Adds harmonics", 4, 2 },
               { "over", "Oversampling", "Runs at a higher rate to keep fast settings and Colour clean. Uses more of the processor", 4, 2 },
               { "first", "Colour first", "Puts Colour before the compression", 2, 2, Item::left },
               { "drive", "Drive", "How hard the colour is driven. Its volume is made up", 2, 2 },
               { "input", "Input", "Level going in", 3, 2 },
               { "depth", "Depth", "Scales the volume changes. 50 % halves them, 200 % doubles them", 0, 2 },
               { "makeup", "Makeup", "Level of the compressed sound, before Mix", 0, 2 },
               { "mix", "Mix", "Blends in the untouched sound", 5, 2 },
               { "output", "Output", "Level going out", 3, 2 },
               { "autogain", "Auto gain", "Makes up for the lost level from the threshold and ratio", 0, 2 },
               { "removed", "Removed", "Hear only what the compressor takes away", 2, 2 } }),
      display (p), processor (p)
{
    add (display);
    overlay.setTooltip ("Show the curve on top of the moving display, which then fills the whole width");
    overlay.setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
    overlay.onClick = [this] { base.show ("overlay", processor.overlaid() ? 0 : 1); follow(); };
    addAndMakeVisible (overlay);
    begin (1180, 700);
}

void CompressorEditor::place (juce::Rectangle<int> area)
{
    strip.removeFromRight (6);
    overlay.setBounds (strip.removeFromRight (84));
    display.setBounds (area);
}

void CompressorEditor::follow()
{
    display.follow();
    const int source = base.pick ("source");
    for (const char* id : { "lowcut", "highcut", "bellhz", "bellgain", "bellq", "follow", "listen" }) enable (id, source < 2);
    for (const char* id : { "beat", "shift", "length" }) enable (id, source == 2);
    enable ("link", base.pick ("target") == 0);
    for (const char* id : { "drive", "first" }) enable (id, base.pick ("colour") > 0);
    overlay.setToggleState (processor.overlaid(), juce::dontSendNotification);
}

juce::String CompressorEditor::note() { return styles[(size_t) juce::jlimit (0, (int) styles.size() - 1, base.pick ("style"))].purpose; }
