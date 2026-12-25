#include "Editor.h"

using juce::Colour;
using namespace openwork::compressor;

static float decibels (float x) { return juce::Decibels::gainToDecibels (x, -100.0f); }

// Display

Display::Display (CompressorProcessor& p) : processor (p) { setTooltip ("Drag the round handle to set the threshold and the square one to set the ratio. The wheel changes the knee. Right-click for the scale and more"); }

void Display::follow()
{
    seconds = processor.view ("seconds", 10);
    curve = processor.curve();
    bottom = -(float) processor.view ("depth", 60);
}

void Display::menu()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&getLookAndFeel());
    Levels::scales (m, processor);
    m.addSectionHeader ("Curve");
    for (const auto& [name, n] : { std::pair { "Beside the display", 0 }, { "On top of the display", 1 }, { "Hidden", 2 } }) m.addItem (name, true, processor.curve() == n, [this, n = n] { processor.show ("overlay", n); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
}

double Display::offset() const { return processor.value ("follow") > 0.5f ? processor.threshold.load() - processor.value ("threshold") : 0; }

double Display::after (const Settings& s, double in) const
{
    const double t = s.threshold + (s.follow ? offset() : 0);
    return in - target (s, in, t) * s.depth;
}

juce::Point<float> Display::knee() const
{
    const auto s = processor.settings();
    const double t = juce::jlimit ((double) bottom.load(), 0.0, s.threshold + (s.follow ? offset() : 0));
    return { toX (t), toY (after (s, t)) };
}

juce::Point<float> Display::slope() const { return { split() - 9, juce::jlimit (9.0f, (float) getHeight() - 9, toY (after (processor.settings(), -9.0 / split() * (top - bottom)))) }; }

int Display::grabAt (juce::Point<float> p) const
{
    if (p.x > split() || curve == CompressorProcessor::hidden) return 0;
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
    held = 0;
    if (e.mods.isPopupMenu()) return menu();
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
    const double share = juce::jlimit (0.0, 0.999, out / t / juce::jmax (0.1, s.depth));
    set ("ratio", (float) juce::jmin (100.0, 1 / (1 - share)));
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
    if (e.position.x < split() && curve != CompressorProcessor::hidden) set ("knee", juce::jlimit (0.0f, 72.0f, processor.value ("knee") + w.deltaY * (e.mods.isShiftDown() ? 4.0f : 16.0f)));
}

void Display::advance (double passed)
{
    const int width = juce::jmax (10, getWidth() - (int) past());
    const int end = processor.trace.written(), chosen = seconds, span = juce::jmin ((chosen > 0 ? chosen : 10) * Trace::perSecond, Trace::size - 2048);
    constexpr double behind = 12;
    const double ahead = clock + passed * Trace::perSecond, off = end - behind - ahead;
    clock = juce::jlimit (0.0, (double) end, std::abs (off) > Trace::perSecond / 2 ? end - behind : ahead + off * (1 - std::exp (-passed / 0.6)));
    const auto finish = [&] (float deep)
    {
        hold -= passed;
        if (std::abs (deep) >= std::abs (strongest) || hold < 0) { strongest = deep; hold = 1; }
        const auto near = [passed] (float& v, float to, double time) { v += (to - v) * (float) (1 - std::exp (-passed / time)); };
        const float in = processor.heard;
        if (in > ball) ball = in; else near (ball, in, 0.06);
        near (heard, processor.now, 0.03);
    };
    if (chosen == 0)
    {
        processor.trace.story.read (kept);
        const size_t join = juce::jmax ((size_t) 1, kept.size() / (size_t) width);
        shown.assign ((kept.size() + join - 1) / join, {});
        for (size_t i = 0; i < kept.size(); ++i) { auto& s = shown[i / join]; s = i % join == 0 ? kept[i] : most (s, kept[i]); }
        start = past();
        wide = (float) width / (float) juce::jmax ((size_t) 1, shown.size());
        float deep = 0;
        for (int i = juce::jmax (0, end - Trace::perSecond / 2); i < end; ++i)
            if (const float d = processor.trace.at (i).down; std::abs (d) > std::abs (deep)) deep = d;
        return finish (deep);
    }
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
        s = { juce::jmax (s.in, m.in), juce::jmax (s.out, m.out), std::abs (m.down) > std::abs (s.down) ? m.down : s.down, juce::jmax (s.loud, m.loud) };
        if (i > end - Trace::perSecond / 2 && std::abs (m.down) > std::abs (deep)) deep = m.down;
    }
    finish (deep);
}

void Display::draw (juce::Graphics& g, juce::Rectangle<float> area, float)
{
    g.setGradientFill (juce::ColourGradient (Skin::dusk, area.getCentreX(), 0, Skin::night, area.getCentreX(), area.getBottom(), false));
    g.fillRect (area);
    drawHistory (g, area);
    if (curve != CompressorProcessor::hidden) drawCurve (g, area.withWidth (split()));
}

void Display::drawHistory (juce::Graphics& g, juce::Rectangle<float> area)
{
    const float left = past(), base = area.getBottom();
    g.setFont (Skin::font (12));
    for (int db = -step(); db > (int) bottom; db -= step())
    {
        g.setColour (Skin::rim.withAlpha (0.4f));
        g.fillRect (0.0f, toY (db), area.getWidth(), 1.0f);
    }
    if (shown.size() < 2) return;
    juce::Path in, out, down, trigger;
    const bool watches = processor.watches();
    const auto drop = [&] (float v) { return juce::jlimit (0.0f, base, area.getHeight() * 0.25f + v * area.getHeight() / -bottom); };
    const bool raises = processor.settings().style.lift > 0;
    const auto shift = [&] (float v) { return raises ? drop (v) : juce::jlimit (0.0f, base, v * area.getHeight() / -bottom); };
    in.startNewSubPath (start, base);
    out.startNewSubPath (start, base);
    down.startNewSubPath (start, shift (0));
    for (size_t i = 0; i <= shown.size(); ++i)
    {
        const auto& m = shown[juce::jmin (i, shown.size() - 1)];
        const float x = i < shown.size() ? start + (float) i * wide : juce::jmax (area.getRight(), start + (float) i * wide);
        in.lineTo (x, toY (juce::jmax (bottom.load(), decibels (m.in))));
        out.lineTo (x, toY (juce::jmax (bottom.load(), decibels (m.out))));
        down.lineTo (x, shift (m.down));
        if (! watches) continue;
        const float y = toY (juce::jmax (bottom.load(), m.loud));
        if (i > 0) trigger.lineTo (x, y);
        else trigger.startNewSubPath (x, y);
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
    const float middle = (left + area.getRight()) / 2;
    if (watches)
    {
        g.setColour (Skin::glass (6));
        g.strokePath (trigger, juce::PathStrokeType (1.3f));
        g.setFont (Skin::font (12));
        g.drawText ("What sets it off", juce::Rectangle<float> (area.getRight() - 130, base - 24, 118, 16), juce::Justification::right);
    }
    g.setColour (Skin::ivory);
    g.setFont (Skin::font (28, Skin::light));
    const auto written = [] (double v) { return (v > 0.05 ? "+" : "") + juce::String (std::abs (v) < 0.05 ? 0.0 : v, 1) + " dB"; };
    g.drawText (written (-strongest), juce::Rectangle<float> (middle - 100, base - 62, 200, 34), juce::Justification::centred);
    juce::StringArray more;
    if (const double all = total (processor.settings(), strongest); std::abs (all + strongest) > 0.05) more.add ("Total " + written (all));
    if (const float ms = processor.recovery; std::abs (strongest) > 0.5f && ms > 0) more.add ("Lets go in " + (ms < 995 ? juce::String (juce::roundToInt (ms)) + " ms" : juce::String (ms / 1000, 1) + " s"));
    g.setColour (Skin::muted);
    g.setFont (Skin::font (13));
    g.drawText (more.joinIntoString ("     "), juce::Rectangle<float> (middle - 160, base - 28, 320, 18), juce::Justification::centred);
}

void Display::drawCurve (juce::Graphics& g, juce::Rectangle<float> area)
{
    const auto s = processor.settings();
    const float h = area.getHeight();
    const bool clear = curve == CompressorProcessor::over;
    if (clear) g.setColour (juce::Colour (0xff34353c).withAlpha (0.62f));
    else g.setGradientFill (juce::ColourGradient (Skin::dusk.brighter (0.05f), area.getCentreX(), area.getCentreY(), Skin::night, 0, h, true));
    g.fillRect (area);
    g.setFont (Skin::font (12));
    for (int db = -step(); db > (int) bottom; db -= step())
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
    : Frame (p, "A compressor for tracks, buses and mastering", { "Compress", "Sidechain", "Timing", "Colour", "Levels" },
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
               { "difference", "Difference", "How much it hears of what differs between left and right. At 0 % only what both sides share sets it off", 5, 1 },
               { "linkbelow", "Link below", "Sound below this always turns both sides down together, whatever the stereo link says. All the way down is off", 5, 1 },
               { "width", "Width threshold", "With mid and sides apart: how wide the sound may be before the sides are turned down, as side level against mid level", 6, 1 },
               { "only", "Only that part", "With mid or sides only: how far the rest is left alone. At 0 % everything turns down together, as with full stereo link", 6, 1 },
               { "*place", "Hears", "Which part of the stereo sound this band changes for the compressor", 6, 9 },
               { "*active", "On", "Switch this band on or off", 4, 9 },
               { "beat", "Beat interval", "How often it ducks when it follows the beat", 4, 1, Item::row },
               { "speed", "Beat speed", "Runs the beat slower or faster, for dotted notes (67 %) and triplets (150 %)", 2, 1 },
               { "shift", "Beat shift", "Moves the ducking earlier or later", 2, 1 },
               { "length", "Beat length", "How long each hit lasts", 2, 1 },
               { "autoattack", "Auto attack", "Grips sooner on sudden hits and later on steady sound. Attack sets the usual time", 4, 2 },
               { "attackshape", "Attack shape", "Straight in starts at once. Rounded lets the first moment through and then catches up", 4, 2 },
               { "inertia", "Inertia", "To the right, deep reductions move faster and light ones slower. To the left it is the other way round", 2, 2 },
               { "pauses", "Hold in pauses", "Keeps the reduction when the sound suddenly stops, so noise does not come up and the next note starts evenly", 5, 2 },
               { "room", "Lookahead delay", "Keeps the delay the same while you turn Lookahead, which then goes no further than this. As needed: the shortest that does", 5, 2 },
               { "ride", "Ride level", "Slowly evens out the level before the compressor, by up to the dB beside it. Differences under 1 dB are left alone", 0, 2, Item::left },
               { "ridemost", "Ride at most", "The most the level may be moved before the compressor", 0, 2 },
               { "margin", "Peak margin", "Two-speed only: how far above the threshold short peaks have to rise before they count", 0, 2 },
               { "steady", "Steady release", "Two-speed only: recovery after steady loud sound. Release sets the recovery after short peaks", 4, 2 },
               { "linger", "Long parts linger", "A second, slower recovery. Long loud parts charge it, short hits hardly do. Works with every style", 4, 2 },
               { "build", "Builds up", "How long the sound must be held down before the slow recovery has charged to 90 %", 4, 2 },
               { "letgo", "Slow release", "Time to recover 90 % of the way after long parts. Release sets the recovery after short hits", 4, 2 },
               { "colour", "Colour", "Adds harmonics", 4, 3 },
               { "over", "Oversampling", "Runs at a higher rate to keep fast settings and Colour clean. Uses more of the processor", 4, 3 },
               { "first", "Colour first", "Puts Colour before the compression", 2, 3 },
               { "grows", "Colour grows", "Adds more colour the more the sound is turned down", 2, 3 },
               { "drive", "Drive", "How hard the colour is driven. Its volume is made up", 2, 3 },
               { "places", "By frequency", "Turned up, more and more of the reduction lands only where a frequency is over the line, so a loud bass note no longer dulls the cymbals. Adds about 43 ms of delay above 0 %. Not used with Three-band, the beat or MIDI notes", 0, 3 },
               { "relief", "Spares", "Turns this part of the sound down less than the rest. While mid and sides are treated differently it needs By frequency", 5, 3 },
               { "reliefhz", "Spare frequency", "Where the spared part lies", 5, 3 },
               { "reliefshare", "Spare amount", "How much of the reduction is given back there", 5, 3 },
               { "input", "Input", "Level going in", 3, 4 },
               { "inputbalance", "Input balance", "Turns down the left or right side on the way in", 3, 4 },
               { "depth", "Depth", "Scales the volume changes. 50 % halves them, 200 % doubles them", 0, 4 },
               { "makeup", "Makeup", "Level of the compressed sound, before Mix", 0, 4 },
               { "wetbalance", "Mid or sides", "Turns down the middle or the sides of the compressed sound", 6, 4 },
               { "mix", "Mix", "Blends in the untouched sound", 5, 4 },
               { "dry", "Dry", "Adds the untouched sound on top, whatever Mix says", 5, 4 },
               { "output", "Output", "Level going out", 3, 4 },
               { "outputbalance", "Output balance", "Turns down the left or right side on the way out", 3, 4 },
               { "autogain", "Auto gain", "Makes up for the lost level from the threshold and ratio", 0, 4 },
               { "removed", "Removed", "Hear only what the compressor takes away", 2, 4 } }),
      display (p), ear (p), where (p), processor (p), values { Value (p), Value (p), Value (p) }
{
    bind (CompressorProcessor::prefix (0));
    add (display);
    add (ear);
    add (where);
    ear.changed = [this] { follow(); };
    shape.onClick = [this] { ear.choices (CompressorProcessor::shape, shape); };
    shape.setTooltip ("What this band does to the sound the compressor hears");
    slope.onClick = [this] { ear.choices (CompressorProcessor::slope, slope); };
    slope.setTooltip ("How steep it is");
    remove.onClick = [this] { ear.removeGroup(); };
    title.setFont (Skin::font (13.5f, Skin::bold));
    title.setMinimumHorizontalScale (1);
    hint.setText ("Double-click the graph to change what the compressor hears. The sound itself is not filtered.", juce::dontSendNotification);
    hint.setFont (Skin::font (13.5f));
    hint.setColour (juce::Label::textColourId, Skin::muted);
    for (auto* c : std::initializer_list<juce::Component*> { &shape, &slope, &remove, &title, &hint }) addChildComponent (c);
    for (auto& v : values) addChildComponent (v);
    overlay.setTooltip ("Show the curve on top of the moving display, which then fills the whole width");
    overlay.setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
    overlay.onClick = [this] { base.show ("overlay", processor.overlaid() ? 0 : 1); follow(); };
    wise.setTooltip ("Listens to your loudest part and proposes threshold, ratio, knee, attack and release");
    wise.setColour (juce::TextButton::buttonOnColourId, Skin::glass (3));
    wise.onClick = [this] { help (! helping()); };
    addAndMakeVisible (wise);
    smart = std::make_unique<Smart> (p, skin);
    smart->done = [this] { help (false); };
    addChildComponent (*smart);
    showsAll = true;
    slim = { 1040, 340 };
    addAndMakeVisible (overlay);
    briefly ({ "listen" });
    trade ("threshold", "drive");
    trade ("makeup", "dry");
    trade ("input", "output");
    begin (1180, 700);
}

void CompressorEditor::place (juce::Rectangle<int> area)
{
    strip.removeFromRight (6);
    overlay.setBounds (strip.removeFromRight (84));
    strip.removeFromRight (6);
    wise.setBounds (strip.removeFromRight (72));
    display.setBounds (area);
    smart->setBounds (getLocalBounds().withTop (area.getY()).withBottom (area.getBottom()));
    auto row = area.removeFromBottom (44).reduced (14, 7);
    ear.setBounds (area);
    where.setBounds (display.getBounds());
    hint.setBounds (row);
    const auto left = [&row] (juce::Component& c, int wide, int gap) { c.setBounds (row.removeFromLeft (wide)); row.removeFromLeft (gap); };
    left (title, 58, 6);
    left (shape, 96, 6);
    left (slope, 92, 12);
    for (auto& v : values) left (v, 82, 6);
    set ("*place", row.removeFromLeft (96));
    remove.setBounds (row.removeFromRight (76));
    row.removeFromRight (6);
    set ("*active", row.removeFromRight (42));
}

void CompressorEditor::help (bool on)
{
    if (on == helping()) return;
    wise.setToggleState (on, juce::dontSendNotification);
    on ? smart->open() : smart->leave();
    smart->setVisible (on);
    if (on) smart->toFront (false);
    follow();
}

bool CompressorEditor::isInterestedInFileDrag (const juce::StringArray& files) { return files.size() == 1 && Smart::readable (files[0]); }

void CompressorEditor::filesDropped (const juce::StringArray& files, int, int)
{
    if (compact()) return;
    help (true);
    smart->read (juce::File (files[0]));
}

void CompressorEditor::follow()
{
    if (following) return;
    const juce::ScopedValueSetter<bool> once (following, true);
    using P = CompressorProcessor;
    display.follow();
    const bool small = compact();
    if (small && helping()) help (false);
    if (smart->isVisible()) smart->advance();
    wise.setVisible (! small);
    enable ("ridemost", base.on ("ride"));
    enable ("look", base.pick ("room") != 1);
    const int source = base.pick ("source");
    const auto target = (Target) base.pick ("target");
    const bool hears = processor.hears(), listens = base.view ("page", 0) == 1;
    for (const char* id : { "follow", "listen" }) enable (id, hears);
    for (const char* id : { "beat", "speed", "shift", "length" }) enable (id, source == P::beat);
    const auto& style = styles[(size_t) juce::jlimit (0, (int) styles.size() - 1, base.pick ("style"))].style;
    const bool stereo = target == Target::stereo || style.split, colours = base.pick ("colour") > 0, placing = processor.placing(), spares = (stereo || placing) && base.pick ("relief") > 0, maps = placing && base.view ("page", 0) == 3;
    enable ("target", ! style.split);
    for (const char* id : { "margin", "steady" }) enable (id, style.dual);
    enable ("attackshape", ! style.loop);
    for (const char* id : { "ratio", "knee" }) enable (id, style.law != Law::vocal);
    enable ("relief", stereo || placing);
    enable ("places", hears && ! style.split);
    for (const char* id : { "reliefhz", "reliefshare" }) enable (id, spares);
    enable ("link", ! alone() && target == Target::stereo);
    enable ("linkbelow", ! alone() && target == Target::stereo && base.value ("link") < 99.5f);
    for (const char* id : { "inputbalance", "outputbalance", "wetbalance" }) enable (id, ! alone());
    enable ("difference", ! alone() && target == Target::stereo && hears);
    enable ("only", target != Target::stereo && target != Target::apart && ! style.split);
    for (const char* id : { "build", "letgo" }) enable (id, base.on ("linger"));
    enable ("width", target == Target::apart && hears);
    for (const char* id : { "drive", "first", "grows" }) enable (id, colours);
    overlay.setToggleState (processor.overlaid(), juce::dontSendNotification);
    overlay.setVisible (! listens && ! maps && ! small);
    where.setVisible (maps && ! small && ! helping());
    display.setVisible (! listens && ! maps && ! small && ! helping());
    ear.setVisible (listens && ! small && ! helping());
    span.setVisible (! small && ! maps);
    ear.follow();
    const int i = ear.chosen();
    const bool any = listens && ! small && ! helping() && i >= 0;
    if (any && i != shown)
    {
        shown = i;
        bind (P::prefix (i));
    }
    for (const char* id : { "*place", "*active" }) show (id, any);
    for (auto* c : std::initializer_list<juce::Component*> { &shape, &slope, &remove, &title }) c->setVisible (any);
    for (auto& v : values) v.setVisible (any);
    hint.setVisible (listens && ! small && ! helping() && ! any);
    if (! any) return;
    title.setText (ear.picked() > 1 ? juce::String (ear.picked()) + " bands" : "Band " + juce::String (i + 1), juce::dontSendNotification);
    title.setColour (juce::Label::textColourId, Skin::glass (i));
    shape.setButtonText (processor.parameter (i, P::shape).getCurrentValueAsText());
    slope.setButtonText (processor.parameter (i, P::slope).getCurrentValueAsText());
    const auto kind = processor.band (i).shape;
    slope.setEnabled (openwork::eq::hasSlope (kind));
    constexpr P::Field inRow[] { P::frequency, P::gain, P::q };
    for (size_t n = 0; n < values.size(); ++n)
    {
        values[n].bind (P::id (i, inRow[n]));
        values[n].setEnabled (n == 0 || (n == 1 ? openwork::eq::hasGain (kind) : kind != openwork::eq::Shape::flatTilt));
        if (! values[n].isBeingEdited()) values[n].setText ((n == 2 ? "Q " : "") + processor.parameter (i, inRow[n]).getCurrentValueAsText(), juce::dontSendNotification);
    }
}

void CompressorEditor::moved (double) { ring ("threshold", processor.heard - (base.on ("follow") && processor.hears() ? processor.threshold - base.value ("threshold") : 0)); }

bool CompressorEditor::touched (int page) const
{
    for (int i = 0; page == 1 && i < CompressorProcessor::bands; ++i)
        if (processor.band (i).on) return true;
    return false;
}

juce::String CompressorEditor::note() { return styles[(size_t) juce::jlimit (0, (int) styles.size() - 1, base.pick ("style"))].purpose; }
