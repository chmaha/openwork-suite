#include "Editor.h"

using juce::Colour;
using namespace openwork::compressor;

namespace
{
std::vector<Preset> factory()
{
    return { { "Default", {} },
             { "Lead vocal", { { "style", 7 }, { "threshold", -26 }, { "ratio", 3 }, { "attack", 6 }, { "release", 90 }, { "autorelease", 1 }, { "lowcut", 90 }, { "autogain", 1 } } },
             { "Spoken word", { { "style", 2 }, { "threshold", -24 }, { "ratio", 4 }, { "knee", 12 }, { "attack", 8 }, { "release", 180 }, { "follow", 1 }, { "lowcut", 100 }, { "autogain", 1 } } },
             { "Drum bus punch", { { "style", 3 }, { "threshold", -20 }, { "ratio", 4 }, { "attack", 25 }, { "release", 120 }, { "autogain", 1 } } },
             { "Crushed drums in parallel", { { "style", 0 }, { "threshold", -36 }, { "ratio", 10 }, { "attack", 1 }, { "release", 60 }, { "mix", 40 }, { "makeup", 10 }, { "colour", 1 }, { "drive", 6 }, { "over", 2 } } },
             { "Snare snap", { { "style", 3 }, { "threshold", -18 }, { "ratio", 5 }, { "attack", 12 }, { "release", 80 }, { "range", 10 }, { "autogain", 1 } } },
             { "Bass, steady", { { "style", 5 }, { "threshold", -26 }, { "ratio", 4 }, { "attack", 15 }, { "release", 150 }, { "colour", 2 }, { "over", 1 }, { "autogain", 1 } } },
             { "Acoustic guitar", { { "style", 1 }, { "threshold", -22 }, { "ratio", 2.5f }, { "knee", 12 }, { "attack", 12 }, { "release", 140 }, { "lowcut", 120 }, { "autogain", 1 } } },
             { "Mix bus glue", { { "style", 4 }, { "threshold", -18 }, { "ratio", 2 }, { "attack", 30 }, { "release", 150 }, { "autorelease", 1 }, { "lowcut", 100 }, { "autogain", 1 } } },
             { "Master, barely there", { { "style", 8 }, { "threshold", -24 }, { "ratio", 1.4f }, { "knee", 24 }, { "attack", 40 }, { "release", 250 }, { "look", 1 }, { "lowcut", 80 } } },
             { "Bring up the quiet parts", { { "style", 10 }, { "threshold", -28 }, { "ratio", 2 }, { "range", 8 }, { "attack", 10 }, { "release", 200 } } },
             { "Duck to the beat", { { "style", 0 }, { "source", 2 }, { "threshold", -18 }, { "ratio", 4 }, { "attack", 1 }, { "release", 220 }, { "length", 8 } } },
             { "Duck to the sidechain", { { "style", 0 }, { "source", 1 }, { "threshold", -30 }, { "ratio", 4 }, { "attack", 2 }, { "release", 180 }, { "range", 12 } } } };
}

float decibels (float x) { return juce::Decibels::gainToDecibels (x, -100.0f); }
}

// Display

Display::Display (CompressorProcessor& p) : processor (p) { follow(); }

void Display::follow()
{
    seconds = processor.seconds();
    overlaid = processor.overlaid();
    setTooltip (overlaid ? "" : "Drag the round handle to set the threshold and the square one to set the ratio. The wheel changes the knee");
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
    const double t = juce::jlimit ((double) bottom, 0.0, s.threshold + (s.follow ? offset() : 0));
    return { toX (t), toY (after (s, t)) };
}

juce::Point<float> Display::slope() const { return { split() - 9, juce::jlimit (9.0f, (float) getHeight() - 9, toY (after (processor.settings(), -9.0 / split() * (top - bottom)))) }; }

int Display::grabAt (juce::Point<float> p) const
{
    if (overlaid || p.x > split()) return 0;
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
    if (! overlaid && e.position.x < split()) set ("knee", juce::jlimit (0.0f, 72.0f, processor.value ("knee") + w.deltaY * (e.mods.isShiftDown() ? 4.0f : 16.0f)));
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
    if (! clear)
    {
        g.setGradientFill (juce::ColourGradient (Skin::dusk.brighter (0.05f), area.getCentreX(), area.getCentreY(), Skin::night, 0, h, true));
        g.fillRect (area);
    }
    g.setFont (Skin::font (12));
    for (int db = -12; db > (int) bottom; db -= 12)
    {
        g.setColour (Skin::faint);
        g.drawText (juce::String (db), juce::Rectangle<float> (8, toY (db) + 2, 34, 14), juce::Justification::left);
        if (clear) continue;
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
    if (clear) return;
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

// Levels

Levels::Levels (CompressorProcessor& p) : processor (p)
{
    setTitle ("Levels");
    match.setTooltip ("Sets Output so that the result is as loud as the input, judged from what has been heard so far");
    match.onClick = [&p] { p.match(); };
    addAndMakeVisible (match);
}

void Levels::refresh (double passed)
{
    for (size_t c = 0; c < 4; ++c)
    {
        const float db = juce::jmax (-80.0f, decibels (processor.peak ((int) c)));
        level[c] = juce::jmax (db, level[c] - (float) (44 * passed));
        hold[c] = juce::jmax (db, hold[c] - (float) (8 * passed));
    }
    match.setEnabled (processor.canMatch());
    repaint();
}

void Levels::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat().reduced (16, 14);
    g.setGradientFill (juce::ColourGradient (Colour (0xff191b2c), 0, 0, Colour (0xff10121d), 0, (float) getHeight(), false));
    g.fillRect (getLocalBounds());
    g.setColour (Skin::rim);
    g.fillRect (0, 0, 1, getHeight());
    auto bars = area.removeFromLeft (62);
    g.setFont (Skin::font (12.5f));
    g.setColour (Skin::muted);
    auto names = bars.removeFromTop (20);
    g.drawText ("In", names.removeFromLeft (26), juce::Justification::centredTop);
    g.drawText ("Out", names.withTrimmedLeft (8), juce::Justification::centredTop);
    for (size_t c = 0; c < 4; ++c)
    {
        const auto bar = juce::Rectangle<float> (bars.getX() + (float) c * 14 + (c > 1 ? 7.0f : 0.0f), bars.getY(), 11, bars.getHeight());
        const auto place = [&] (float db) { return juce::jmap (juce::jlimit (-60.0f, 0.0f, db), -60.0f, 0.0f, bar.getBottom(), bar.getY()); };
        g.setColour (Skin::raised);
        g.fillRoundedRectangle (bar, 2.5f);
        juce::ColourGradient light (Skin::glass (2), 0, bar.getY(), Skin::glass (4), 0, bar.getBottom(), false);
        light.addColour (0.1, Skin::glass (0));
        light.addColour (0.35, Skin::glass (3));
        g.setGradientFill (light);
        g.fillRoundedRectangle (bar.withTop (place (level[c])), 2.5f);
        g.setColour (Skin::ivory.withAlpha (0.8f));
        if (hold[c] > -60) g.fillRect (bar.withTop (place (hold[c])).withHeight (1.5f));
    }
    area.removeFromLeft (16);
    const auto number = [] (float v) { return v <= -70 ? juce::String ("--") : juce::String (std::abs (v) < 0.05f ? 0.0f : v, 1); };
    const float in = processor.loudIn.whole, out = processor.loudOut.whole, down = -processor.deepest;
    const auto change = [&] { if (in <= -70 || out <= -70) return juce::String ("--"); const float v = std::abs (out - in) < 0.05f ? 0.0f : out - in; return (v > 0 ? "+" : "") + juce::String (v, 1); };
    const std::array<std::tuple<const char*, juce::String, const char*>, 4> rows { { { "Loudness in", number (in), "LUFS" }, { "Loudness out", number (out), "LUFS" }, { "Difference", change(), "LU" }, { "Largest change", (down > 0.05f ? "+" : "") + number (down), "dB" } } };
    const float each = juce::jmin (62.0f, (area.getHeight() - 60) / 4);
    for (const auto& [name, text, unit] : rows)
    {
        auto row = area.removeFromTop (each);
        g.setColour (Skin::muted);
        g.setFont (Skin::font (12.5f));
        g.drawText (name, row.removeFromTop (16), juce::Justification::left);
        const auto line = row.removeFromTop (30);
        g.setColour (Skin::ivory);
        g.setFont (Skin::font (23, Skin::light));
        g.drawText (text, line, juce::Justification::left);
        g.setColour (Skin::faint);
        g.setFont (Skin::font (12));
        g.drawText (unit, line, juce::Justification::right);
    }
}

// Editor

CompressorEditor::CompressorEditor (CompressorProcessor& p) : AudioProcessorEditor (p), library (p.tree, "Compressor", factory()), display (p), processor (p), levels (p)
{
    setLookAndFeel (&skin);
    struct Item { const char* id; const char* name; const char* help; int tint, page; };
    constexpr Item items[] {
        { "threshold", "Threshold", "Sound above this level is turned down", 0, 0 }, { "ratio", "Ratio", "How strongly. At 4:1, 4 dB over the threshold comes out as 1 dB", 2, 0 }, { "knee", "Knee", "How gradually compression sets in around the threshold", 0, 0 },
        { "range", "Range", "The most the volume may change", 2, 0 }, { "attack", "Attack", "Time to reach 90 % of the reduction", 4, 0 }, { "hold", "Hold", "Keeps the reduction this long before letting go", 4, 0 },
        { "release", "Release", "Time to recover 90 % of the way", 4, 0 }, { "look", "Lookahead", "Reacts this much before the sound arrives. Adds delay, which the host makes up for", 5, 0 },
        { "link", "Stereo link", "At 100 % both sides always turn down together", 5, 1 }, { "side", "Level", "Turns up what the compressor listens to", 0, 1 }, { "lowcut", "Low cut", "The compressor ignores what is below. The sound itself is not filtered", 3, 1 },
        { "highcut", "High cut", "The compressor ignores what is above. The sound itself is not filtered", 3, 1 }, { "bellhz", "Bell", "Where to make the compressor more or less sensitive", 4, 1 }, { "bellgain", "Bell gain", "Positive values react more strongly there", 4, 1 },
        { "bellq", "Bell Q", "How narrow the bell is", 4, 1 }, { "shift", "Beat shift", "Moves the ducking earlier or later", 2, 1 }, { "length", "Beat length", "How long each hit lasts", 2, 1 },
        { "drive", "Drive", "How hard the colour is driven. Its volume is made up", 2, 2 }, { "input", "Input", "Level going in", 3, 2 }, { "depth", "Depth", "Scales the volume changes. 50 % halves them, 200 % doubles them", 0, 2 },
        { "makeup", "Makeup", "Level of the compressed sound, before Mix", 0, 2 }, { "mix", "Mix", "Blends in the untouched sound", 5, 2 }, { "output", "Output", "Level going out", 3, 2 } };
    for (const auto& i : items)
    {
        auto& k = *knobs.emplace_back (std::make_unique<Knob>());
        k.page = i.page;
        k.id = i.id;
        k.slider.setLookAndFeel (&skin);
        k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 86, 22);
        k.slider.setMouseDragSensitivity (220);
        k.slider.setTitle (i.name);
        k.slider.setTooltip (i.help);
        k.slider.setColour (juce::Slider::rotarySliderFillColourId, Skin::glass (i.tint));
        k.label.setText (i.name, juce::dontSendNotification);
        k.label.setJustificationType (juce::Justification::centred);
        k.label.setFont (Skin::font (13));
        k.label.setColour (juce::Label::textColourId, Skin::muted);
        k.link = std::make_unique<Tree::SliderAttachment> (p.tree, i.id, k.slider);
        auto* q = p.tree.getParameter (i.id);
        k.slider.setDoubleClickReturnValue (true, q->convertFrom0to1 (q->getDefaultValue()));
        addChildComponent (k.slider);
        addChildComponent (k.label);
    }
    constexpr std::tuple<const char*, const char*, int> lists[] { { "style", "How it reacts", 0 }, { "source", "What the compressor listens to", 1 }, { "target", "Which part of the stereo sound is turned down", 1 }, { "beat", "How often it ducks when it follows the beat", 1 },
        { "colour", "Adds harmonics", 2 }, { "over", "Runs at a higher rate to keep fast settings and Colour clean. Uses more of the processor", 2 } };
    for (size_t i = 0; i < boxes.size(); ++i)
    {
        const auto [id, help, page] = lists[i];
        boxes[i].page = page;
        boxes[i].box.addItemList (p.tree.getParameter (id)->getAllValueStrings(), 1);
        boxes[i].box.setTooltip (help);
        boxes[i].link = std::make_unique<Tree::ComboBoxAttachment> (p.tree, id, boxes[i].box);
        addChildComponent (boxes[i].box);
    }
    constexpr std::tuple<const char*, const char*, const char*, int, int> switches[] { { "autorelease", "Auto release", "Lets go quickly after single hits and slowly after long loud parts", 4, 0 }, { "follow", "Follow level", "The threshold moves with the overall level, so quiet and loud recordings are treated alike", 0, 0 },
        { "listen", "Hear sidechain", "Hear what the compressor hears", 3, 1 }, { "first", "Colour first", "Puts Colour before the compression", 2, 2 }, { "autogain", "Auto gain", "Makes up for the lost level from the threshold and ratio", 0, 2 }, { "removed", "Removed", "Hear only what the compressor takes away", 2, 2 } };
    for (size_t i = 0; i < flags.size(); ++i)
    {
        const auto [id, name, help, tint, page] = switches[i];
        auto& b = flags[i].button;
        flags[i].page = page;
        b.setButtonText (name);
        b.setTitle (name);
        b.setTooltip (help);
        b.setClickingTogglesState (true);
        b.setColour (juce::TextButton::buttonOnColourId, Skin::glass (tint));
        flags[i].link = std::make_unique<Tree::ButtonAttachment> (p.tree, id, b);
        addChildComponent (b);
    }
    bypass.setClickingTogglesState (true);
    bypass.setTooltip ("Bypass");
    bypass.setColour (juce::TextButton::buttonOnColourId, Skin::glass (2));
    bypassLink = std::make_unique<Tree::ButtonAttachment> (p.tree, "bypass", bypass);
    for (auto* b : { &undo, &redo, &back, &next, &sideA, &sideB, &preset, &bypass, &span, &overlay }) addAndMakeVisible (*b);
    for (auto* b : { &undo, &redo }) b->setTooltip (b->getName());
    for (auto* b : { &sideA, &sideB }) b->setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
    for (int i = 0; i < 3; ++i)
    {
        auto& b = pages[(size_t) i];
        b.setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
        b.onClick = [this, i] { turnTo (i); };
        addAndMakeVisible (b);
    }
    undo.onClick = [&p] { p.undo.undo(); };
    redo.onClick = [&p] { p.undo.redo(); };
    back.onClick = [this] { library.step (-1); };
    next.onClick = [this] { library.step (1); };
    preset.onClick = [this] { library.showMenu (preset, skin); };
    overlay.setTooltip ("Show the curve and the ball on top of the moving display, which then fills the whole width");
    overlay.setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
    overlay.onClick = [this] { processor.showOverlay (! processor.overlaid()); timerCallback(); };
    span.setTooltip ("How much time the display shows");
    span.onClick = [this]
    {
        juce::PopupMenu m;
        m.setLookAndFeel (&skin);
        for (int s : { 5, 10, 20, 60, 300 }) m.addItem (s < 60 ? juce::String (s) + " seconds" : s == 60 ? juce::String ("1 minute") : juce::String ("5 minutes"), true, processor.seconds() == s, [this, s] { processor.showSeconds (s); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (span));
    };
    sideA.onClick = [&p] { p.chooseSide (0); };
    sideB.onClick = [&p] { p.chooseSide (1); };
    purpose.setFont (Skin::font (13));
    purpose.setColour (juce::Label::textColourId, Skin::muted);
    purpose.setJustificationType (juce::Justification::topLeft);
    purpose.setMinimumHorizontalScale (1);
    addChildComponent (purpose);
    addAndMakeVisible (display);
    addAndMakeVisible (levels);
    title.attach (*this);
    setResizable (true, true);
    setResizeLimits (1040, 580, 2600, 1600);
    setSize (1180, 700);
    timerCallback();
    startTimerHz (20);
}

CompressorEditor::~CompressorEditor()
{
    stopTimer();
    for (auto& k : knobs) k->slider.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

juce::Slider& CompressorEditor::knob (const char* id)
{
    for (auto& k : knobs)
        if (juce::StringRef (k->id) == juce::StringRef (id)) return k->slider;
    return knobs.front()->slider;
}

void CompressorEditor::turnTo (int page)
{
    processor.showPage (page);
    timerCallback();
}

void CompressorEditor::frame (double passed)
{
    display.refresh (passed);
    levels.refresh (passed);
}

void CompressorEditor::timerCallback()
{
    display.follow();
    display.cover (title.about.isVisible());
    if (const int p = juce::jlimit (0, 2, processor.page()); p != shownPage)
    {
        shownPage = p;
        for (auto& k : knobs) { k->slider.setVisible (k->page == p); k->label.setVisible (k->page == p); }
        for (auto& b : boxes) b.box.setVisible (b.page == p);
        for (auto& f : flags) f.button.setVisible (f.page == p);
        for (int i = 0; i < 3; ++i) pages[(size_t) i].setToggleState (i == p, juce::dontSendNotification);
        purpose.setVisible (p == 0);
    }
    const int source = (int) processor.value ("source");
    for (const char* id : { "lowcut", "highcut", "bellhz", "bellgain", "bellq" }) knob (id).setEnabled (source < 2);
    for (const char* id : { "shift", "length" }) knob (id).setEnabled (source == 2);
    knob ("link").setEnabled (processor.value ("target") < 0.5f);
    boxes[3].box.setEnabled (source == 2);
    flags[1].button.setEnabled (source < 2);
    knob ("drive").setEnabled (processor.value ("colour") > 0.5f);
    flags[3].button.setEnabled (processor.value ("colour") > 0.5f);
    overlay.setToggleState (processor.overlaid(), juce::dontSendNotification);
    span.setButtonText (processor.seconds() < 60 ? juce::String (processor.seconds()) + " s" : juce::String (processor.seconds() / 60) + " min");
    const auto name = library.name() + (library.edited() ? "  (edited)" : "");
    if (preset.getButtonText() != name) preset.setButtonText (name);
    purpose.setText (styles[(size_t) juce::jlimit (0, (int) styles.size() - 1, (int) processor.value ("style"))].purpose, juce::dontSendNotification);
    sideA.setToggleState (processor.side() == 0, juce::dontSendNotification);
    sideB.setToggleState (processor.side() == 1, juce::dontSendNotification);
    undo.setEnabled (processor.undo.canUndo());
    redo.setEnabled (processor.undo.canRedo());
}

void CompressorEditor::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (Colour (0xff1b1d2f), 0, 0, Skin::panel, 0, 54, false));
    g.fillRect (0, 0, getWidth(), 54);
    g.setColour (Skin::night);
    g.fillRect (0, display.getBottom(), getWidth(), dock.getY() - display.getBottom());
    g.setGradientFill (juce::ColourGradient (Colour (0xff191b2c), 0, (float) dock.getY(), Colour (0xff10121d), 0, (float) dock.getBottom(), false));
    g.fillRect (dock);
    g.setColour (Skin::rim.withAlpha (0.8f));
    g.fillRect (0, 53, getWidth(), 1);
    g.fillRect (dock.withHeight (1));
}

void CompressorEditor::resized()
{
    auto area = getLocalBounds();
    auto bar = area.removeFromTop (54).reduced (14, 11);
    title.setBounds (bar.withWidth (title.idealWidth()));
    const auto right = [&] (juce::Component& c, int wide, int gap) { c.setBounds (bar.removeFromRight (wide)); bar.removeFromRight (gap); };
    right (bypass, 34, 12);
    right (sideB, 30, 4);
    right (sideA, 30, 12);
    right (redo, 34, 4);
    right (undo, 34, 12);
    auto centre = juce::Rectangle<int> (320, 32).withCentre ({ getWidth() / 2 + 20, 27 });
    back.setBounds (centre.removeFromLeft (32));
    next.setBounds (centre.removeFromRight (32));
    preset.setBounds (centre.reduced (4, 0));
    dock = area.removeFromBottom (152);
    auto strip = area.removeFromBottom (38).reduced (18, 5);
    for (auto [b, wide] : { std::pair { &pages[0], 92 }, std::pair { &pages[1], 92 }, std::pair { &pages[2], 124 } })
    {
        b->setBounds (strip.removeFromLeft (wide));
        strip.removeFromLeft (6);
    }
    span.setBounds (strip.removeFromRight (60));
    strip.removeFromRight (6);
    overlay.setBounds (strip.removeFromRight (84));
    levels.setBounds (area.removeFromRight (228));
    display.setBounds (area);

    for (int page = 0; page < 3; ++page)
    {
        auto d = dock.reduced (18, 16);
        auto left = d.removeFromLeft (170), end = d.removeFromRight (page == 1 ? 0 : 124);
        d.removeFromLeft (12);
        const auto stack = [] (juce::Rectangle<int>& column, juce::Component& c) { c.setBounds (column.removeFromTop (34)); column.removeFromTop (9); };
        if (page == 0)
        {
            stack (left, boxes[0].box);
            purpose.setBounds (left.expanded (4, 0));
            end.removeFromTop (20);
            stack (end, flags[0].button);
            stack (end, flags[1].button);
        }
        else if (page == 1)
        {
            stack (left, boxes[1].box);
            stack (left, boxes[2].box);
            flags[2].button.setBounds (left.removeFromTop (34));
        }
        else
        {
            stack (left, boxes[4].box);
            stack (left, boxes[5].box);
            flags[3].button.setBounds (left.removeFromTop (34));
            end.removeFromTop (20);
            stack (end, flags[4].button);
            stack (end, flags[5].button);
        }
        int count = page == 1 ? 1 : 0;
        for (auto& k : knobs) count += k->page == page;
        const int each = juce::jmin (120, d.getWidth() / count);
        auto row = d.withSizeKeepingCentre (each * count, d.getHeight());
        for (auto& k : knobs)
        {
            if (k->page != page) continue;
            if (juce::StringRef (k->id) == juce::StringRef ("shift")) boxes[3].box.setBounds (row.removeFromLeft (each).withSizeKeepingCentre (juce::jmin (each - 4, 92), 34));
            auto r = row.removeFromLeft (each).reduced (0, 4);
            k->label.setBounds (r.removeFromTop (18));
            k->slider.setBounds (r);
        }
    }
}
