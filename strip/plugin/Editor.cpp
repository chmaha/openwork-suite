#include "Editor.h"

using namespace openwork::strip;
using juce::Colour;

// Knobs, buttons and lists of the desk

void DeskSkin::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float at, float, float, juce::Slider& s)
{
    constexpr float from = -0.75f * juce::MathConstants<float>::pi, sweep = 1.5f * juce::MathConstants<float>::pi;
    const auto c = juce::Rectangle<int> (x, y, w, h).toFloat().getCentre().translated (0, 1);
    const float size = (float) juce::jmin (w, h), r = size * 0.32f, fade = s.isEnabled() ? 1.0f : 0.4f;
    auto tint = s.findColour (juce::Slider::rotarySliderFillColourId);
    if (s.isMouseOverOrDragging()) tint = tint.brighter (0.18f);
    for (int i = 0; i < 11; ++i)
    {
        const float a = from + sweep * (float) i / 10;
        const bool big = i % 5 == 0;
        g.setColour (Colour (big ? 0xffe4e5ee : 0xff8d90a6).withMultipliedAlpha (fade));
        g.drawLine ({ c.getPointOnCircumference (r * 1.24f, a), c.getPointOnCircumference (r * (big ? 1.48f : 1.38f), a) }, big ? 1.5f : 1.0f);
    }
    const auto disc = [&] (float radius) { return juce::Rectangle<float> (2 * radius, 2 * radius).withCentre (c); };
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (disc (r * 1.1f).translated (0, r * 0.14f));
    g.setColour (Colour (0xff14161f));
    g.fillEllipse (disc (r * 1.08f));
    g.setColour (Colour (0xff282b39));
    g.fillEllipse (disc (r));
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    for (int i = 0; i < 18; ++i) g.fillEllipse (juce::Rectangle<float> (3, 3).withCentre (c.getPointOnCircumference (r, (float) i / 18 * juce::MathConstants<float>::twoPi + sweep * at)));
    const auto cap = disc (r * 0.7f);
    g.setGradientFill (juce::ColourGradient (tint.withMultipliedBrightness (1.02f).withMultipliedAlpha (fade), c.x - r * 0.2f, cap.getY(), tint.withMultipliedBrightness (0.55f).withMultipliedAlpha (fade), c.x + r * 0.2f, cap.getBottom(), false));
    g.fillEllipse (cap);
    g.setColour (juce::Colours::white.withAlpha (0.16f * fade));
    g.drawEllipse (cap.reduced (0.5f), 1);
    if (const float level = s.getProperties().getWithDefault ("level", 0.0f); level > 0.004f)
    {
        juce::Path p;
        p.addCentredArc (c.x, c.y, r * 1.16f, r * 1.16f, 0, from, from + sweep * level, true);
        g.setColour (glass (3).withMultipliedAlpha (fade));
        g.strokePath (p, juce::PathStrokeType (1.8f));
    }
    juce::Path mark;
    mark.startNewSubPath (c.getPointOnCircumference (r * 0.25f, from + sweep * at));
    mark.lineTo (c.getPointOnCircumference (r * 1.06f, from + sweep * at));
    g.setColour (juce::Colours::white.withMultipliedAlpha (fade));
    g.strokePath (mark, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void DeskSkin::drawButtonBackground (juce::Graphics& g, juce::Button& b, const Colour&, bool over, bool down)
{
    const auto area = b.getLocalBounds().toFloat().reduced (1);
    const bool in = b.getToggleState() || down;
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (area.translated (0, in ? 0.0f : 1.0f), 4);
    const Colour top (in ? 0xff2b2e3d : over ? 0xff545870 : 0xff4a4e63), low (in ? 0xff35384a : over ? 0xff404457 : 0xff373a4b);
    g.setGradientFill (juce::ColourGradient (top, 0, area.getY(), low, 0, area.getBottom(), false));
    g.fillRoundedRectangle (area.withTrimmedBottom (in ? 0.0f : 1.0f), 4);
    g.setColour (in ? juce::Colours::black.withAlpha (0.35f) : juce::Colours::white.withAlpha (0.16f));
    g.fillRect (area.getX() + 3, area.getY() + (in ? 0.0f : 0.5f), area.getWidth() - 6, 1.0f);
}

void DeskSkin::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool over, bool)
{
    const bool on = b.getToggleState();
    const auto tint = b.findColour (juce::TextButton::buttonOnColourId);
    auto area = b.getLocalBounds().toFloat().reduced (5, 0);
    const auto lamp = juce::Rectangle<float> (6, 6).withCentre ({ area.getX() + 4, area.getCentreY() });
    if (on)
    {
        g.setColour (tint.withAlpha (0.3f));
        g.fillEllipse (lamp.expanded (3));
    }
    g.setColour (on ? tint : Colour (0xff1b1d28));
    g.fillEllipse (lamp);
    g.setColour (on || over ? ivory : Colour (0xffc9cbdd));
    g.setFont (font (12, bold));
    g.drawText (b.getButtonText(), area.withTrimmedLeft (11), juce::Justification::centredLeft, false);
}

void DeskSkin::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto area = juce::Rectangle<int> (w, h).toFloat().reduced (1);
    g.setColour (Colour (box.isMouseOver (true) ? 0xff171922 : 0xff0d0e16));
    g.fillRoundedRectangle (area, 4);
    g.setColour (juce::Colours::white.withAlpha (0.09f));
    g.drawRoundedRectangle (area, 4, 1);
    juce::Path arrow;
    arrow.startNewSubPath ((float) w - 16, (float) h / 2 - 2);
    arrow.lineTo ((float) w - 12, (float) h / 2 + 2);
    arrow.lineTo ((float) w - 8, (float) h / 2 - 2);
    g.setColour (muted);
    g.strokePath (arrow, juce::PathStrokeType (1.5f));
}

void DeskSkin::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (4, 0, box.getWidth() - 20, box.getHeight());
    label.setFont (font (12.5f));
}

juce::Slider::SliderLayout DeskSkin::getSliderLayout (juce::Slider& s)
{
    auto l = Skin::getSliderLayout (s);
    l.textBoxBounds = l.textBoxBounds.withSizeKeepingCentre (juce::jmin (66, l.textBoxBounds.getWidth()), 19);
    return l;
}

// Curve

static Colour bandTint (int which) { return which < 2 ? Skin::muted : Skin::glass (std::array { 1, 2, 0, 3, 4 }[(size_t) which - 2]); }

Curve::Curve (StripProcessor& p) : processor (p) { setTooltip ("Drag a dot to set frequency and gain. The wheel changes its width. Double-click sets the gain back to zero"); }

juce::String Curve::along (int which) const { return which == 0 ? "lowcut" : which == 1 ? "highcut" : "b" + juce::String (which - 1) + "_freq"; }
juce::String Curve::up (int which) const { return which < 2 ? "peak" : "b" + juce::String (which - 1) + "_gain"; }
bool Curve::shows (int which) const { return processor.on ("eq") && processor.on (which == 0 ? "lowon" : which == 1 ? "highon" : "b" + juce::String (which - 1) + "_on"); }

juce::Point<float> Curve::grip (int which) const
{
    const auto a = getLocalBounds().toFloat();
    return { juce::jlimit (8.0f, a.getWidth() - 8, heard.toX (a, processor.value (along (which)))), which < 2 ? toY (processor.value ("peak") * 0.12) : toY (processor.value (up (which))) };
}

int Curve::grabAt (juce::Point<float> p) const
{
    int best = -1;
    float near = 15;
    for (int i = 0; i < grips; ++i)
        if (shows (i))
            if (const float d = p.getDistanceFrom (grip (i)); d < near) { near = d; best = i; }
    return best;
}

void Curve::mouseMove (const juce::MouseEvent& e)
{
    over = grabAt (e.position);
    setMouseCursor (over >= 0 ? juce::MouseCursor::UpDownLeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void Curve::gesture (bool begins)
{
    if (held < 0) return;
    for (const auto& id : { along (held), up (held) })
        if (auto* p = processor.tree.getParameter (id)) begins ? p->beginChangeGesture() : p->endChangeGesture();
}

void Curve::mouseDown (const juce::MouseEvent& e)
{
    held = grabAt (e.position);
    if (held < 0) return;
    processor.undo.beginNewTransaction();
    gesture (true);
    from = grip (held);
    across = from.x - e.position.x;
    high = from.y - e.position.y;
}

void Curve::mouseDrag (const juce::MouseEvent& e)
{
    if (held < 0) return;
    const auto a = getLocalBounds().toFloat();
    const auto fit = [this] (const juce::String& id, double v) { const auto& r = processor.tree.getParameterRange (id); processor.put (id, juce::jlimit (r.start, r.end, (float) v)); };
    fit (along (held), heard.toHz (a, e.position.x + across));
    const double db = (0.5 - (e.position.y + high) / a.getHeight()) * 40;
    fit (up (held), held < 2 ? db / 0.12 : db);
}

void Curve::mouseUp (const juce::MouseEvent&) { gesture (false); held = -1; }
void Curve::mouseDoubleClick (const juce::MouseEvent& e) { if (const int i = grabAt (e.position); i >= 0) processor.press (up (i), 0); }

void Curve::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int i = grabAt (e.position);
    if (i < 3 || i > 5) return;
    const auto id = "b" + juce::String (i - 1) + "_q";
    processor.put (id, juce::jlimit (0.4f, 6.0f, processor.value (id) * std::exp ((w.isReversed ? -w.deltaY : w.deltaY) * 0.8f)));
}

void Curve::advance (double passed)
{
    heard.advance (processor.after, passed);
    const auto e = processor.settings().eq;
    if (e == drawn && juce::exactlyEqual (drawnRate, processor.rate())) return;
    drawn = e;
    drawnRate = processor.rate();
    const auto all = curves (e, 0);
    const juce::Rectangle<float> a (0, 0, points - 1, 1);
    whole.fill (0);
    for (size_t b = 0; b < all.size(); ++b)
    {
        auto band = all[b];
        const bool worn = b < 2 && e.vintage;
        if (worn) { band.on = b == 0 ? e.lowOn : e.highOn; band.order = 2; }
        const auto d = band.on ? openwork::eq::design (band.shape, band.order, band.frequency, band.gain, band.q, drawnRate) : openwork::eq::Design();
        for (int i = 0; i < points; ++i)
        {
            const double hz = heard.toHz (a, (float) i);
            part[b][(size_t) i] = ! band.on ? 0.0f : (float) (10 * std::log10 (openwork::eq::digitalPower (d, 2 * juce::MathConstants<double>::pi * juce::jmin (hz / drawnRate, 0.4999)) + 1e-12));
            whole[(size_t) i] += part[b][(size_t) i];
        }
    }
}

void Curve::draw (juce::Graphics& g, juce::Rectangle<float> a, float)
{
    g.setGradientFill (juce::ColourGradient (Skin::dusk, 0, 0, Skin::night, 0, a.getBottom(), false));
    g.fillRect (a);
    heard.grid (g, a);
    g.setFont (Skin::font (12));
    for (int db : { -12, 0, 12 })
    {
        g.setColour (Skin::rim.withAlpha (db == 0 ? 0.9f : 0.5f));
        g.fillRect (0.0f, toY (db), a.getWidth(), 1.0f);
        g.setColour (Skin::faint);
        g.drawText ((db > 0 ? "+" : "") + juce::String (db), juce::Rectangle<float> (a.getRight() - 34, toY (db) - 16, 28, 14), juce::Justification::right);
    }
    g.setColour (Skin::glass (4).withAlpha (0.2f));
    g.fillPath (heard.path (a, processor.rate(), true));
    const bool in = processor.on ("eq");
    const auto line = [&] (const std::array<float, points>& v)
    {
        juce::Path p;
        for (int i = 0; i < points; ++i)
        {
            const juce::Point<float> at (a.getWidth() * (float) i / (points - 1), juce::jlimit (-10.0f, a.getHeight() + 10, toY (in ? v[(size_t) i] : 0)));
            if (i == 0) p.startNewSubPath (at);
            else p.lineTo (at);
        }
        return p;
    };
    if (in)
        for (size_t b = 2; b < part.size(); ++b)
        {
            auto p = line (part[b]);
            p.lineTo (a.getWidth(), toY (0));
            p.lineTo (0, toY (0));
            p.closeSubPath();
            g.setColour (bandTint ((int) b).withAlpha (0.22f));
            g.fillPath (p);
        }
    const auto all = line (whole);
    g.setColour (Skin::ivory.withAlpha (0.1f));
    g.strokePath (all, juce::PathStrokeType (6, juce::PathStrokeType::curved));
    g.setColour (Skin::ivory.withAlpha (in ? 1.0f : 0.4f));
    g.strokePath (all, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved));
    for (int i = 0; i < grips; ++i)
        if (shows (i))
        {
            const auto dot = juce::Rectangle<float> (13, 13).withCentre (grip (i));
            g.setColour (Skin::night);
            g.fillEllipse (dot);
            g.setColour (over == i || held == i ? Skin::ivory : bandTint (i));
            g.drawEllipse (dot.reduced (1), 2.4f);
        }
}

// Needle meters and loudness

Needles::Needles (StripProcessor& p) : processor (p)
{
    for (auto& s : swing) s.prepare (1000);
    addAndMakeVisible (match);
    match.setTooltip ("Sets the output so the strip is as loud as the sound going in");
    match.onClick = [this] { processor.match(); };
    setTooltip ("On the needles 0 VU is -18 dBFS. On a surround track each shows the loudest speaker on its side, and the centre counts for both. Click to start the loudness numbers again");
}

void Needles::mouseDown (const juce::MouseEvent&) { processor.restartMeters(); }

void Needles::refresh (double passed, float gate, float comp)
{
    const bool reduces = processor.view ("needles", 0) == 1;
    std::array<float, 2> now;
    for (size_t c = 0; c < 2; ++c) now[c] = reduces ? (c == 0 ? gate : comp) : processor.needle[c].load();
    bool turned = false;
    for (size_t c = 0; c < 2; ++c)
    {
        const float to = juce::jlimit (reduces ? 0.0f : -40.0f, reduces ? 20.0f : 4.0f, now[c]);
        for (int i = 0, steps = juce::roundToInt (passed * 1000); reduces && i < steps; ++i) swing[c].add (to);
        const float next = reduces ? (float) swing[c].at() : to;
        turned = turned || std::abs (next - at[c]) > 0.02f;
        at[c] = next;
    }
    told += passed;
    if (told > 0.2)
    {
        told = 0;
        const auto write = [] (float v) { return v > -70 ? juce::String (v, 1) : juce::String ("-"); };
        const std::array<juce::String, 3> next { write (processor.loudIn.whole), write (processor.loudOut.whole), write (juce::Decibels::gainToDecibels (processor.highest.load())) };
        turned = turned || next != numbers;
        numbers = next;
        match.setEnabled (processor.canMatch());
    }
    if (turned) repaint();
}

void Needles::meter (juce::Graphics& g, juce::Rectangle<float> a, float value, bool reduces, const juce::String& name) const
{
    const juce::Graphics::ScopedSaveState keep (g);
    g.setColour (Colour (0xff05060a));
    g.fillRoundedRectangle (a.expanded (3), 7);
    juce::Path glass;
    glass.addRoundedRectangle (a, 5);
    g.reduceClipRegion (glass);
    const juce::Point<float> c (a.getCentreX(), a.getBottom() + a.getHeight() * 0.04f);
    const float r = a.getHeight() * 0.68f;
    juce::ColourGradient light (Colour (0xffffe9b4), c.x, a.getBottom(), Colour (0xffd9ad66), c.x, a.getY() - 10, true);
    light.addColour (0.65, Colour (0xfff6d899));
    g.setGradientFill (light);
    g.fillRect (a);
    const Colour ink (0xff2b2418), red (0xffc8322b);
    const auto angle = [reduces] (float v)
    {
        const float p = reduces ? 1 - v / 20 : (std::pow (10.0f, v / 20) - 0.1f) / 1.3125f;
        return juce::degreesToRadians (-43 + 86 * juce::jlimit (-0.05f, 1.05f, p));
    };
    const auto arc = [&] (float from, float to, Colour colour, float width) { juce::Path p; p.addCentredArc (c.x, c.y, r, r, 0, angle (from), angle (to), true); g.setColour (colour); g.strokePath (p, juce::PathStrokeType (width)); };
    if (reduces) arc (20, 0, ink, 1.5f);
    else { arc (-20, 3, ink, 1.5f); arc (0, 3, red, 5); }
    g.setFont (Skin::font (11, Skin::bold));
    for (float v : reduces ? std::vector<float> { 0, 1, 3, 5, 7, 10, 15, 20 } : std::vector<float> { -20, -10, -7, -5, -3, -2, -1, 0, 1, 2, 3 })
    {
        const float t = angle (v);
        g.setColour (! reduces && v > 0 ? red : ink);
        g.drawLine ({ c.getPointOnCircumference (r - 1, t), c.getPointOnCircumference (r + 7, t) }, 1.5f);
        g.drawText (juce::String (juce::roundToInt (std::abs (v))), juce::Rectangle<float> (24, 14).withCentre (c.getPointOnCircumference (r + 16, t)), juce::Justification::centred);
    }
    g.setColour (ink);
    g.setFont (Skin::font (14, Skin::bold));
    g.drawText (reduces ? "Reduction" : "VU", a.withY (a.getY() + a.getHeight() * 0.56f).withHeight (18), juce::Justification::centred);
    g.setFont (Skin::font (11.5f));
    g.drawText (name, a.withY (a.getY() + a.getHeight() * 0.67f).withHeight (15), juce::Justification::centred);
    const float t = angle (value);
    g.setColour (juce::Colours::black.withAlpha (0.2f));
    g.drawLine ({ c.translated (3, 2), c.getPointOnCircumference (r + 4, t).translated (3, 3) }, 3);
    g.setColour (Colour (0xff1a1512));
    g.drawLine ({ c, c.getPointOnCircumference (r + 5, t) }, 1.9f);
    g.fillEllipse (juce::Rectangle<float> (a.getHeight() * 0.4f, a.getHeight() * 0.4f).withCentre (c));
    juce::Path shine;
    shine.addQuadrilateral (a.getX(), a.getY(), a.getX() + a.getWidth() * 0.55f, a.getY(), a.getX() + a.getWidth() * 0.2f, a.getBottom(), a.getX(), a.getBottom());
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.16f), a.getX(), a.getY(), juce::Colours::white.withAlpha (0.03f), a.getX() + a.getWidth() * 0.4f, a.getBottom(), false));
    g.fillPath (shine);
}

void Needles::paint (juce::Graphics& g)
{
    g.fillAll (Colour (0xff12141e));
    const bool reduces = processor.view ("needles", 0) == 1, mono = processor.getMainBusNumOutputChannels() < 2 && ! reduces;
    auto area = getLocalBounds().reduced (14, 13).toFloat();
    area.removeFromRight (162);
    if (mono) meter (g, area.withSizeKeepingCentre (juce::jmin (area.getWidth(), 220.0f), area.getHeight()), at[0], false, "Mono");
    else
    {
        const auto left = area.removeFromLeft (area.getWidth() / 2 - 6);
        area.removeFromLeft (12);
        meter (g, left, at[0], reduces, reduces ? "Gate" : "Left");
        meter (g, area, at[1], reduces, reduces ? "Compressor" : "Right");
    }
    auto text = words();
    text.removeFromBottom (32);
    const int each = text.getHeight() / 3;
    const char* names[] { "Loudness in", "Loudness out", "Highest peak" };
    const char* units[] { "LUFS", "LUFS", "dB" };
    for (int i = 0; i < 3; ++i)
    {
        auto row = text.removeFromTop (each);
        g.setColour (Skin::muted);
        g.setFont (Skin::font (12));
        g.drawText (names[i], row.removeFromTop (15), juce::Justification::left);
        g.setColour (Skin::faint);
        g.drawText (units[i], row, juce::Justification::centredRight);
        g.setColour (Skin::ivory);
        g.setFont (Skin::font (21, Skin::light));
        g.drawText (numbers[(size_t) i], row, juce::Justification::centredLeft);
    }
}

void Lamps::paint (juce::Graphics& g)
{
    constexpr int count = 7;
    auto area = getLocalBounds().toFloat();
    const float each = 14, text = 56, start = (area.getWidth() - each * count - text) / 2;
    for (int i = 0; i < count; ++i)
    {
        const auto lamp = juce::Rectangle<float> (11, 6).withPosition (start + each * (float) i, area.getCentreY() - 3);
        if (i < lit) { g.setColour (tint.withAlpha (0.25f)); g.fillRoundedRectangle (lamp.expanded (2.5f), 4); }
        g.setColour (i < lit ? tint : Colour (0xff14161f));
        g.fillRoundedRectangle (lamp, 2);
    }
    g.setColour (Skin::muted);
    g.setFont (Skin::font (12));
    g.drawText (said, area.withTrimmedLeft (start + each * count + 5), juce::Justification::centredLeft);
}

// Order

void Head::mouseDrag (const juce::MouseEvent& e) { if (std::abs (e.position.x - start) > 6) editor.hover (module, e.position.x + (float) getX()); }
void Head::mouseUp (const juce::MouseEvent& e) { editor.drop (std::abs (e.position.x - start) > 6 ? module : -1, e.position.x + (float) getX()); }

Path::Path (StripProcessor& p) : processor (p) { setTooltip ("The way the sound goes, from top to bottom. Drag a block to move it. Click its lamp to switch it on or off"); }

juce::Rectangle<float> Path::row (int i) const
{
    const auto a = getLocalBounds().toFloat().withTrimmedTop (18);
    const float each = a.getHeight() / modules;
    return { 0, a.getY() + each * (float) i + 1, a.getWidth(), each - 3 };
}

int Path::rowAt (float y) const { return juce::jlimit (0, modules - 1, (int) ((y - 18) / ((float) (getHeight() - 18) / modules))); }

void Path::follow()
{
    const auto o = processor.order();
    const auto s = processor.settings().on;
    if (o == shown && s == on) return;
    shown = o;
    on = s;
    repaint();
}

void Path::block (juce::Graphics& g, juce::Rectangle<float> a, int module, int number, bool lifted) const
{
    const auto tint = StripEditor::tint (module);
    const bool lit = on[(size_t) module];
    g.setColour (lifted ? Colour (0xff4a4e68) : Colour (0xff1c1e2a));
    g.fillRoundedRectangle (a, 4);
    g.setColour (tint.withAlpha (lit ? 0.9f : 0.35f));
    g.fillRoundedRectangle (a.withWidth (4), 2);
    g.setFont (Skin::font (12, Skin::bold));
    g.setColour (Skin::faint);
    g.drawText (juce::String (number), a.withTrimmedLeft (11).withWidth (12), juce::Justification::centredLeft);
    g.setColour (lit ? Skin::ivory : Skin::muted);
    g.drawText (StripEditor::name (module), a.withTrimmedLeft (25), juce::Justification::centredLeft);
    const auto lamp = juce::Rectangle<float> (7, 7).withCentre ({ a.getRight() - 13, a.getCentreY() });
    if (lit) { g.setColour (tint.withAlpha (0.3f)); g.fillEllipse (lamp.expanded (3)); }
    g.setColour (lit ? tint : Colour (0xff3a3d50));
    g.fillEllipse (lamp);
}

void Path::paint (juce::Graphics& g)
{
    g.setColour (Skin::muted);
    g.setFont (Skin::font (12, Skin::bold));
    g.drawText ("Signal path", getLocalBounds().removeFromTop (16), juce::Justification::centredLeft);
    for (int i = 0; i < modules; ++i)
        if (! moving || i != held) block (g, row (i), (int) shown[(size_t) i], i + 1, false);
        else { g.setColour (juce::Colours::black.withAlpha (0.3f)); g.fillRoundedRectangle (row (i), 4); }
    if (! moving) return;
    const int to = rowAt (row (held).getCentreY() + offset);
    if (to != held)
    {
        g.setColour (Skin::ivory);
        g.fillRect (row (to).withY (to > held ? row (to).getBottom() : row (to).getY() - 2).withHeight (2));
    }
    auto lifted = row (held).translated (0, offset);
    lifted.setY (juce::jlimit (18.0f, (float) getHeight() - lifted.getHeight(), lifted.getY()));
    block (g, lifted, (int) shown[(size_t) held], to + 1, true);
}

void Path::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (e.y < 18 ? juce::MouseCursor::NormalCursor : e.x > getWidth() - 26 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::DraggingHandCursor);
}

void Path::mouseDown (const juce::MouseEvent& e) { held = e.y < 18 ? -1 : rowAt (e.position.y); offset = 0; start = e.position.y; moving = false; }

void Path::mouseDrag (const juce::MouseEvent& e)
{
    if (held < 0) return;
    offset = e.position.y - start;
    moving = moving || std::abs (offset) > 4;
    repaint();
}

void Path::mouseUp (const juce::MouseEvent& e)
{
    const int from = std::exchange (held, -1);
    const bool dragged = std::exchange (moving, false);
    repaint();
    if (from < 0) return;
    if (dragged)
    {
        if (const int to = rowAt (row (from).getCentreY() + offset); to != from) processor.arrange (StripEditor::moved (processor.order(), from, to));
        return follow();
    }
    if (e.x <= getWidth() - 26) return;
    const char* ids[] { "console", "gate", "eq", "comp" };
    const auto* id = ids[(int) shown[(size_t) from]];
    processor.press (id, processor.on (id) ? 0 : 1);
    follow();
}

// Editor

const char* StripEditor::name (int module) { const char* names[] { "Console", "Gate", "Equaliser", "Compressor", "Out" }; return names[module]; }
Colour StripEditor::tint (int module) { return Skin::glass (std::array { 5, 4, 3, 1, 6 }[(size_t) module]); }

Order StripEditor::moved (Order o, int from, int to)
{
    const auto m = o[(size_t) from];
    for (int i = from; i < to; ++i) o[(size_t) i] = o[(size_t) i + 1];
    for (int i = from; i > to; --i) o[(size_t) i] = o[(size_t) i - 1];
    o[(size_t) to] = m;
    return o;
}

StripEditor::StripEditor (StripProcessor& p)
    : Frame (p, "A whole mixing desk channel in one place", { "Strip" },
             { { "console", "In", "Switches the console on. It is the sound of the desk itself", 5, 0 },
               { "drive", "Drive", "How hard the sound is pushed into the circuit. The volume stays about the same", 5, 0 },
               { "iron", "Iron", "Adds a transformer. Quiet bass gets a little fuller and loud bass bends. Drive pushes it harder", 8, 0 },
               { "channel", "Channel", "Picks one of 24 channels. Each is a little different, and left and right are never quite equal. Exact is a perfect one", 8, 0 },
               { "hum", "Hum", "Adds the low hum of mains power", 9, 0 }, { "hiss", "Hiss", "Adds the soft noise of old equipment", 9, 0 },
               { "gate", "In", "Switches the gate on. It turns the sound down when it gets quiet", 4, 0 },
               { "gatethreshold", "Threshold", "Below this level the sound is turned down", 4, 0 }, { "gaterange", "Range", "The most it is turned down", 4, 0 },
               { "gateratio", "Ratio", "How fast it falls away below the threshold", 4, 0 }, { "gateattack", "Attack", "Time to open", 4, 0 },
               { "gatehold", "Hold", "Keeps the gate open a little longer", 4, 0 }, { "gaterelease", "Release", "Time to close", 4, 0 },
               { "gateside", "Sidechain", "The gate listens to the sidechain input", 4, 0 },
               { "eq", "In", "Switches the equaliser on", 3, 0 }, { "desk", "Style", "How the equaliser behaves: how wide each move is and how the shelves and filters are shaped", 3, 0 },
               { "lowcut", "Low cut", "Takes away everything below this", 9, 0 }, { "lowon", "In", "Switches the low cut on", 3, 0 },
               { "highcut", "High cut", "Takes away everything above this", 9, 0 }, { "highon", "In", "Switches the high cut on", 3, 0 },
               { "peak", "Peak", "Lifts the sound right where the filters begin to cut", 5, 0 }, { "vintage", "Vintage", "The peak gives way when the sound gets loud, as in old filters", 5, 0 },
               { "b1_gain", "Gain", "Turns the lows up or down", 1, 0 }, { "b1_freq", "Freq", "Where the lows end", 8, 0 }, { "b1_bell", "Bell", "Works around the frequency instead of everything below it", 1, 0 }, { "b1_steep", "Steep", "A sharper bend, with a small dip before it", 1, 0 }, { "b1_on", "In", "Switches this band on", 1, 0 },
               { "b2_gain", "Gain", "Turns the low mids up or down", 2, 0 }, { "b2_freq", "Freq", "Centre of the band", 8, 0 }, { "b2_q", "Q", "Higher is narrower", 9, 0 }, { "b2_on", "In", "Switches this band on", 2, 0 },
               { "b3_gain", "Gain", "Turns the mids up or down", 0, 0 }, { "b3_freq", "Freq", "Centre of the band", 8, 0 }, { "b3_q", "Q", "Higher is narrower", 9, 0 }, { "b3_on", "In", "Switches this band on", 0, 0 },
               { "b4_gain", "Gain", "Turns the high mids up or down", 3, 0 }, { "b4_freq", "Freq", "Centre of the band", 8, 0 }, { "b4_q", "Q", "Higher is narrower", 9, 0 }, { "b4_on", "In", "Switches this band on", 3, 0 },
               { "b5_gain", "Gain", "Turns the highs up or down", 4, 0 }, { "b5_freq", "Freq", "Where the highs begin", 8, 0 }, { "b5_bell", "Bell", "Works around the frequency instead of everything above it", 4, 0 }, { "b5_steep", "Steep", "A sharper bend, with a small dip before it", 4, 0 }, { "b5_on", "In", "Switches this band on", 4, 0 },
               { "comp", "In", "Switches the compressor on. It turns the sound down when it gets loud", 1, 0 },
               { "compthreshold", "Threshold", "Above this level the sound is turned down", 1, 0 }, { "compratio", "Ratio", "How much it is turned down", 1, 0 },
               { "compattack", "Attack", "Time to turn down", 1, 0 }, { "comprelease", "Release", "Time to come back", 1, 0 },
               { "compknee", "Knee", "How gently it begins at the threshold", 1, 0 }, { "complow", "Key low cut", "The compressor ignores the sound below this", 1, 0 },
               { "compmakeup", "Make-up", "Turns the sound up again afterwards", 1, 0 }, { "compmix", "Mix", "Mixes in the sound from before the compressor", 1, 0 },
               { "way", "Detection", "Peak follows every peak. Average is smoother. Feedback listens to its own output, for a relaxed sound", 1, 0 },
               { "compauto", "Auto", "Attack and release adapt to the sound", 1, 0 }, { "compside", "Sidechain", "The compressor listens to the sidechain input", 1, 0 },
               { "input", "Input", "Level coming in, before everything else. Hold Alt to turn the output the other way", 2, 0 }, { "output", "Output", "Level going out", 2, 0 },
               { "stage", "Output stage", "The last amplifier in the desk. Clean adds nothing", 2, 0 }, { "push", "Push", "How hard the sound is pushed into the output stage. The volume stays about the same", 2, 0 },
               { "width", "Width", "0 % is mono, 200 % is extra wide", 6, 0 }, { "balance", "Balance", "Turns down the left or right side. Centre speakers stay as they are", 6, 0 },
               { "flip", "Flip polarity", "Turns the wave upside down", 6, 0 } },
             true, false),
      curve (p), needles (p), path (p), heads { Head { *this, 0 }, Head { *this, 1 }, Head { *this, 2 }, Head { *this, 3 } }, processor (p)
{
    levels.setVisible (false);
    add (curve);
    addAndMakeVisible (needles);
    addAndMakeVisible (path);
    for (auto& h : heads) addAndMakeVisible (h);
    const char* names[] { "Op-amp", "Discrete", "FET", "Valve", "Tape" };
    const char* sounds[] { "The cleanest. Bends late and evenly", "Clean when quiet, warm when pushed", "Rich and forward, even at low drive", "Soft and full, mostly even harmonics", "Rounds off peaks, highs first" };
    for (int i = 0; i < 5; ++i)
    {
        auto* t = circuits.add (new Tool (names[i]));
        t->setTooltip (sounds[i]);
        t->setColour (juce::TextButton::buttonOnColourId, tint (0));
        t->onClick = [this, i] { processor.press ("circuit", (float) i); follow(); };
        t->setLookAndFeel (&desk);
        addAndMakeVisible (t);
    }
    reduction.onClick = [this] { base.show ("needles", 1 - base.view ("needles", 0)); follow(); needles.repaint(); };
    reduction.setColour (juce::TextButton::buttonOnColourId, tint (4));
    reduction.setLookAndFeel (&desk);
    addAndMakeVisible (reduction);
    reduction.setTooltip ("The needles show how much the gate and the compressor turn down, instead of the level going out");
    warmth.tint = tint (0);
    closing.tint = tint (1);
    squeezing.tint = tint (3);
    for (auto* l : { &warmth, &closing, &squeezing }) addAndMakeVisible (*l);
    for (auto* c : getChildren())
        if (auto* s = dynamic_cast<Dial*> (c))
        {
            const auto id = s->getTitle();
            if (id == "Freq" || id == "Iron" || id == "Channel") s->setColour (juce::Slider::rotarySliderFillColourId, Colour (0xffcfd2e0));
            if (id == "Q" || id == "Hum" || id == "Hiss" || id == "Low cut" || id == "High cut") s->setColour (juce::Slider::rotarySliderFillColourId, Colour (0xff5b6079));
            s->setLookAndFeel (&desk);
            s->setColour (juce::Slider::textBoxBackgroundColourId, Colour (0xff0b0c13));
        }
        else if (auto* t = dynamic_cast<Tool*> (c); t != nullptr && t->getClickingTogglesState() && t->getTitle() != "Bypass") t->setLookAndFeel (&desk);
        else if (auto* b = dynamic_cast<juce::ComboBox*> (c)) b->setLookAndFeel (&desk);
    if (auto* list = dynamic_cast<Choice*> (&control ("desk")))
        list->more = [this] (juce::PopupMenu& m) { m.addSeparator(); m.addItem (desks[(size_t) processor.pick ("desk")].purpose, false, false, nullptr); };
    trade ("input", "output");
    shown = processor.order();
    begin (1360, 812, 1240, 744);
}

StripEditor::~StripEditor()
{
    end();
    for (auto* c : getChildren()) if (&c->getLookAndFeel() == &desk) c->setLookAndFeel (nullptr);
}

bool StripEditor::arrange (juce::Rectangle<int> area)
{
    const float fx = (float) area.getWidth() / 1360, fy = (float) area.getHeight() / 758;
    dock = {};
    notes.setBounds ({});
    auto bridge = area.removeFromTop (juce::roundToInt (196 * fy));
    bridge.removeFromBottom (3);
    needles.setBounds (bridge.removeFromRight (juce::roundToInt (610 * fx)));
    curve.setBounds (bridge);
    bench = area;
    const std::array<int, modules + 1> wide { 186, 182, 562, 186, 184 };
    float x = 12;
    std::array<int, modules + 1> turn { (int) shown[0], (int) shown[1], (int) shown[2], (int) shown[3], modules };
    for (int m : turn)
    {
        const float w = (float) wide[(size_t) m];
        sections[(size_t) m] = juce::Rectangle<float> (x * fx, (float) area.getY() + 12 * fy, w * fx, 538 * fy).toNearestInt();
        x += w + 9;
    }
    titles.clear();
    lines.clear();
    juce::Point<int> home;
    const auto at = [&] (float px, float py, float w, float h) { return juce::Rectangle<float> ((float) home.x + px * fx, (float) home.y + py * fy, w * fx, h * fy).toNearestInt(); };
    const auto button = [&] (float px, float py, float w) { const auto r = at (px, py, w, 24); return r.withSizeKeepingCentre (r.getWidth(), 24); };
    const auto into = [&] (int m) { home = sections[(size_t) m].getPosition(); };
    const auto inside = [&] (int m, const char* id) { const auto s = sections[(size_t) m]; set (id, { s.getRight() - 54, s.getY() + 6, 44, 24 }); if (m < modules) heads[(size_t) m].setBounds (s.withHeight (36).withTrimmedRight (m == 2 ? 170 : 58)); };

    into (0);
    inside (0, "console");
    for (int i = 0; i < 5; ++i) circuits[i]->setBounds (i < 3 ? button (std::array { 4.0f, 70.0f, 138.0f }[(size_t) i], 41, std::array { 65.0f, 67.0f, 45.0f }[(size_t) i]) : button (i == 3 ? 5.0f : 95.0f, 70, 86));
    set ("drive", at (33, 104, 120, 152));
    warmth.setBounds (at (6, 262, 174, 20));
    set ("iron", at (7, 296, 86, 106));
    set ("channel", at (93, 296, 86, 106));
    set ("hum", at (7, 412, 86, 106));
    set ("hiss", at (93, 412, 86, 106));

    into (1);
    inside (1, "gate");
    closing.setBounds (at (6, 41, 170, 20));
    const char* gates[][2] { { "gatethreshold", "gaterange" }, { "gateratio", "gateattack" }, { "gatehold", "gaterelease" } };
    for (int r = 0; r < 3; ++r) for (int c = 0; c < 2; ++c) set (gates[r][c], at (5 + 86 * (float) c, 66 + 118 * (float) r, 86, 106));
    set ("gateside", button (10, 502, 162));

    into (2);
    inside (2, "eq");
    set ("desk", { sections[2].getRight() - 164, sections[2].getY() + 6, 104, 24 });
    titles.push_back ({ at (9, 40, 90, 18), -1 });
    set ("lowcut", at (11, 58, 86, 106));
    set ("lowon", button (31, 167, 46));
    set ("highcut", at (11, 202, 86, 106));
    set ("highon", button (31, 311, 46));
    set ("peak", at (11, 346, 86, 106));
    set ("vintage", button (15, 502, 78));
    static const char* ids[][5] { { "b1_gain", "b1_freq", "b1_bell", "b1_steep", "b1_on" }, { "b2_gain", "b2_freq", "b2_q", "", "b2_on" }, { "b3_gain", "b3_freq", "b3_q", "", "b3_on" }, { "b4_gain", "b4_freq", "b4_q", "", "b4_on" }, { "b5_gain", "b5_freq", "b5_bell", "b5_steep", "b5_on" } };
    for (int i = 0; i < tones; ++i)
    {
        const float left = 101 + 91 * (float) i;
        lines.push_back ((float) at (left - 1, 0, 1, 1).getX());
        titles.push_back ({ at (left, 40, 90, 18), i });
        const auto& id = ids[i];
        set (id[0], at (left + 1, 58, 88, 122));
        set (id[1], at (left + 2, 202, 86, 106));
        if (id[3][0] == 0) set (id[2], at (left + 2, 346, 86, 106));
        else { set (id[2], button (left + 9, 366, 72)); set (id[3], button (left + 9, 397, 72)); }
        set (id[4], button (left + 22, 502, 46));
    }

    into (3);
    inside (3, "comp");
    squeezing.setBounds (at (6, 41, 174, 20));
    const char* comps[][2] { { "compthreshold", "compratio" }, { "compattack", "comprelease" }, { "compknee", "complow" }, { "compmakeup", "compmix" } };
    for (int r = 0; r < 4; ++r) for (int c = 0; c < 2; ++c) set (comps[r][c], at (7 + 86 * (float) c, 62 + 101 * (float) r, 86, 98));
    set ("way", button (10, 471, 166));
    set ("compauto", button (10, 502, 66));
    set ("compside", button (81, 502, 95));

    into (4);
    set ("input", at (6, 42, 86, 104));
    set ("output", at (92, 42, 86, 104));
    set ("width", at (6, 151, 86, 98));
    set ("balance", at (92, 151, 86, 98));
    stageTitle = at (10, 268, 84, 18);
    set ("stage", button (10, 290, 82));
    set ("push", at (92, 254, 86, 98));
    path.setBounds (at (10, 358, 164, 106));
    set ("flip", button (10, 471, 164));
    reduction.setBounds (button (10, 502, 164));
    return true;
}

void StripEditor::follow()
{
    if (const auto o = processor.order(); o != shown)
    {
        shown = o;
        resized();
        repaint();
    }
    for (int i = 0; i < circuits.size(); ++i) circuits[i]->setToggleState (processor.pick ("circuit") == i, juce::dontSendNotification);
    const bool reduces = base.view ("needles", 0) == 1;
    reduction.setToggleState (reduces, juce::dontSendNotification);
    for (const char* id : { "width", "balance" }) enable (id, ! alone());
    const auto dim = [this] (std::initializer_list<const char*> ids, bool lit) { for (const char* id : ids) if (auto& c = control (id); std::abs (c.getAlpha() - (lit ? 1.0f : 0.5f)) > 0.01f) c.setAlpha (lit ? 1.0f : 0.5f); };
    const bool console = base.on ("console"), eq = base.on ("eq");
    dim ({ "drive", "iron", "channel", "hum", "hiss" }, console);
    for (auto* t : circuits) t->setAlpha (console ? 1.0f : 0.5f);
    dim ({ "gatethreshold", "gaterange", "gateratio", "gateattack", "gatehold", "gaterelease", "gateside" }, base.on ("gate"));
    dim ({ "compthreshold", "compratio", "compattack", "comprelease", "compknee", "complow", "compmakeup", "compmix", "way", "compauto", "compside" }, base.on ("comp"));
    dim ({ "push" }, processor.pick ("stage") != 0);
    dim ({ "lowcut" }, eq && base.on ("lowon"));
    dim ({ "highcut" }, eq && base.on ("highon"));
    dim ({ "peak", "vintage" }, eq && (base.on ("lowon") || base.on ("highon")));
    dim ({ "b1_gain", "b1_freq", "b1_bell", "b1_steep" }, eq && base.on ("b1_on"));
    dim ({ "b2_gain", "b2_freq", "b2_q" }, eq && base.on ("b2_on"));
    dim ({ "b3_gain", "b3_freq", "b3_q" }, eq && base.on ("b3_on"));
    dim ({ "b4_gain", "b4_freq", "b4_q" }, eq && base.on ("b4_on"));
    dim ({ "b5_gain", "b5_freq", "b5_bell", "b5_steep" }, eq && base.on ("b5_on"));
    path.follow();
}

void StripEditor::moved (double passed)
{
    const auto settle = [passed] (Fall& f, std::atomic<float>& from)
    {
        const float fresh = from.exchange (-1);
        f.idle = fresh < 0 ? f.idle + passed : 0;
        if (fresh >= 0) f.goal = fresh;
        else if (f.idle > 0.3) f.goal = 0;
        f.now = f.goal > f.now ? f.goal : f.now + (f.goal - f.now) * (float) (1 - std::exp (-passed / 0.12));
        return f.now;
    };
    const float gateNow = settle (gateFall, processor.gateDown), compNow = settle (compFall, processor.compDown);
    needles.refresh (passed, gateNow, compNow);
    const auto count = [] (float down) { int n = 0; for (float step : { 0.5f, 2.0f, 4.0f, 7.0f, 11.0f, 16.0f, 24.0f }) n += down >= step ? 1 : 0; return n; };
    const auto write = [] (float down) { return down < 0.05f ? juce::String ("0 dB") : "-" + (down < 9.95f ? juce::String (down, 1) : juce::String (juce::roundToInt (down))) + " dB"; };
    closing.light (count (gateNow), write (gateNow));
    squeezing.light (count (compNow), write (compNow));
    const float hot = juce::Decibels::gainToDecibels (processor.heat.load(), -100.0f);
    warmth.light (juce::jlimit (0, 7, juce::roundToInt ((hot + 30) / 5)), word.follow (hot, passed));
}

void StripEditor::hover (int module, float x)
{
    int now = -1;
    for (int i = 0; i < modules; ++i) if (const auto s = sections[(size_t) shown[(size_t) i]]; x >= (float) s.getX() && x < (float) s.getRight()) now = i;
    if (now >= 0 && (int) shown[(size_t) now] == module) now = -1;
    if (std::exchange (target, now) != now) repaint (bench);
}

void StripEditor::drop (int module, float x)
{
    if (module >= 0) hover (module, x);
    const int to = std::exchange (target, -1);
    repaint (bench);
    if (module < 0 || to < 0) return;
    const int from = (int) std::distance (shown.begin(), std::find (shown.begin(), shown.end(), (Module) module));
    processor.arrange (moved (shown, from, to));
    follow();
}

void StripEditor::paint (juce::Graphics& g)
{
    Frame::paint (g);
    const auto b = bench.toFloat();
    g.setColour (Colour (0xff06070c));
    g.fillRect (b.withY (b.getY() - 3).withHeight (3));
    juce::ColourGradient metal (Colour (0xff2a2d3d), 0, b.getY(), Colour (0xff191b26), 0, b.getBottom(), false);
    metal.addColour (0.55, Colour (0xff20222f));
    g.setGradientFill (metal);
    g.fillRect (b);
    g.setColour (juce::Colours::white.withAlpha (0.015f));
    for (float x = 0; x < b.getWidth(); x += 3) g.fillRect (x, b.getY(), 1.0f, b.getHeight());
    for (int m = 0; m <= modules; ++m)
    {
        const auto s = sections[(size_t) m].toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.4f));
        g.fillRoundedRectangle (s.translated (0, 2).expanded (1), 7);
        g.setGradientFill (juce::ColourGradient (Colour (0xff323546), 0, s.getY(), Colour (0xff282b39), 0, s.getBottom(), false));
        g.fillRoundedRectangle (s, 6);
        juce::Path top;
        top.addRoundedRectangle (s.getX(), s.getY(), s.getWidth(), 36, 6, 6, true, true, false, false);
        g.setColour (juce::Colours::black.withAlpha (0.32f));
        g.fillPath (top);
        g.setColour (Skin::ivory);
        g.setFont (Skin::font (14, Skin::bold));
        g.drawText (name (m), s.withHeight (36).withTrimmedLeft (11), juce::Justification::centredLeft);
    }
    const auto eq = sections[2].toFloat();
    for (float x : lines)
    {
        g.setColour (juce::Colours::black.withAlpha (0.4f));
        g.fillRect (x, eq.getY() + 40, 1.0f, eq.getHeight() - 48);
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.fillRect (x + 1, eq.getY() + 40, 1.0f, eq.getHeight() - 48);
    }
    g.setFont (Skin::font (12.5f, Skin::bold));
    const char* names[] { "Low", "Low mid", "Mid", "High mid", "High" };
    for (const auto& [area, band] : titles)
    {
        g.setColour (band < 0 ? Skin::muted : bandTint (band + 2));
        g.drawText (band < 0 ? "Filters" : names[band], area, juce::Justification::centred);
    }
    g.setColour (Skin::muted);
    g.setFont (Skin::font (12, Skin::bold));
    g.drawText ("Output stage", stageTitle, juce::Justification::centredLeft);
    if (target >= 0)
    {
        g.setColour (Skin::ivory);
        g.drawRoundedRectangle (sections[(size_t) shown[(size_t) target]].toFloat().expanded (2), 7, 2.5f);
    }
}
