#include "Fft.h"
#include "Frame.h"

using juce::Colour;

static float decibels (float x) { return juce::Decibels::gainToDecibels (x, -100.0f); }

// Levels

Levels::Levels (Base& b, bool c) : base (b), showsChange (c)
{
    setTitle ("Levels");
    setTooltip ("Click to start the readings again. Right-click for the scale. The short line is the loudness right now");
    match.setTooltip ("Sets Output so that the result is as loud as the input, judged from what has been heard so far");
    match.onClick = [&b] { b.match(); };
    addAndMakeVisible (match);
}

void Levels::scales (juce::PopupMenu& m, Base& b)
{
    m.addSectionHeader ("Scale");
    for (int s : { 12, 24, 36, 48, 60, 90 }) m.addItem (juce::String (s) + " dB", true, b.view ("depth", 60) == s, [&b, s] { b.show ("depth", s); });
}

void Levels::mouseDown (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu()) return base.restartMeters();
    juce::PopupMenu m;
    m.setLookAndFeel (&getLookAndFeel());
    scales (m, base);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
}

void Levels::refresh (double passed)
{
    many = base.speakers().surround() ? (size_t) base.speakers().count : 2;
    for (size_t c = 0; c < 2 * many; ++c)
    {
        const float now = many == 2 ? base.peak ((int) c) : c < many ? base.speakerIn ((int) c) : base.speakerOut ((int) (c - many));
        const float db = juce::jmax (-100.0f, decibels (now));
        level[c] = juce::jmax (db, level[c] - (float) (44 * passed));
        hold[c] = juce::jmax (db, hold[c] - (float) (8 * passed));
    }
    const float now = base.now;
    change = std::abs (now) > std::abs (change) ? now : now + (change - now) * (float) std::exp (-passed / 0.06);
    match.setEnabled (base.canMatch());
    repaint();
}

std::vector<Levels::Row> Levels::rows() const
{
    const auto number = [] (float v) { return v <= -70 ? juce::String ("--") : juce::String (std::abs (v) < 0.05f ? 0.0f : v, 1); };
    const auto raised = [] (float v) { return (v > 0.05f ? "+" : "") + juce::String (std::abs (v) < 0.05f ? 0.0f : v, 1); };
    const float in = base.loudIn.whole, out = base.loudOut.whole;
    std::vector<Row> all { { "Loudness in", number (in), "LUFS", false }, { "Loudness out", number (out), "LUFS", false }, { "Difference", in <= -70 || out <= -70 ? juce::String ("--") : raised (out - in), "LU", false } };
    all.push_back ({ "Highest peak", number (decibels (base.highest)), "dB", base.highest > 1 });
    if (showsChange) all.push_back ({ "Largest change", raised (-base.deepest), "dB", false });
    return all;
}

static juce::ColourGradient lamp (juce::Point<float> loud, juce::Point<float> quiet)
{
    juce::ColourGradient light (Skin::glass (2), loud, Skin::glass (4), quiet, false);
    light.addColour (0.1, Skin::glass (0));
    light.addColour (0.35, Skin::glass (3));
    return light;
}

void Levels::bars (juce::Graphics& g, const std::function<juce::Rectangle<float> (size_t)>& place, const std::function<float (float)>& at, bool across) const
{
    const float depth = (float) base.view ("depth", 60);
    for (size_t c = 0; c < 2 * many; ++c)
    {
        const auto bar = place (c);
        const float round = juce::jmin (2.5f, (across ? bar.getHeight() : bar.getWidth()) / 3);
        g.setColour (Skin::raised);
        g.fillRoundedRectangle (bar, round);
        g.setGradientFill (across ? lamp ({ bar.getRight(), 0 }, { bar.getX(), 0 }) : lamp ({ 0, bar.getY() }, { 0, bar.getBottom() }));
        g.fillRoundedRectangle (across ? bar.withRight (at (level[c])) : bar.withTop (at (level[c])), round);
        g.setColour (Skin::ivory.withAlpha (0.8f));
        if (hold[c] > -depth) g.fillRect (across ? bar.withX (at (hold[c])).withWidth (1.5f) : bar.withTop (at (hold[c])).withHeight (1.5f));
        if (c < many || base.highest <= 1) continue;
        g.setColour (Skin::glass (2));
        g.fillRoundedRectangle (across ? bar.withLeft (bar.getRight() - 6) : bar.withHeight (6), round);
    }
}

void Levels::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (Colour (0xff191b2c), 0, 0, Colour (0xff10121d), 0, (float) getHeight(), false));
    g.fillRect (getLocalBounds());
    if (flat()) return lay (g);
    const float depth = (float) base.view ("depth", 60);
    auto area = getLocalBounds().toFloat().reduced (16, 14);
    g.setColour (Skin::rim);
    g.fillRect (0, 0, 1, getHeight());
    auto bars = area.removeFromLeft (showsChange ? 76.0f : 62.0f);
    g.setFont (Skin::font (12.5f));
    g.setColour (Skin::muted);
    auto names = bars.removeFromTop (20);
    g.drawText ("In", names.removeFromLeft (26), juce::Justification::centredTop);
    g.drawText ("Out", names.withTrimmedLeft (8).withWidth (26), juce::Justification::centredTop);
    const auto at = [&] (float db) { return juce::jmap (juce::jlimit (-depth, 0.0f, db), -depth, 0.0f, bars.getBottom(), bars.getY()); };
    const float wide = 25.0f / (float) many, gap = juce::jmin (3.0f, wide * 0.25f);
    this->bars (g, [&] (size_t c) { return juce::Rectangle<float> (many == 2 ? bars.getX() + (float) c * 14 + (c > 1 ? 7.0f : 0.0f) : bars.getX() + (c < many ? 0.0f : 35.0f) + (float) (c % many) * wide, bars.getY(), many == 2 ? 11 : wide - gap, bars.getHeight()); }, at, false);
    g.setColour (Skin::ivory);
    for (const auto& [x, loud] : { std::pair { bars.getX(), base.loudIn.momentary.load() }, { bars.getX() + 35, base.loudOut.momentary.load() } })
        if (loud > -depth) g.fillRoundedRectangle (x + 6, at (loud) - 1.5f, 13, 3, 1.5f);
    if (showsChange)
    {
        const auto bar = juce::Rectangle<float> (bars.getX() + 68, bars.getY(), 6, bars.getHeight());
        const float middle = change < -0.05f ? bar.getCentreY() : bar.getY(), end = juce::jlimit (bar.getY(), bar.getBottom(), middle + change / depth * bar.getHeight());
        g.setColour (Skin::raised);
        g.fillRoundedRectangle (bar, 2.5f);
        g.setColour (Skin::glass (0));
        g.fillRoundedRectangle (bar.withY (juce::jmin (middle, end)).withHeight (std::abs (end - middle)), 2.5f);
    }
    area.removeFromLeft (showsChange ? 12.0f : 16.0f);
    const float each = juce::jmin (62.0f, (area.getHeight() - 38) / 5);
    for (const auto& [name, text, unit, alarm] : rows())
    {
        auto row = area.removeFromTop (each);
        g.setColour (Skin::muted);
        g.setFont (Skin::font (12.5f));
        g.drawText (name, row.removeFromTop (16), juce::Justification::left);
        const auto line = row.removeFromTop (30);
        g.setColour (alarm ? Skin::glass (2) : Skin::ivory);
        g.setFont (Skin::font (23, Skin::light));
        g.drawText (text, line, juce::Justification::left);
        g.setColour (Skin::faint);
        g.setFont (Skin::font (12));
        g.drawText (unit, line, juce::Justification::right);
    }
}

void Levels::lay (juce::Graphics& g)
{
    const float depth = (float) base.view ("depth", 60);
    auto area = getLocalBounds().toFloat().reduced (18, 10);
    area.removeFromRight (84);
    const auto all = rows();
    const float wide = 92;
    auto texts = area.removeFromRight (wide * (float) all.size());
    for (const auto& [name, text, unit, alarm] : all)
    {
        auto row = texts.removeFromLeft (wide).withSizeKeepingCentre (wide - 8, 46);
        g.setColour (Skin::muted);
        g.setFont (Skin::font (12));
        g.drawText (name, row.removeFromTop (16), juce::Justification::left);
        g.setColour (alarm ? Skin::glass (2) : Skin::ivory);
        g.setFont (Skin::font (20, Skin::light));
        g.drawText (text + " ", row, juce::Justification::left);
    }
    area.removeFromRight (18);
    const auto names = area.removeFromLeft (50);
    const float each = area.getHeight() / (showsChange ? 5.0f : 4.0f);
    const auto at = [&] (float db) { return juce::jmap (juce::jlimit (-depth, 0.0f, db), -depth, 0.0f, area.getX(), area.getRight()); };
    g.setFont (Skin::font (12.5f));
    g.setColour (Skin::muted);
    g.drawText ("In", names.withHeight (2 * each), juce::Justification::centredLeft);
    g.drawText ("Out", names.withTop (names.getY() + 2 * each).withHeight (2 * each), juce::Justification::centredLeft);
    this->bars (g, [&] (size_t c) { const float tall = 2 * each / (float) many; return area.withY (area.getY() + (float) c * tall).withHeight (tall).reduced (0, many == 2 ? 1.5f : juce::jmin (0.5f, tall / 8)); }, at, true);
    if (! showsChange) return;
    const auto bar = area.withTop (area.getBottom() - each).reduced (0, 3);
    g.setColour (Skin::muted);
    g.drawText ("Change", names.withTop (names.getBottom() - each), juce::Justification::centredLeft);
    g.setColour (Skin::raised);
    g.fillRoundedRectangle (bar, 2.5f);
    const float middle = change < -0.05f ? bar.getCentreX() : bar.getRight(), end = juce::jlimit (bar.getX(), bar.getRight(), middle - change / depth * bar.getWidth());
    g.setColour (Skin::glass (0));
    g.fillRoundedRectangle (bar.withX (juce::jmin (middle, end)).withWidth (std::abs (end - middle)), 2.5f);
}

// History

void History::advance (double passed, float width)
{
    const int end = base.trace.written(), chosen = seconds, span = juce::jmin ((chosen > 0 ? chosen : 10) * Trace::perSecond, Trace::size - 2048);
    constexpr double behind = 12;
    const double ahead = clock + passed * Trace::perSecond, off = end - behind - ahead;
    clock = juce::jlimit (0.0, (double) end, std::abs (off) > Trace::perSecond / 2 ? end - behind : ahead + off * (1 - std::exp (-passed / 0.6)));
    if (chosen == 0)
    {
        base.trace.story.read (kept);
        const size_t join = juce::jmax ((size_t) 1, kept.size() / (size_t) juce::jmax (10, (int) width));
        shown.assign ((kept.size() + join - 1) / join, {});
        for (size_t i = 0; i < kept.size(); ++i) { auto& s = shown[i / join]; s = i % join == 0 ? kept[i] : most (s, kept[i]); }
        start = 0;
        wide = width / (float) juce::jmax ((size_t) 1, shown.size());
        float deep = 0;
        for (int i = juce::jmax (0, end - Trace::perSecond / 2); i < end; ++i)
            if (const float d = base.trace.at (i).down; std::abs (d) > std::abs (deep)) deep = d;
        hold -= passed;
        if (std::abs (deep) >= std::abs (strongest) || hold < 0) { strongest = deep; hold = 1; }
        return;
    }
    const int each = juce::jmax (1, 2 * span / juce::jmax (10, (int) width)), first = juce::jmax (0, (int) clock - span) / each;
    const float scale = width / (float) span;
    wide = scale * (float) each;
    start = width - (float) (scale * (clock - first * each));
    shown.assign ((size_t) ((end + each - 1) / each - first), {});
    float deep = 0;
    for (int i = juce::jmax (first * each, end - Trace::size + 32); i < end; ++i)
    {
        const auto m = base.trace.at (i);
        auto& s = shown[(size_t) (i / each - first)];
        s = { juce::jmax (s.in, m.in), juce::jmax (s.out, m.out), std::abs (m.down) > std::abs (s.down) ? m.down : s.down, juce::jmax (s.loud, m.loud) };
        if (i > end - Trace::perSecond / 2 && std::abs (m.down) > std::abs (deep)) deep = m.down;
    }
    hold -= passed;
    if (std::abs (deep) >= std::abs (strongest) || hold < 0) { strongest = deep; hold = 1; }
}

void History::draw (juce::Graphics& g, juce::Rectangle<float> area, bool raises, Colour one, Colour two, float depth, bool lit)
{
    const juce::Graphics::ScopedSaveState keep (g);
    g.reduceClipRegion (area.toNearestInt());
    const float base = area.getBottom(), top = area.getY(), tall = area.getHeight();
    g.setFont (Skin::font (12));
    const int step = depth > 50 ? 12 : depth > 20 ? 6 : 3;
    for (int db = -step; db > -(int) depth; db -= step)
    {
        g.setColour (Skin::rim.withAlpha (0.4f));
        g.fillRect (area.getX(), toY (area, db, depth), area.getWidth(), 1.0f);
        g.setColour (Skin::faint);
        g.drawText (juce::String (db), juce::Rectangle<float> (area.getX() + 8, toY (area, db, depth) + 2, 34, 14), juce::Justification::left);
    }
    if (shown.size() < 2) return;
    juce::Path in, out, down;
    const auto drop = [&] (float v) { return juce::jlimit (top, base, top + (raises ? tall * 0.25f : 0.0f) + v * tall / depth); };
    const float from = area.getX() + start;
    in.startNewSubPath (from, base);
    out.startNewSubPath (from, base);
    down.startNewSubPath (from, drop (0));
    for (size_t i = 0; i <= shown.size(); ++i)
    {
        const auto& m = shown[juce::jmin (i, shown.size() - 1)];
        const float x = i < shown.size() ? from + (float) i * wide : juce::jmax (area.getRight(), from + (float) i * wide);
        in.lineTo (x, toY (area, juce::jmax (-depth, decibels (m.in)), depth));
        out.lineTo (x, toY (area, juce::jmax (-depth, decibels (m.out)), depth));
        down.lineTo (x, drop (m.down));
    }
    const float last = in.getCurrentPosition().x;
    const auto rim = out;
    for (auto* p : { &in, &out }) { p->lineTo (last, base); p->closeSubPath(); }
    const auto edge = down;
    down.lineTo (last, drop (0));
    down.closeSubPath();
    g.setGradientFill (juce::ColourGradient (one.withAlpha (0.42f), 0, top, one.withAlpha (0.02f), 0, base, false));
    g.fillPath (in);
    g.setGradientFill (juce::ColourGradient (two.withAlpha (0.62f), 0, top, one.withAlpha (0.03f), 0, base, false));
    g.fillPath (out);
    if (lit)
    {
        juce::Path worked;
        for (size_t i = 0; i < shown.size(); ++i)
            if (const auto& m = shown[i]; m.down > 0.3f)
            {
                const float y = toY (area, juce::jmax (-depth, decibels (m.out)), depth);
                worked.addRectangle (from + (float) i * wide, y, wide + 0.3f, base - y);
            }
        g.setGradientFill (juce::ColourGradient (Skin::glass (0).withAlpha (0.75f), 0, top, Skin::glass (0).withAlpha (0.12f), 0, base, false));
        g.fillPath (worked);
    }
    g.setColour (two.brighter (0.3f).withAlpha (0.8f));
    g.strokePath (rim, juce::PathStrokeType (1.1f));
    g.setGradientFill (juce::ColourGradient (Skin::glass (2).withAlpha (0.75f), 0, top, Skin::glass (0).withAlpha (0.5f), 0, top + tall * 0.4f, false));
    g.fillPath (down);
    g.setColour (Skin::glass (0));
    g.strokePath (edge, juce::PathStrokeType (1.5f));
    g.setColour (Skin::ivory);
    g.setFont (Skin::font (28, Skin::light));
    g.drawText ((strongest < -0.05f ? "+" : "") + juce::String (std::abs (strongest) < 0.05f ? 0.0f : -strongest, 1) + " dB", juce::Rectangle<float> (area.getCentreX() - 100, base - 48, 200, 34), juce::Justification::centred);
}

// Analyser

void Analyser::advance (const Tap& tap, double passed, bool keep)
{
    static const std::array<openwork::Fft, 4> sizes { openwork::Fft (2048), openwork::Fft (4096), openwork::Fft (8192), openwork::Fft (16384) };
    const auto& fft = sizes[(size_t) (order - 11)];
    const int length = fft.size();
    if ((int) work.size() != length)
    {
        work.assign ((size_t) length, {});
        smooth.assign ((size_t) length / 2, -120.0f);
    }
    passed *= speed;
    const int end = tap.written();
    for (int i = 0; i < length; ++i) work[(size_t) i] = tap.at (end - length + i) * (0.5 - 0.5 * std::cos (2 * std::numbers::pi * i / length));
    fft.forward (work.data());
    for (size_t i = 0; i < smooth.size(); ++i)
    {
        const float db = juce::Decibels::gainToDecibels ((float) std::abs (work[i]) * 4.0f / (float) length, -160.0f);
        smooth[i] += (db - smooth[i]) * (float) (1 - std::exp (-passed / (db > smooth[i] ? 0.04 : 0.22))) * (keep && db < smooth[i] ? 0.0f : 1.0f);
    }
}

juce::Path Analyser::path (juce::Rectangle<float> a, double rate, bool closed, float low, float high) const
{
    juce::Path p;
    if (smooth.empty()) return p;
    const int length = 2 * (int) smooth.size();
    const double bin = rate / length;
    std::vector<juce::Point<float>> points;
    for (float x = a.getX(); x <= a.getRight() + 3; x += 3)
    {
        const double hz = toHz (a, x), centre = hz / bin, reach = std::max (1.4, centre * 0.03);
        if (centre + 1 >= length / 2) break;
        double sum = 0, weight = 0;
        for (int i = std::max (1, (int) std::ceil (centre - reach)); i < std::min (length / 2, (int) (centre + reach) + 1); ++i)
        {
            const double w = 0.5 + 0.5 * std::cos (std::numbers::pi * (i - centre) / reach);
            sum += w * smooth[(size_t) i];
            weight += w;
        }
        const double db = (weight > 0 ? sum / weight : -160) + tilt * std::log2 (hz / 1000);
        points.push_back ({ x, juce::jmap (juce::jlimit (low - 4, high, (float) db), low, high, a.getBottom(), a.getY()) });
    }
    if (points.size() < 3) return p;
    p.startNewSubPath (points[0]);
    for (size_t i = 1; i + 1 < points.size(); ++i) p.quadraticTo (points[i], (points[i] + points[i + 1]) / 2);
    p.lineTo (points.back());
    if (closed)
    {
        p.lineTo (points.back().x, a.getBottom() + 8);
        p.lineTo (a.getX(), a.getBottom() + 8);
        p.closeSubPath();
    }
    return p;
}

void Analyser::grid (juce::Graphics& g, juce::Rectangle<float> a) const
{
    g.setFont (Skin::font (12));
    const auto marks = from < 500 ? std::vector<int> { 50, 100, 200, 500, 1000, 2000, 5000, 10000 } : std::vector<int> { 2000, 3000, 4000, 6000, 8000, 10000, 15000, 20000 };
    for (int hz : marks)
    {
        const float x = toX (a, hz);
        g.setColour (Skin::rim.withAlpha (0.45f));
        g.fillRect (x, a.getY(), 1.0f, a.getHeight());
        g.setColour (Skin::faint);
        g.drawText (hz < 1000 ? juce::String (hz) : juce::String (hz / 1000) + "k", juce::Rectangle<float> (x + 4, a.getBottom() - 18, 40, 14), juce::Justification::left);
    }
}

// Values in a row

void Value::mouseDown (const juce::MouseEvent& e)
{
    if (id.isEmpty() || ! isEnabled() || e.getNumberOfClicks() > 1) return;
    from = base.tree.getParameter (id)->getValue();
    base.undo.beginNewTransaction();
    base.tree.getParameter (id)->beginChangeGesture();
    dragging = true;
    grip.press (e);
}

void Value::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging) return;
    grip.drag (e);
    base.tree.getParameter (id)->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, from - (float) e.getDistanceFromDragStartY() / (e.mods.isShiftDown() ? 1500.0f : 300.0f)));
}

void Value::mouseUp (const juce::MouseEvent& e)
{
    grip.release (*this, e);
    if (dragging) base.tree.getParameter (id)->endChangeGesture();
    dragging = false;
}

void Value::editorShown (juce::TextEditor* e) { if (next) e->addKeyListener (&tab); }

bool Value::Tab::keyPressed (const juce::KeyPress& k, juce::Component*)
{
    if (k.getKeyCode() != juce::KeyPress::tabKey) return false;
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<Value> (&value), back = k.getModifiers().isShiftDown()]
    {
        if (safe == nullptr) return;
        safe->hideEditor (false);
        safe->next (back);
    });
    return true;
}

void Value::textWasEdited()
{
    if (id.isEmpty() || ! getText().containsAnyOf ("0123456789")) return;
    auto* p = base.tree.getParameter (id);
    base.undo.beginNewTransaction();
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->getValueForText (getText()));
    p->endChangeGesture();
}

// Meter

void Slim::feed (Base& b, double passed)
{
    many = b.speakers().surround() ? (size_t) b.speakers().count : 2;
    for (size_t c = 0; c < many; ++c) level[c] = juce::jmax (juce::Decibels::gainToDecibels (many == 2 ? b.peak (2 + (int) c) : b.speakerOut ((int) c), -100.0f), level[c] - (float) (40 * passed));
    peak = decibels (b.highest);
    depth = (float) b.view ("slimdepth", 60);
    hidden = b.view ("slimhidden", 0) != 0;
    if (base == nullptr)
    {
        base = &b;
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTooltip ("Highest peak and level going out. Click to start again, right-click for the scale or to hide the meter");
    }
    repaint();
}

void Slim::mouseDown (const juce::MouseEvent& e)
{
    if (base == nullptr) return;
    if (! e.mods.isPopupMenu()) { base->highest = 0; return; }
    juce::PopupMenu m;
    m.setLookAndFeel (&getLookAndFeel());
    m.addSectionHeader ("Scale");
    for (int s : { 20, 40, 60, 100 }) m.addItem (juce::String (s) + " dB", true, base->view ("slimdepth", 60) == s, [b = base, s] { b->show ("slimdepth", s); });
    m.addSeparator();
    m.addItem ("Show the meter", true, ! hidden, [me = juce::Component::SafePointer (this)] { if (me != nullptr) me->hide (! me->hidden); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
}

void Slim::paint (juce::Graphics& g)
{
    if (hidden) return;
    auto a = getLocalBounds().toFloat();
    const auto top = a.removeFromTop (head).withTrimmedBottom (2);
    const bool clipped = peak > 0;
    if (clipped)
    {
        g.setColour (Skin::glass (2));
        g.fillRoundedRectangle (top, 4);
    }
    g.setColour (clipped ? Skin::night : Skin::muted);
    g.setFont (Skin::font (12, clipped ? Skin::bold : Skin::medium));
    g.drawText (peak <= -70 ? juce::String ("--") : juce::String (std::abs (peak) < 0.05f ? 0.0f : peak, 1), top, juce::Justification::centred, false);
    const float each = many == 2 ? 10.0f : juce::jmin (7.0f, a.getWidth() / (float) many), thick = many == 2 ? 7.0f : each * 0.75f, round = juce::jmin (3.0f, thick / 3);
    a = a.withSizeKeepingCentre (each * (float) (many - 1) + thick, a.getHeight());
    for (size_t c = 0; c < many; ++c)
    {
        const auto bar = juce::Rectangle<float> (a.getX() + (float) c * each, a.getY(), thick, a.getHeight());
        g.setColour (Skin::raised);
        g.fillRoundedRectangle (bar, round);
        juce::ColourGradient light (Skin::glass (2), 0, bar.getY(), Skin::glass (6), 0, bar.getBottom(), false);
        light.addColour (0.12, Skin::glass (0));
        light.addColour (0.35, Skin::glass (3));
        g.setGradientFill (light);
        g.fillRoundedRectangle (bar.withTop (juce::jmap (juce::jlimit (-depth, 0.0f, level[c]), -depth, 0.0f, bar.getBottom(), bar.getY())), round);
    }
}

// Editor

Frame::Frame (Base& b, juce::String purpose, juce::StringArray names, std::vector<Item> items, bool showsChange, bool time)
    : AudioProcessorEditor (b), library (b.library), title ({ b.called(), JucePlugin_VersionString, purpose }), base (b), browser (b.library), levels (b, showsChange), showsTime (time)
{
    setLookAndFeel (&skin);
    for (const auto& i : items)
    {
        auto& c = *controls.emplace_back (std::make_unique<Control>());
        c.item = i;
        if (i.id[0] != '*') link (c);
    }
    bypass.setClickingTogglesState (true);
    bypass.setTooltip ("Bypass. Right-click to compare at equal loudness");
    bypass.onMenu = [this] { bypassMenu(); };
    bypass.setColour (juce::TextButton::buttonOnColourId, Skin::glass (2));
    bypassLink = std::make_unique<Tree::ButtonAttachment> (b.tree, "bypass", bypass);
    for (auto* t : { &undo, &redo, &back, &next, &sideA, &sideB, &copy, &midi, &size, &preset, &bypass }) addAndMakeVisible (*t);
    for (auto* t : { &undo, &redo, &back, &next }) t->setTooltip (t->getName());
    if (showsTime) addAndMakeVisible (span);
    for (auto* t : { &sideA, &sideB }) t->setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
    for (int i = 0; i < names.size(); ++i)
    {
        auto* t = pages.add (new Tool (names[i]));
        t->setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
        t->onClick = [this, i] { turnTo (i); };
        if (names.size() > 1) addAndMakeVisible (t);
    }
    undo.onClick = [&b] { b.undo.undo(); };
    redo.onClick = [&b] { b.undo.redo(); };
    back.onClick = [this] { library.step (-1); };
    next.onClick = [this] { library.step (1); };
    preset.setTooltip ("Browse presets. Right-click to save, copy or paste");
    preset.onMenu = [this] { presetMenu(); };
    preset.onClick = [this] { browse(); };
    copy.onClick = [&b] { b.copySide(); };
    midi.setTooltip ("Control any knob from a MIDI controller");
    midi.setColour (juce::TextButton::buttonOnColourId, Skin::glass (6));
    midi.onClick = [this] { midiMenu(); };
    size.setTooltip ("Window size, scaling and full screen");
    size.onClick = [this] { sizeMenu(); };
    away.onClick = [this] { shrink(); };
    learner.done.onClick = [this] { learn (false); };
    span.setTooltip ("How much time the display shows");
    span.onClick = [this]
    {
        juce::PopupMenu m;
        m.setLookAndFeel (&skin);
        for (int s : { 5, 10, 20, 60, 300 }) m.addItem (s < 60 ? juce::String (s) + " seconds" : s == 60 ? juce::String ("1 minute") : juce::String ("5 minutes"), true, base.view ("seconds", 10) == s, [this, s] { base.show ("seconds", s); });
        if (showsAll) m.addItem ("Everything since the last restart", true, base.view ("seconds", 10) == 0, [this] { base.show ("seconds", 0); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (span));
    };
    sideA.onClick = [&b] { b.chooseSide (0); };
    sideB.onClick = [&b] { b.chooseSide (1); };
    notes.setFont (Skin::font (13));
    notes.setColour (juce::Label::textColourId, Skin::muted);
    notes.setJustificationType (juce::Justification::topLeft);
    notes.setMinimumHorizontalScale (1);
    addAndMakeVisible (notes);
    addAndMakeVisible (levels);
    if (b.canSurround())
    {
        around = std::make_unique<Around> (b, skin);
        addChildComponent (around->door);
        addChildComponent (*around);
    }
    if (b.canBlind())
    {
        trial = std::make_unique<Trial> (b, skin);
        addAndMakeVisible (trial->door);
        addChildComponent (*trial);
    }
    title.attach (*this);
    for (auto* c : std::initializer_list<juce::Component*> { &browser, &learner, &away }) addChildComponent (c);
}

Frame::~Frame()
{
    stopTimer();
    for (auto& c : controls)
    {
        c->slider.reset();
        c->box.reset();
        c->button.reset();
        if (c->body != nullptr) c->body->setLookAndFeel (nullptr);
    }
    setLookAndFeel (nullptr);
}

void Frame::begin (int width, int height, int leastWidth, int leastHeight)
{
    usual = { width, height };
    least = { leastWidth, leastHeight };
    auto want = shape();
    if (loose) want = { base.view ("wide", juce::roundToInt (library.settings.number ("wide", width))), base.view ("tall", juce::roundToInt (library.settings.number ("tall", height))) };
    const auto area = screenArea();
    own = everywhere.number (scaleKey(), startScale (area, want.x, want.y));
    if (! loose)
    {
        own = base.view (zoomKey().toRawUTF8(), juce::roundToInt (1000 * library.settings.number (zoomKey(), own))) / 1000.0;
        if (! area.isEmpty()) own = juce::jmin (own, 0.95 * area.getWidth() / want.x, 0.95 * area.getHeight() / want.y);
    }
    own = juce::jlimit (0.5, 3.0, own);
    juce::AudioProcessorEditor::setScaleFactor ((float) own);
    setSize (want.x, want.y);
    begun = true;
    if (bare)
    {
        for (auto* t : { &undo, &redo, &bypass, &back, &next, &sideA, &sideB, &copy, &preset, &midi }) t->setVisible (false);
        if (trial != nullptr) trial->door.setVisible (false);
    }
    timerCallback();
    startTimerHz (20);
}

void Frame::end()
{
    stopTimer();
    shrink();
    if (owner != nullptr) return;
    if (! loose)
    {
        if (const int zoom = base.view (zoomKey().toRawUTF8(), 0); zoom > 0) library.settings.set (zoomKey(), juce::String (zoom / 1000.0));
        return;
    }
    library.settings.set ("wide", juce::String (getWidth()));
    library.settings.set ("tall", juce::String (getHeight()));
}

void Frame::setCompact (bool on)
{
    if (on == compact()) return;
    base.show ("compact", on ? 1 : 0);
    setSize (shape().x, shape().y);
    if (shell != nullptr) shell->refit();
    resized();
    repaint();
}

void Frame::surround()
{
    if (around == nullptr) return;
    auto area = getLocalBounds().withTrimmedTop (54);
    if (dock.getY() - 54 > 300) area.setBottom (dock.getY());
    around->setBounds (area);
}

// Presets

juce::Rectangle<int> Frame::room() const
{
    const int wide = juce::jmin (940, getWidth() - 40);
    return { juce::jlimit (20, getWidth() - 20 - wide, preset.getBounds().getCentreX() - wide / 2), 60, wide, juce::jmin (520, getHeight() - 80) };
}

void Frame::browse()
{
    if (browser.isVisible()) return browser.close();
    learn (false);
    browser.open (room(), base.programs());
    timerCallback();
}

bool Frame::keyPressed (const juce::KeyPress& k)
{
    if (k.getTextCharacter() == '[') library.step (-1);
    else if (k.getTextCharacter() == ']') library.step (1);
    else if (k == juce::KeyPress::escapeKey && trial != nullptr && trial->open()) trial->turn (false);
    else if (k == juce::KeyPress::escapeKey && around != nullptr && around->isVisible()) around->turn (false);
    else if (k == juce::KeyPress::escapeKey && owner != nullptr) juce::MessageManager::callAsync ([o = owner] { if (o != nullptr) o->shrink(); });
    else return false;
    return true;
}

// Size

double Frame::startScale (juce::Rectangle<int> area, int width, int height)
{
    return area.isEmpty() || (width <= 0.85 * area.getWidth() && height <= 0.85 * area.getHeight()) ? 1 : 0.75;
}

juce::String Frame::scaleKey() const
{
    const auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
    return juce::String (owner != nullptr ? "fullscale" : "scale") + (d != nullptr && d->scale > 1.4 ? "_dense" : "");
}

juce::Rectangle<int> Frame::screenArea() const
{
    const auto& all = juce::Desktop::getInstance().getDisplays();
    const auto* d = isShowing() ? all.getDisplayForRect (getScreenBounds()) : all.getPrimaryDisplay();
    if (d == nullptr) return {};
    return (owner != nullptr ? d->logicalBounds.getSmallestIntegerContainer() : d->userBounds.getSmallestIntegerContainer());
}

double Frame::screenScale() const { return isShowing() ? juce::Component::getApproximateScaleFactorForComponent (this) / juce::jmax (0.1, own) : 1.0; }

juce::String Frame::zoomKey() const
{
    const auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
    return d != nullptr && d->scale > 1.4 ? "zoom_dense" : "zoom";
}

void Frame::remember()
{
    if (! loose && owner == nullptr) base.show (zoomKey().toRawUTF8(), juce::roundToInt (own * 1000));
}

void Frame::rescale (double s)
{
    own = s;
    everywhere.set (scaleKey(), juce::String (s));
    if (owner != nullptr) return fill();
    remember();
    if (shell != nullptr) shell->refit();
    else juce::AudioProcessorEditor::setScaleFactor ((float) own);
}

void Frame::sizeMenu()
{
    juce::PopupMenu m, scales;
    m.setLookAndFeel (&skin);
    scales.setLookAndFeel (&skin);
    const auto area = screenArea();
    const double base = screenScale();
    const auto fits = [&] (double w, double h, double s) { return area.isEmpty() || (w * s * base <= area.getWidth() && h * s * base <= area.getHeight()); };
    m.addItem ("Full screen", true, owner != nullptr, [this] { if (owner != nullptr) juce::MessageManager::callAsync ([o = owner] { if (o != nullptr) o->shrink(); }); else enlarge(); });
    if (owner == nullptr)
    {
        m.addSeparator();
        if (slim.x > 0) m.addItem ("Compact, without the graph", true, compact(), [this] { setCompact (! compact()); });
        if (loose) for (const auto& [name, k] : { std::pair { "Small", 0.0 }, std::pair { "Medium", 1.0 }, std::pair { "Large", 1.25 }, std::pair { "Extra large", 1.6 } })
        {
            const auto want = k > 0 ? juce::Point<int> (juce::roundToInt (usual.x * k), juce::roundToInt (usual.y * k)) : least;
            m.addItem (name, fits (want.x, want.y, own), want == juce::Point<int> (getWidth(), getHeight()), [this, want] { setSize (want.x, want.y); if (shell != nullptr) shell->refit(); });
        }
    }
    m.addSeparator();
    const bool plain = owner == nullptr && ! loose;
    for (int s : { 75, 100, 125, 150, 175, 200 })
    {
        const bool big = owner != nullptr;
        (plain ? m : scales).addItem (juce::String (s) + " %", fits (big ? least.x : getWidth(), big ? least.y : getHeight(), s / 100.0), std::abs (own - s / 100.0) < 0.01, [this, s] { rescale (s / 100.0); });
    }
    if (! plain) m.addSubMenu ("Scaling", scales);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (size));
}

void Frame::fill()
{
    if (auto* parent = getParentComponent())
    {
        const double most = juce::jmin (parent->getWidth() / (double) least.x, parent->getHeight() / (double) least.y);
        own = juce::jmin (own, juce::jmax (0.5, most));
        juce::AudioProcessorEditor::setScaleFactor ((float) own);
        setBounds (0, 0, juce::roundToInt (parent->getWidth() / own), juce::roundToInt (parent->getHeight() / own));
    }
}

void Frame::enlarge()
{
    if (big != nullptr || owner != nullptr) return;
    browser.setVisible (false);
    learn (false);
    if (trial != nullptr) trial->turn (false);
    const auto area = screenArea();
    if (area.isEmpty()) return;
    big.reset (dynamic_cast<Frame*> (base.createFrame()));
    if (big == nullptr) return;
    timerCallback();
    screenWindow = std::make_unique<Screen>();
    screenWindow->setBounds (area);
    screenWindow->setOpaque (true);
    screenWindow->addAndMakeVisible (*big);
    big->owner = this;
    big->own = juce::jlimit (0.5, 3.0, everywhere.number (big->scaleKey(), 1));
    big->take (*this);
    big->fill();
    big->setWantsKeyboardFocus (true);
    screenWindow->setAlwaysOnTop (true);
    screenWindow->addToDesktop (0);
    screenWindow->setVisible (true);
    juce::Desktop::getInstance().setKioskModeComponent (screenWindow.get(), false);
    big->fill();
    screenWindow->toFront (true);
    big->grabKeyboardFocus();
    away.setVisible (true);
    away.toFront (false);
}

void Frame::shrink()
{
    if (big == nullptr) return;
    take (*big);
    if (juce::Desktop::getInstance().getKioskModeComponent() == screenWindow.get()) juce::Desktop::getInstance().setKioskModeComponent (nullptr);
    big.reset();
    screenWindow.reset();
    away.setVisible (false);
}

// MIDI

void Frame::bypassMenu()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&skin);
    m.addItem ("Bypass at equal loudness", true, base.bypassesEvenly(), [this] { base.bypassEvenly (! base.bypassesEvenly()); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (bypass));
}

void Frame::presetMenu()
{
    auto& library = base.library;
    library.scan();
    const int now = library.current();
    const bool known = juce::isPositiveAndBelow (now, (int) library.entries().size());
    const auto entry = known ? library.entries()[(size_t) now] : Library::Entry();
    const auto again = [safe = SafePointer<Frame> (this)] { if (safe != nullptr && safe->browser.isVisible()) safe->browser.refresh(); };
    juce::PopupMenu m;
    m.setLookAndFeel (&skin);
    m.addItem ("Favourite", known, known && library.favourite (entry), [this, entry, again] { base.library.star (entry); again(); });
    m.addSeparator();
    m.addItem ("Save", known && entry.own(), false, [this, again] { base.library.saveOver(); again(); });
    m.addItem ("Save as...", [this, again] { base.library.askToSave (again); });
    m.addSeparator();
    m.addItem ("Copy", [this] { juce::SystemClipboard::copyTextToClipboard (base.library.copied()); });
    m.addItem ("Paste", library.canPaste (juce::SystemClipboard::getTextFromClipboard()), false, [this] { base.library.paste (juce::SystemClipboard::getTextFromClipboard()); });
    if (const auto lock = base.lock(); lock.name.isNotEmpty())
    {
        m.addSeparator();
        m.addItem (lock.name, true, base.locks(), [this] { base.keepLocked (! base.locks()); });
    }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (preset));
}

void Frame::midiMenu()
{
    if (learning()) return learn (false);
    juce::PopupMenu m;
    m.setLookAndFeel (&skin);
    m.addItem ("Link knobs to a controller...", [this] { learn (true); });
    juce::PopupMenu linked;
    for (const auto& [number, id, name] : base.linked()) linked.addItem ("CC " + juce::String (number) + "   " + name, [this, id] { base.unlink (id); });
    m.addSubMenu ("Remove a link", linked, linked.getNumItems() > 0);
    m.addItem ("Remove all links", linked.getNumItems() > 0, false, [this] { base.unlinkAll(); });
    m.addSeparator();
    m.addItem ("Use these links in new instances", [this] { base.keepLinks(); });
    m.addItem ("Go back to the kept links", [this] { base.revertLinks(); });
    m.addSeparator();
    m.addItem ("Controllers and program changes work here", true, base.usesMidi(), [this] { base.useMidi (! base.usesMidi()); });
    m.addItem ("Program changes choose presets", base.usesMidi(), base.programs(), [this] { base.usePrograms (! base.programs()); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (midi));
}

void Frame::learn (bool on)
{
    if (on == learning()) return;
    base.wait ({});
    browser.setVisible (false);
    learner.setVisible (on);
    if (on)
    {
        learner.toFront (false);
        learner.setWantsKeyboardFocus (true);
        if (isShowing()) learner.grabKeyboardFocus();
    }
    timerCallback();
}

void Frame::gather (const juce::Component& from, Spots& into) const
{
    for (const auto* c : from.getChildren())
    {
        if (! c->isVisible()) continue;
        if (const auto id = c->getProperties()["parameter"].toString(); id.isNotEmpty())
        {
            const bool follows = base.followsBands() && prefix.isNotEmpty() && id.startsWith (prefix);
            into.push_back ({ follows ? "*" + id.substring (prefix.length()) : id, getLocalArea (c, c->getLocalBounds()) });
        }
        else gather (*c, into);
    }
}

Frame::Spots Frame::spots() const
{
    Spots all;
    for (const auto& c : controls)
        if (c->body != nullptr && c->body->isVisible())
        {
            const auto body = c->body->getBounds();
            all.push_back ({ c->item.id, dynamic_cast<const Dial*> (c->body.get()) != nullptr ? body.getUnion (c->label.getBounds().withSizeKeepingCentre (juce::jmin (body.getWidth(), 100), 18)) : body });
        }
    all.push_back ({ "bypass", bypass.getBounds() });
    gather (*this, all);
    return all;
}

bool Learner::hitTest (int x, int y)
{
    if (banner().contains (x, y)) return true;
    for (const auto& [id, area] : frame.spots())
        if (area.contains (x, y)) return true;
    return false;
}

void Learner::mouseDown (const juce::MouseEvent& e)
{
    for (const auto& [id, area] : frame.spots())
    {
        if (! area.contains (e.getPosition())) continue;
        const auto own = frame.oneBand (id);
        if (e.mods.isPopupMenu()) { frame.base.unlink (id); frame.base.unlink (own); }
        else
        {
            const auto wanted = e.mods.isShiftDown() ? own : id;
            frame.base.wait (frame.base.waits (wanted) ? juce::String() : wanted);
        }
        break;
    }
    repaint();
}

bool Learner::keyPressed (const juce::KeyPress& k)
{
    if (k != juce::KeyPress::escapeKey) return false;
    frame.learn (false);
    return true;
}

void Learner::paint (juce::Graphics& g)
{
    g.fillAll (Skin::night.withAlpha (0.55f));
    bool waiting = false;
    for (const auto& [id, area] : frame.spots())
    {
        const auto own = frame.oneBand (id);
        const int follower = frame.base.controller (id), number = follower >= 0 ? follower : frame.base.controller (own);
        const bool lit = frame.base.waits (id) || frame.base.waits (own);
        waiting = waiting || lit;
        const auto box = area.toFloat().expanded (1);
        g.setColour (Skin::glass (lit ? 0 : 6).withAlpha (lit ? 0.3f : number >= 0 ? 0.2f : 0.07f));
        g.fillRoundedRectangle (box, 7);
        g.setColour (Skin::glass (lit ? 0 : 6).withAlpha (lit || number >= 0 ? 1.0f : 0.4f));
        g.drawRoundedRectangle (box, 7, lit ? 2.0f : 1.2f);
        if (number < 0) continue;
        const auto tag = juce::Rectangle<float> (32, 18).withCentre (box.getCentre());
        g.setColour (Skin::glass (6));
        g.fillRoundedRectangle (tag, 5);
        g.setColour (Skin::night);
        g.setFont (Skin::font (12.5f, Skin::bold));
        g.drawText (juce::String (number) + (follower < 0 && own != id ? "!" : ""), tag, juce::Justification::centred);
    }
    const auto bar = banner().toFloat();
    g.setColour (Skin::raised);
    g.fillRoundedRectangle (bar, 9);
    g.setColour (Skin::rim);
    g.drawRoundedRectangle (bar.reduced (0.5f), 9, 1);
    g.setColour (Skin::ivory);
    g.setFont (Skin::font (14.5f));
    g.drawText (waiting ? "Now move a knob or fader on your controller" : frame.base.followsBands() ? "Click a control to link it, with Shift for this band only. Right-click removes its link" : "Click a control to link it. Right-click removes its link", bar.reduced (16, 0), juce::Justification::centredLeft);
}

void Frame::link (Control& c)
{
    const juce::String id = c.item.id[0] == '*' ? prefix + juce::String (c.item.id + 1) : juce::String (c.item.id);
    auto* p = base.tree.getParameter (id);
    jassert (p != nullptr);
    c.slider.reset();
    c.box.reset();
    c.button.reset();
    if (dynamic_cast<juce::AudioParameterChoice*> (p) != nullptr)
    {
        if (c.body == nullptr)
        {
            auto box = std::make_unique<Choice>();
            if (id == "over") box->more = [this] (juce::PopupMenu& m) { m.addItem ("Highest when exporting", true, base.exportsFinely(), [this] { base.exportFinely (! base.exportsFinely()); }); };
            box->addItemList (p->getAllValueStrings(), 1);
            box->setTooltip (c.item.help);
            box->setTitle (c.item.name);
            c.body = std::move (box);
            addChildComponent (*c.body);
        }
        c.box = std::make_unique<Tree::ComboBoxAttachment> (base.tree, id, static_cast<juce::ComboBox&> (*c.body));
    }
    else if (dynamic_cast<juce::AudioParameterBool*> (p) != nullptr)
    {
        if (c.body == nullptr)
        {
            auto b = std::make_unique<Tool> (c.item.name);
            b->setTooltip (c.item.help);
            b->setClickingTogglesState (true);
            b->setColour (juce::TextButton::buttonOnColourId, Skin::glass (c.item.tint));
            c.body = std::move (b);
            addChildComponent (*c.body);
        }
        c.button = std::make_unique<Tree::ButtonAttachment> (base.tree, id, static_cast<Tool&> (*c.body));
    }
    else if (c.item.spot == Item::steps)
    {
        if (c.body == nullptr)
        {
            auto s = std::make_unique<Stepper>();
            s->setTitle (c.item.name);
            s->setTooltip (c.item.help);
            c.body = std::move (s);
            addChildComponent (*c.body);
        }
        auto& s = static_cast<juce::Slider&> (*c.body);
        c.slider = std::make_unique<Tree::SliderAttachment> (base.tree, id, s);
        s.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    }
    else
    {
        if (c.body == nullptr)
        {
            auto s = std::make_unique<Dial>();
            s->setLookAndFeel (&skin);
            s->setTitle (c.item.name);
            s->setTooltip (c.item.help);
            s->setColour (juce::Slider::rotarySliderFillColourId, Skin::glass (c.item.tint));
            c.label.setText (c.item.name, juce::dontSendNotification);
            c.label.setJustificationType (juce::Justification::centred);
            c.label.setFont (Skin::font (13));
            c.label.setColour (juce::Label::textColourId, Skin::muted);
            c.body = std::move (s);
            addChildComponent (*c.body);
            addChildComponent (c.label);
        }
        auto& s = static_cast<juce::Slider&> (*c.body);
        c.slider = std::make_unique<Tree::SliderAttachment> (base.tree, id, s);
        const bool trading = std::any_of (trades.begin(), trades.end(), [&c] (const auto& t) { return t->a == c.item.id; });
        s.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()), trading ? juce::ModifierKeys() : juce::ModifierKeys (juce::ModifierKeys::altModifier));
    }
}

void Frame::briefly (std::initializer_list<const char*> ids)
{
    for (const char* id : ids)
    {
        auto& b = static_cast<juce::Button&> (control (id));
        b.setTriggeredOnMouseDown (true);
        b.addMouseListener (&brief, false);
        b.setTooltip (b.getTooltip() + ". Hold it to do so only for a moment");
    }
}

void Frame::Brief::mouseUp (const juce::MouseEvent& e)
{
    if ((e.eventTime - e.mouseDownTime).inMilliseconds() < 400) return;
    if (auto* b = dynamic_cast<juce::Button*> (e.eventComponent)) b->setToggleState (! b->getToggleState(), juce::sendNotificationSync);
}

void Frame::trade (const juce::String& first, const juce::String& second)
{
    for (const auto& [a, b] : { std::pair { first, second }, std::pair { second, first } })
    {
        auto* dial = dynamic_cast<Dial*> (&control (a));
        if (dial == nullptr) continue;
        auto* t = trades.emplace_back (std::make_unique<Trade> (Trade { a, b })).get();
        const auto full = [this] (const juce::String& id) { return id[0] == '*' ? prefix + id.substring (1) : id; };
        dial->setDoubleClickReturnValue (true, dial->getDoubleClickReturnValue(), {});
        dial->setTooltip (dial->getTooltip() + ". Hold Alt to move " + control (b).getTitle() + " the other way");
        dial->onDragStart = [this, dial, t, full] { t->from = (float) dial->getValue(); t->other = base.value (full (t->b)); };
        dial->onValueChange = [this, dial, t, full]
        {
            if (dial->getThumbBeingDragged() < 0 || ! juce::ModifierKeys::currentModifiers.isAltDown()) return;
            const auto& r = base.tree.getParameter (full (t->b))->getNormalisableRange();
            base.put (full (t->b), juce::jlimit (r.start, r.end, t->other - ((float) dial->getValue() - t->from)));
        };
    }
}

void Frame::bind (const juce::String& p)
{
    if (p == prefix) return;
    prefix = p;
    if (const int n = p.trimCharactersAtStart ("abcdefghijklmnopqrstuvwxyz").getIntValue(); n > 0) base.chosen = n - 1;
    for (auto& c : controls)
        if (c->item.id[0] == '*') link (*c);
    shownPage = -1;
    if (! getBounds().isEmpty()) resized();
}

juce::Component& Frame::control (const juce::String& id)
{
    for (auto& c : controls)
        if (id == c->item.id) return *c->body;
    jassertfalse;
    return levels;
}

void Frame::set (const juce::String& id, juce::Rectangle<int> area)
{
    for (auto& c : controls)
        if (id == c->item.id)
        {
            if (dynamic_cast<Dial*> (c->body.get()) != nullptr) c->label.setBounds (area.removeFromTop (18));
            c->body->setBounds (area);
        }
}

void Frame::show (const juce::String& id, bool visible)
{
    for (auto& c : controls)
        if (id == c->item.id)
        {
            c->body->setVisible (visible);
            c->label.setVisible (visible && dynamic_cast<Dial*> (c->body.get()) != nullptr);
        }
}

void Frame::ring (const juce::String& id, float value, const char* kind)
{
    auto& c = control (id);
    const float to = juce::jlimit (0.0f, 1.0f, base.tree.getParameter (id[0] == '*' ? prefix + id.substring (1) : id)->convertTo0to1 (value)), was = c.getProperties().getWithDefault (kind, 0.0f);
    if (std::abs (to - was) < 0.004f) return;
    c.getProperties().set (kind, to);
    c.repaint();
}

void Frame::turnTo (int page)
{
    base.show ("page", page);
    timerCallback();
}

void Frame::frame (double passed)
{
    if (big != nullptr) return;
    for (auto* s : stages) s->refresh (passed);
    if (levels.isVisible()) levels.refresh (passed);
    moved (passed);
    if (around != nullptr) around->advance (passed);
}

void Frame::timerCallback()
{
    if (const int p = juce::jlimit (0, pages.size() - 1, base.view ("page", 0)); p != shownPage)
    {
        shownPage = p;
        for (auto& c : controls)
        {
            if (c->body == nullptr) continue;
            c->body->setVisible (c->item.page == p);
            c->label.setVisible (c->item.page == p && dynamic_cast<Dial*> (c->body.get()) != nullptr);
        }
        for (int i = 0; i < pages.size(); ++i) pages[i]->setToggleState (i == p, juce::dontSendNotification);
        notes.setVisible (p == 0);
    }
    follow();
    for (int i = 1; i < pages.size(); ++i)
    {
        bool own = touched (i);
        for (auto& c : controls)
            if (c->item.page == i && c->item.id[0] != '*')
                if (const auto* p = base.tree.getParameter (c->item.id)) own = own || std::abs (p->getValue() - p->getDefaultValue()) > 0.0005f;
        if (std::exchange (pages[i]->dot, own) != own) pages[i]->repaint();
    }
    for (auto* s : stages)
    {
        s->cover (title.about.isVisible() || browser.isVisible() || learning() || big != nullptr || (around != nullptr && around->isVisible()) || (trial != nullptr && trial->open()));
        s->dim (base.on ("bypass"));
    }
    if (const bool even = base.bypassesEvenly(), off = base.on ("bypass"); true)
    {
        bypass.dot = even;
        const auto text = ! even ? juce::String ("Bypass. Right-click to compare at equal loudness") : ! off ? juce::String ("Bypass at equal loudness") : "Bypassed at equal loudness, " + Controls::write (base.evened(), 1, "dB");
        if (bypass.getTooltip() != text) { bypass.setTooltip (text); bypass.repaint(); }
    }
    if (trial != nullptr) trial->advance();
    if (around != nullptr && std::exchange (shownSpeakers, base.speakers().count) != base.speakers().count) resized();
    const int seconds = base.view ("seconds", 10);
    span.setButtonText (seconds == 0 ? juce::String ("All") : seconds < 60 ? juce::String (seconds) + " s" : juce::String (seconds / 60) + " min");
    const auto name = library.name() + (library.edited() ? "  (edited)" : "");
    if (preset.getButtonText() != name) preset.setButtonText (name);
    notes.setText (note(), juce::dontSendNotification);
    sideA.setToggleState (base.side() == 0, juce::dontSendNotification);
    sideB.setToggleState (base.side() == 1, juce::dontSendNotification);
    copy.icon = base.side() == 0 ? Skin::Icon::next : Skin::Icon::back;
    copy.setTooltip (base.side() == 0 ? "Copy A to B" : "Copy B to A");
    copy.setEnabled (! base.sidesMatch());
    midi.setToggleState (learning(), juce::dontSendNotification);
    if (learning()) learner.repaint();
    undo.setEnabled (base.undo.canUndo());
    redo.setEnabled (base.undo.canRedo());
}

void Frame::paint (juce::Graphics& g)
{
    g.fillAll (Skin::night);
    g.setGradientFill (juce::ColourGradient (Colour (0xff1b1d2f), 0, 0, Skin::panel, 0, 54, false));
    g.fillRect (0, 0, getWidth(), 54);
    g.setGradientFill (juce::ColourGradient (Colour (0xff191b2c), 0, (float) dock.getY(), Colour (0xff10121d), 0, (float) dock.getBottom(), false));
    g.fillRect (dock);
    g.setColour (Skin::rim.withAlpha (0.8f));
    g.fillRect (0, 53, getWidth(), 1);
    g.fillRect (dock.withHeight (1));
}

void Frame::resized()
{
    auto area = getLocalBounds();
    auto bar = area.removeFromTop (54).reduced (14, 11);
    title.setBounds (bar.withWidth (title.idealWidth()));
    const auto right = [&] (juce::Component& c, int wide, int gap) { c.setBounds (bar.removeFromRight (wide)); bar.removeFromRight (gap); };
    if (! bare) right (bypass, 34, 12);
    if (around != nullptr)
    {
        around->door.setVisible (around->useful());
        if (around->useful()) right (around->door, 82, 8);
    }
    header (bar);
    right (size, 34, 4);
    title.setBounds (title.getBounds().withRight (juce::jmin (title.getRight(), bar.getRight())));
    if (! bare)
    {
        right (midi, 48, 12);
        if (trial != nullptr)
        {
            if (compact()) trial->turn (false);
            trial->door.setVisible (! compact());
            trial->setBounds (getLocalBounds().withTrimmedTop (54));
            if (! compact()) right (trial->door, 52, 6);
        }
        right (sideB, 30, 2);
        right (copy, 24, 2);
        right (sideA, 30, 12);
        right (redo, 34, 4);
        right (undo, 34, 12);
        const int wide = juce::jmin (320, bar.getRight() - title.getRight() - 24);
        auto centre = juce::Rectangle<int> (wide, 32).withCentre ({ juce::jmin (getWidth() / 2 + 20, bar.getRight() - wide / 2 - 8), 27 });
        back.setBounds (centre.removeFromLeft (32));
        next.setBounds (centre.removeFromRight (32));
        preset.setBounds (centre.reduced (4, 0));
    }
    learner.setBounds (getLocalBounds());
    away.setBounds (getLocalBounds());
    if (browser.isVisible()) browser.setBounds (room());
    const juce::ScopeGuard later { [this] { surround(); } };
    if (begun && loose && owner == nullptr)
    {
        base.show ("wide", getWidth());
        base.show ("tall", getHeight());
    }
    if (arrange (area)) return;
    dock = area.removeFromBottom (152);
    strip = area.removeFromBottom (38).reduced (18, 5);
    if (pages.size() > 1)
        for (auto* p : pages)
        {
            p->setBounds (strip.removeFromLeft (juce::jmax (80, 24 + juce::roundToInt (juce::GlyphArrangement::getStringWidth (Skin::font (13.5f), p->getButtonText())))));
            strip.removeFromLeft (6);
        }
    if (showsTime) span.setBounds (strip.removeFromRight (60));
    levels.setBounds (compact() ? area : area.removeFromRight (228));
    place (compact() ? area.withHeight (0) : area);

    for (int page = 0; page < pages.size(); ++page)
    {
        const auto isKnob = [] (const Control& c) { return dynamic_cast<Dial*> (c.body.get()) != nullptr; };
        const auto onLeft = [] (const Control& c) { return c.item.spot == Item::left || dynamic_cast<juce::ComboBox*> (c.body.get()) != nullptr; };
        const auto inRow = [&] (const Control& c) { return isKnob (c) || c.item.spot == Item::row; };
        int count = 0, lefts = 0, rights = 0;
        for (auto& c : controls)
        {
            if (c->item.page != page || c->body == nullptr) continue;
            if (inRow (*c)) ++count;
            else ++(onLeft (*c) ? lefts : rights);
        }
        auto d = dock.reduced (18, 14);
        auto left = lefts > 0 || page == 0 ? d.removeFromLeft (170) : juce::Rectangle<int>(), end = rights > 0 ? d.removeFromRight (124) : juce::Rectangle<int>();
        d.reduce (12, 0);
        end = end.withSizeKeepingCentre (end.getWidth(), rights * 43 - 9);
        const auto stack = [] (juce::Rectangle<int>& column, juce::Component& c) { c.setBounds (column.removeFromTop (34)); column.removeFromTop (9); };
        const int each = juce::jmin (120, d.getWidth() / juce::jmax (1, count));
        auto row = d.withSizeKeepingCentre (each * count, d.getHeight());
        for (auto& c : controls)
        {
            if (c->item.page != page || c->body == nullptr) continue;
            if (! inRow (*c)) { stack (onLeft (*c) ? left : end, *c->body); continue; }
            auto r = row.removeFromLeft (each).reduced (0, 4);
            if (! isKnob (*c)) { c->body->setBounds (r.withSizeKeepingCentre (juce::jmin (r.getWidth() - 4, 92), 34)); continue; }
            c->label.setBounds (r.removeFromTop (18));
            c->body->setBounds (r);
        }
        if (page == 0) notes.setBounds (left.expanded (4, 0));
    }
}

// The window around it: everything scales together, unless the layout is loose

juce::AudioProcessorEditor* Base::createEditor() { return new Shell (*this); }

static constexpr double smallest = 0.3, largest = 3;

Shell::Shell (Base& b) : AudioProcessorEditor (b), frame (dynamic_cast<Frame*> (b.createFrame()))
{
    jassert (frame != nullptr);
    frame->shell = this;
    addAndMakeVisible (*frame);
    refit();
    setConstrainer (&limits);
    setResizable (true, true);
}

Shell::~Shell()
{
    frame->shell = nullptr;
    setConstrainer (nullptr);
}

void Shell::refit()
{
    stopTimer();
    const auto by = [] (int v, double k) { return juce::roundToInt (v * k); };
    const double own = frame->own;
    const auto size = frame->loose ? juce::Point<int> (frame->getWidth(), frame->getHeight()) : frame->shape();
    if (frame->loose) limits.setSizeLimits (by (frame->least.x, own), by (frame->least.y, own), by (3840, own), by (2160, own));
    else limits.setSizeLimits (by (size.x, smallest), by (size.y, smallest), by (size.x, largest), by (size.y, largest));
    limits.ratio = frame->loose ? 0 : size.x / (double) size.y;
    {
        const juce::ScopedValueSetter<bool> quiet (busy, true);
        setSize (by (size.x, own), by (size.y, own));
    }
    rested = { getWidth(), getHeight() };
    lay();
}

void Shell::resized()
{
    if (busy || frame == nullptr) return;
    if (! frame->loose)
    {
        const auto size = frame->shape();
        if (std::abs (getWidth() - size.x * frame->own) > 1 || std::abs (getHeight() - size.y * frame->own) > 1)
        {
            frame->own = juce::jlimit (smallest, largest, juce::jmin (getWidth() / (double) size.x, getHeight() / (double) size.y));
            frame->remember();
            startTimer (350);
        }
    }
    lay();
}

void Shell::settle()
{
    stopTimer();
    const juce::Point<int> now (getWidth(), getHeight());
    if (frame->loose || now == refused) return;
    const auto size = frame->shape();
    const double across = now.x / (double) size.x, down = now.y / (double) size.y;
    if (std::abs (now.x - size.x * frame->own) <= 1 && std::abs (now.y - size.y * frame->own) <= 1) { rested = now; return; }
    const bool wide = std::abs (now.x - rested.x) > 1, tall = std::abs (now.y - rested.y) > 1;
    double want = wide && ! tall ? across : tall && ! wide ? down : juce::jmin (across, down);
    if (const auto area = frame->screenArea(); ! area.isEmpty()) want = juce::jmin (want, juce::jmax (juce::jmin (across, down), juce::jmin (0.9 * area.getWidth() / size.x, 0.9 * area.getHeight() / size.y)));
    frame->own = juce::jlimit (smallest, largest, want);
    frame->remember();
    refused = now;
    refit();
    if (const auto* parent = getParentComponent(); parent != nullptr && (parent->getWidth() < getWidth() - 2 || parent->getHeight() < getHeight() - 2)) setSize (now.x, now.y);
}

void Shell::lay()
{
    const double own = frame->own;
    frame->juce::AudioProcessorEditor::setScaleFactor ((float) own);
    if (frame->loose) return frame->setBounds (0, 0, juce::roundToInt (getWidth() / own), juce::roundToInt (getHeight() / own));
    const auto size = frame->shape();
    frame->setBounds (juce::roundToInt ((getWidth() / own - size.x) / 2), juce::roundToInt ((getHeight() / own - size.y) / 2), size.x, size.y);
}
