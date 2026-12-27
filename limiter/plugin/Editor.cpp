#include "Editor.h"
#include "Advisor.h"
#include "Rack.h"

using juce::Colour;

static float decibels (float x) { return juce::Decibels::gainToDecibels (x, -100.0f); }

// Display

Display::Display (LimiterProcessor& p) : processor (p) { setTooltip ("Drag the white line to move the ceiling. Click anywhere else to read a peak, and click it again to clear it. Right-click, or click the scale, for more"); }

void Display::follow()
{
    seconds = processor.view ("seconds", 10);
    aim = processor.loudnessTarget();
    bottom = -(float) processor.view ("depth", 36);
    zero = processor.view ("zero", 0);
    marking = processor.view ("marks", 1) != 0;
}

void Display::menu()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&getLookAndFeel());
    m.addSectionHeader ("Height");
    for (int db : { 18, 36, 48, 60 }) m.addItem (juce::String (db) + " dB", true, processor.view ("depth", 36) == db, [this, db] { processor.show ("depth", db); });
    m.addSectionHeader ("Numbers count from");
    for (const auto& [at, name] : { std::pair { 0, "Full scale" }, std::pair { 20, "K-20" }, std::pair { 14, "K-14" }, std::pair { 12, "K-12" } }) m.addItem (name, true, processor.view ("zero", 0) == at, [this, at = at] { processor.show ("zero", at); });
    m.addSeparator();
    m.addItem ("Label the biggest reductions", true, marking, [this] { processor.show ("marks", marking ? 0 : 1); });
    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition());
}

Moment Display::read (int moment) const
{
    if (whole) { const int i = moment / juce::jmax (1, each); return i >= 0 && i < (int) shown.size() ? shown[(size_t) i] : Moment(); }
    auto m = processor.trace.at (moment);
    for (int i = juce::jmax (0, moment - 2); i <= moment + 2; ++i) m.down = juce::jmax (m.down, processor.trace.at (i).down);
    return m;
}

void Display::advance (double passed)
{
    const int width = getWidth();
    const int end = processor.trace.written(), span = total();
    constexpr double behind = 12;
    const double ahead = clock + passed * Trace::perSecond, off = end - behind - ahead;
    const double now = juce::jlimit (0.0, (double) end, std::abs (off) > Trace::perSecond / 2 ? end - behind : ahead + off * (1 - std::exp (-passed / 0.6)));
    clock = now;
    if (const bool all = seconds == 0; all != whole) { whole = all; pinned = -1; }
    float deep = 0;
    for (int i = juce::jmax (0, end - Trace::perSecond / 2); i < end; ++i) deep = juce::jmax (deep, processor.trace.at (i).down);
    hold -= passed;
    if (deep >= strongest || hold < 0) { strongest = deep; hold = 1; }
    marks.clear();
    if (whole)
    {
        const int per = processor.trace.story.read (kept), join = juce::jmax (1, (int) kept.size() / juce::jmax (1, width));
        shown.assign ((kept.size() + (size_t) join - 1) / (size_t) join, {});
        for (size_t i = 0; i < kept.size(); ++i) { auto& s = shown[i / (size_t) join]; s = i % (size_t) join == 0 ? kept[i] : most (s, kept[i]); }
        each = per * join;
        first = 0;
        start = 0;
        wide = (float) width / (float) juce::jmax ((size_t) 1, shown.size());
        mark (width);
        return;
    }
    each = juce::jmax (1, 2 * span / juce::jmax (1, width));
    first = juce::jmax (0, (int) now - span) / each;
    const float scale = (float) width / (float) span;
    wide = scale * (float) each;
    start = (float) width - (float) (scale * (now - first * each));
    shown.assign ((size_t) ((end + each - 1) / each - first), {});
    for (int i = juce::jmax (first * each, end - Trace::size + 32); i < end; ++i)
    {
        const auto m = processor.trace.at (i);
        auto& s = shown[(size_t) (i / each - first)];
        s = { juce::jmax (s.in, m.in), juce::jmax (s.out, m.out), juce::jmax (s.down, m.down), m.loud };
    }
    mark (width);
}

void Display::mark (int width)
{
    named = 0;
    if (! marking || shown.empty()) return;
    const int group = juce::jmax (1, (int) (130 / juce::jmax (0.001f, wide)));
    for (int i = 0; i < (int) shown.size(); ++i)
    {
        const int at = first + i, part = at / group;
        const float d = shown[(size_t) i].down;
        if (d < 1) continue;
        if (marks.empty() || marks.back().at / group != part) marks.push_back ({ at, d });
        else if (d > marks.back().down) marks.back() = { at, d };
    }
    const auto x = [&] (const Peak& p) { return start + (float) (p.at - first) * wide; };
    for (size_t i = 1; i < marks.size();)
    {
        if (x (marks[i]) - x (marks[i - 1]) >= 46) { ++i; continue; }
        marks.erase (marks.begin() + (std::ptrdiff_t) (marks[i].down > marks[i - 1].down ? i - 1 : i));
        i = juce::jmax ((size_t) 1, i - 1);
    }
    std::erase_if (marks, [&] (const Peak& p) { return x (p) < 60 || x (p) > (float) width - 140; });
    named = (int) marks.size();
}

void Display::draw (juce::Graphics& g, juce::Rectangle<float> area, float)
{
    g.setGradientFill (juce::ColourGradient (Skin::dusk, area.getCentreX(), 0, Skin::night, area.getCentreX(), area.getBottom(), false));
    g.fillRect (area);
    g.setFont (Skin::font (12));
    const float tall = 3 - bottom;
    for (int db = 0; db > (int) bottom; db -= bottom > -20 ? 3 : bottom > -40 ? 6 : 12)
    {
        g.setColour (Skin::rim.withAlpha (db == 0 ? 0.9f : 0.4f));
        g.fillRect (0.0f, place ((float) db), area.getWidth(), 1.0f);
        g.setColour (Skin::faint);
        g.drawText ((zero > 0 && db + zero > 0 ? "+" : "") + juce::String (db + zero), juce::Rectangle<float> (8, place ((float) db) + (db == 0 ? -15.0f : 2.0f), 40, 14), juce::Justification::left);
    }
    if (shown.size() > 1)
    {
        juce::Path in, out, down;
        const float base = area.getBottom();
        in.startNewSubPath (start, base);
        out.startNewSubPath (start, base);
        down.startNewSubPath (start, 0);
        for (size_t i = 0; i < shown.size(); ++i)
        {
            const float x = start + (float) i * wide;
            in.lineTo (x, place (decibels (shown[i].in)));
            out.lineTo (x, place (decibels (shown[i].out)));
            down.lineTo (x, juce::jmin (base, shown[i].down * area.getHeight() / tall));
        }
        const float last = juce::jmax (area.getRight(), start + (float) shown.size() * wide);
        in.lineTo (last, place (decibels (shown.back().in)));
        out.lineTo (last, place (decibels (shown.back().out)));
        down.lineTo (last, juce::jmin (base, shown.back().down * area.getHeight() / tall));
        for (auto* p : { &in, &out }) { p->lineTo (last, base); p->closeSubPath(); }
        down.lineTo (last, 0);
        down.closeSubPath();
        g.setColour (Skin::glass (4).withAlpha (0.34f));
        g.fillPath (in);
        g.setGradientFill (juce::ColourGradient (Skin::glass (3).withAlpha (0.62f), 0, place (0), Skin::glass (4).withAlpha (0.03f), 0, base, false));
        g.fillPath (out);
        g.setColour (Skin::glass (3).brighter (0.3f).withAlpha (0.8f));
        g.strokePath (out, juce::PathStrokeType (1.1f));
        g.setGradientFill (juce::ColourGradient (Skin::glass (2).withAlpha (0.80f), 0, 0, Skin::glass (0).withAlpha (0.55f), 0, area.getHeight() * 0.4f, false));
        g.fillPath (down);
        g.setColour (Skin::glass (0));
        g.strokePath (down, juce::PathStrokeType (1.3f));
        g.setFont (Skin::font (12));
        for (const auto& p : marks)
        {
            const float x = start + (float) (p.at - first) * wide, y2 = juce::jmin (base - 80, p.down * area.getHeight() / tall);
            const auto text = juce::Rectangle<float> (44, 17).withCentre ({ x, y2 + 13 });
            g.setColour (Skin::night.withAlpha (0.72f));
            g.fillRoundedRectangle (text, 4);
            g.setColour (Skin::glass (0));
            g.drawText (juce::String (-p.down, 1), text, juce::Justification::centred);
        }
        juce::Path loud;
        bool drawing = false;
        for (size_t i = 0; i < shown.size(); ++i)
        {
            const juce::Point<float> p (start + (float) i * wide, place (shown[i].loud));
            if (shown[i].loud < bottom) { drawing = false; continue; }
            if (drawing) loud.lineTo (p);
            else loud.startNewSubPath (p);
            drawing = true;
        }
        g.setColour (Skin::night.withAlpha (0.55f));
        g.strokePath (loud, juce::PathStrokeType (4.0f));
        g.setColour (Skin::ivory);
        g.strokePath (loud, juce::PathStrokeType (1.8f));
    }
    if (const float t = aim; t < 0 && t > bottom)
    {
        const float line[] { 5, 5 };
        g.setColour (Skin::ivory.withAlpha (0.55f));
        g.drawDashedLine ({ 0, place (t), area.getWidth(), place (t) }, line, 2, 1.0f);
        g.setFont (Skin::font (12));
        g.drawText ("Target " + juce::String (t, std::abs (t - std::round (t)) < 0.01f ? 0 : 1) + " LUFS", juce::Rectangle<float> (area.getRight() - 170, place (t) - 18, 160, 16), juce::Justification::right);
    }
    const float y = place (processor.value ("ceiling"));
    g.setGradientFill (juce::ColourGradient (Skin::ivory.withAlpha (0.0f), 0, y - 14, Skin::ivory.withAlpha (held ? 0.2f : 0.08f), 0, y, false));
    g.fillRect (0.0f, y - 14, area.getWidth(), 14.0f);
    g.setColour (Skin::ivory);
    g.fillRect (0.0f, y - 0.75f, area.getWidth(), 1.5f);
    g.setFont (Skin::font (13));
    g.drawText ("Ceiling " + processor.tree.getParameter ("ceiling")->getCurrentValueAsText() + (processor.on ("true") ? "TP" : ""), juce::Rectangle<float> (area.getRight() - 170, y + 4, 160, 18), juce::Justification::right);
    if (const int spot = pinned; spot >= 0)
    {
        const float x = across (spot);
        if (x < 0 || (whole && spot >= moments())) pinned = -1;
        else
        {
            const auto m = read (spot);
            g.setColour (Skin::ivory.withAlpha (0.8f));
            g.fillRect (x - 0.5f, 0.0f, 1.0f, area.getHeight());
            auto card = juce::Rectangle<float> (150, 72).withPosition (x + 162 > area.getWidth() ? x - 160 : x + 10, area.getHeight() * 0.42f);
            g.setColour (Skin::night.withAlpha (0.88f));
            g.fillRoundedRectangle (card, 7);
            g.setColour (Skin::rim);
            g.drawRoundedRectangle (card, 7, 1);
            card.reduce (12, 8);
            g.setFont (Skin::font (13.5f));
            const std::pair<const char*, float> rows[] { { "Driven to", decibels (m.in) }, { "Came out at", decibels (m.out) }, { "Turned down", -m.down } };
            for (const auto& [name, v] : rows)
            {
                const auto row = card.removeFromTop (18.6f);
                g.setColour (Skin::muted);
                g.drawText (name, row, juce::Justification::left);
                g.setColour (Skin::ivory);
                g.drawText (v < -90 ? juce::String ("--") : juce::String (std::abs (v) < 0.05f ? 0.0f : v, 1) + " dB", row, juce::Justification::right);
            }
        }
    }
    if (whole)
    {
        const int s = moments() / Trace::perSecond;
        g.setColour (Skin::muted);
        g.setFont (Skin::font (12));
        g.drawText ("Since the last restart, " + juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2), juce::Rectangle<float> (44, area.getBottom() - 24, 240, 16), juce::Justification::left);
    }
    g.setColour (Skin::ivory);
    g.setFont (Skin::font (28, Skin::light));
    g.drawText (juce::String (strongest < 0.05f ? 0.0f : -strongest, 1) + " dB", juce::Rectangle<float> (area.getCentreX() - 100, area.getBottom() - 52, 200, 34), juce::Justification::centred);
}

float Display::across (int moment) const { if (whole) return (float) getWidth() * (float) moment / (float) juce::jmax (1, moments()); return (float) getWidth() * (float) (1 - (clock - moment) / total()); }

void Display::mouseMove (const juce::MouseEvent& e) { setMouseCursor (near (e.position.y) ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor); }

void Display::mouseDown (const juce::MouseEvent& e)
{
    held = false;
    if (e.mods.isPopupMenu() || e.position.x < 34) return menu();
    held = near (e.position.y);
    if (! held)
    {
        if (pinned >= 0 && std::abs (across (pinned) - e.position.x) < 10) { pinned = -1; return; }
        if (whole)
        {
            pinned = juce::jlimit (0, juce::jmax (0, moments() - 1), (int) (e.position.x / (float) juce::jmax (1, getWidth()) * (float) moments()));
            return;
        }
        const double step = (double) total() / juce::jmax (1, getWidth());
        const int at = (int) (clock - (getWidth() - e.position.x) * step), reach = juce::jmax (2, (int) (6 * step)), end = processor.trace.written();
        int best = -1;
        float most = 0;
        for (int i = juce::jmax (0, at - reach); i <= juce::jmin (end - 1, at + reach); ++i)
            if (const auto m = processor.trace.at (i); m.in > most) { most = m.in; best = i; }
        pinned = best;
        return;
    }
    processor.undo.beginNewTransaction();
    processor.tree.getParameter ("ceiling")->beginChangeGesture();
}

void Display::mouseDrag (const juce::MouseEvent& e)
{
    if (! held) return;
    auto* p = processor.tree.getParameter ("ceiling");
    const float db = juce::jmap (e.position.y, (float) getHeight(), 0.0f, bottom.load(), 3.0f);
    p->setValueNotifyingHost (p->convertTo0to1 (juce::jlimit (-30.0f, 0.0f, (float) juce::roundToInt (db * 10) / 10)));
}

void Display::mouseUp (const juce::MouseEvent&)
{
    if (held) processor.tree.getParameter ("ceiling")->endChangeGesture();
    held = false;
}

// Meters

Meters::Meters (LimiterProcessor& p) : processor (p)
{
    setTitle ("Levels");
    addAndMakeVisible (restart);
    addAndMakeVisible (pause);
    restart.setTooltip ("Starts the loudness reading again");
    pause.setTooltip ("Holds the integrated loudness, the range and the highest values. The rest keeps moving");
    restart.onClick = [&p] { p.restartMeters(); };
    pause.onClick = [&p] { p.loudOut.paused = ! p.loudOut.paused; };
    pause.setColour (juce::TextButton::buttonOnColourId, Skin::glass (0));
}

std::pair<float, float> Meters::scale() const
{
    const float aim = processor.loudnessTarget(), middle = aim < 0 ? aim : -23, wide = processor.view ("scale", 18) == 9 ? 9.0f : 18.0f;
    return { middle - 2 * wide, middle + wide };
}

// Full scale is at the top. The kinds 16, 32 and 48 give their loud part half of the height, 112, 114 and 120 count from K-12, K-14 and K-20

float Meters::height (int kind, float db)
{
    if (kind > 100) return juce::jmap (db, (float) (-2 * (kind - 100) - 10), 0.0f, 0.0f, 1.0f);
    const float top = kind == 16 ? 5.0f : kind == 32 ? 10.0f : kind == 48 ? 15.0f : 30.0f, whole = (float) kind;
    return db > -top ? 1 + db / (2 * top) : (whole + db) / (whole - top) / 2;
}

std::vector<std::pair<float, juce::String>> Meters::ticks (int kind)
{
    std::vector<std::pair<float, juce::String>> all;
    if (kind > 100)
    {
        const int zero = kind - 100;
        for (int v = zero / 4 * 4; v >= -zero - 8; v -= 4) all.push_back ({ (float) (v - zero), (v > 0 ? "+" : "") + juce::String (v) });
        return all;
    }
    const auto list = kind == 16 ? std::vector<int> { 0, 1, 2, 3, 4, 5, 8, 12 } : kind == 32 ? std::vector<int> { 0, 2, 4, 6, 8, 10, 16, 24 } : kind == 48 ? std::vector<int> { 0, 3, 6, 9, 12, 15, 24, 36 } : std::vector<int> { 0, 6, 12, 18, 24, 36, 48 };
    for (int v : list) all.push_back ({ (float) -v, juce::String (-v) });
    return all;
}

float Meters::reading (int i) const
{
    const auto& l = processor.loudOut;
    return i == 0 ? processor.real (l.whole) : i == 1 ? processor.real (l.recent) : i == 2 ? processor.real (l.momentary) : -100;
}

void Meters::refresh (double passed)
{
    many = processor.speakers().surround() ? (size_t) processor.speakers().count : 2;
    for (size_t c = 0; c < many; ++c)
    {
        const float plain = many == 2 ? processor.peak (2 + (int) c) : processor.speakerOut ((int) c), exact = processor.truePeak ((int) c);
        const float db = juce::jmax (-80.0f, decibels (processor.view ("exact", 1) != 0 ? juce::jmax (plain, exact) : plain));
        firm[c] = juce::jmax (-80.0f, decibels (processor.firmness ((int) c)));
        level[c] = juce::jmax (db, level[c] - (float) (44 * passed));
        hold[c] = juce::jmax (db, hold[c] - (float) (8 * passed));
        const float taken = processor.cut ((int) c);
        cut[c] = juce::jmax (taken, cut[c] - (float) (44 * passed));
        deep[c] = juce::jmax (taken, deep[c] - (float) (4 * passed));
    }
    peak = decibels (processor.highest);
    down = processor.deepest;
    pause.setToggleState (processor.loudOut.paused, juce::dontSendNotification);
    repaint();
}

void Meters::resized()
{
    auto area = getLocalBounds().reduced (14, 12);
    auto low = area.removeFromBottom (62).removeFromBottom (28);
    restart.setBounds (low.removeFromLeft (72));
    low.removeFromLeft (6);
    pause.setBounds (low.removeFromLeft (62));
    area.removeFromBottom (6);
    bars = area.removeFromLeft (149);
    area.removeFromLeft (8);
    const int each = juce::jmin (62, area.getHeight() / 6);
    for (auto& r : rows) r = area.removeFromTop (each);
}

void Meters::mouseMove (const juce::MouseEvent& e)
{
    const bool aims = rows[0].contains (e.getPosition()), scales = bars.contains (e.getPosition());
    setMouseCursor (aims || scales ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    const int speaker = many > 2 && scales ? (int) ((float) (e.x - bars.getX()) * (float) many / 24) : -1;
    const bool own = speaker >= 0 && speaker < (int) many;
    const bool resets = rows[4].getUnion (rows[5]).contains (e.getPosition());
    setTooltip (own ? processor.speakers().labels[speaker] + ": peak " + juce::String (hold[(size_t) speaker], 1) + ", RMS " + juce::String (firm[(size_t) speaker], 1) + " dB" : aims ? "Click to make this loudness the target" : resets ? "Click to start this reading again" : scales ? "Click for the scales and more" : "");
    if (resets) setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void Meters::mouseDown (const juce::MouseEvent& e)
{
    if (bars.contains (e.getPosition()) || e.mods.isPopupMenu()) return menu();
    if (rows[4].contains (e.getPosition())) processor.highest = 0;
    if (rows[5].contains (e.getPosition())) processor.deepest = 0;
    if (const float v = reading (0); rows[0].contains (e.getPosition()) && v > -40) processor.aimFor (juce::jlimit (-40.0f, -5.0f, (float) juce::roundToInt (v * 10) / 10));
}

void Meters::menu()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&getLookAndFeel());
    const int wide = processor.view ("scale", 18), own = processor.view ("relative", 0);
    juce::PopupMenu levels;
    for (const auto& [kind, name] : { std::pair { 60, "60 dB, even" }, std::pair { 48, "48 dB, close at the top" }, std::pair { 32, "32 dB, close at the top" }, std::pair { 16, "16 dB, close at the top" }, std::pair { 120, "K-20" }, std::pair { 114, "K-14" }, std::pair { 112, "K-12" } })
        levels.addItem (name, true, processor.view ("bars", 60) == kind, [this, kind = kind] { processor.show ("bars", kind); });
    m.addSubMenu ("Output scale", levels);
    m.addItem ("Output shows true peaks", true, processor.view ("exact", 1) != 0, [this] { processor.show ("exact", processor.view ("exact", 1) != 0 ? 0 : 1); });
    m.addSectionHeader ("Loudness scale");
    m.addItem ("Close: 9 above the target, 18 below", true, wide == 9, [this] { processor.show ("scale", 9); });
    m.addItem ("Wide: 18 above, 36 below", true, wide != 9, [this] { processor.show ("scale", 18); });
    m.addSeparator();
    m.addItem ("Numbers as LUFS", true, own == 0, [this] { processor.show ("relative", 0); });
    m.addItem ("Numbers as distance from the target", processor.loudnessTarget() < 0, own != 0, [this] { processor.show ("relative", 1); });
    m.addSeparator();
    m.addItem ("Restart when playback starts", true, processor.restartsWithPlayback(), [this] { processor.restartWithPlayback (! processor.restartsWithPlayback()); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (*this).withTargetScreenArea (localAreaToGlobal (bars.withHeight (1).translated (0, 40))));
}

void Meters::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (Colour (0xff191b2c), 0, 0, Colour (0xff10121d), 0, (float) getHeight(), false));
    g.fillRect (getLocalBounds());
    g.setColour (Skin::rim);
    g.fillRect (0, 0, 1, getHeight());

    // Bars

    const auto& l = processor.loudOut;
    const auto area = bars.toFloat();
    const float top = area.getY() + 18, aim = processor.loudnessTarget();
    const auto [low, high] = scale();
    const int kind = processor.view ("bars", 60);
    const bool unity = processor.on ("unity");
    const bool relative = processor.view ("relative", 0) != 0 && aim < 0;
    const auto box = [&] (int i) { return juce::Rectangle<float> (area.getX() + (float) i * 13 + (i > 1 ? 24.0f : 0.0f) + (i > 3 ? 8.0f : 0.0f), top, 11, area.getBottom() - top); };
    const auto name = [&] (const char* text, int i) { g.setColour (Skin::muted); g.setFont (Skin::font (12)); g.drawText (text, box (i).withY (area.getY()).withHeight (15).expanded (4, 0), juce::Justification::centred); };
    const auto slot = [&] (int first, int c) { const float each = 24.0f / (float) many; return many == 2 ? box (first + c) : box (first).withX (box (first).getX() + (float) c * each).withWidth (each * 0.8f); };
    const auto fill = [&] (juce::Rectangle<float> b, float part, float held, juce::ColourGradient light)
    {
        const float round = juce::jmin (2.5f, b.getWidth() / 3);
        g.setColour (Skin::raised);
        g.fillRoundedRectangle (b, round);
        g.setGradientFill (light);
        if (part > 0) g.fillRoundedRectangle (b.withTop (b.getBottom() - b.getHeight() * juce::jmin (1.0f, part)), round);
        g.setColour (Skin::ivory.withAlpha (0.85f));
        if (held > 0) g.fillRect (b.withTop (b.getBottom() - b.getHeight() * juce::jmin (1.0f, held)).withHeight (1.5f));
    };
    if (many > 2)
    {
        g.setColour (Skin::muted);
        g.setFont (Skin::font (12));
        g.drawText ("Out", box (0).getUnion (box (1)).withY (area.getY()).withHeight (15).expanded (4, 0), juce::Justification::centred);
    }
    for (int c = 0; c < (int) many; ++c)
    {
        const auto m = (size_t) c;
        const auto b = slot (0, c);
        juce::ColourGradient light (Skin::glass (unity ? 0 : 2), 0, top, Skin::glass (unity ? 0 : 4), 0, area.getBottom(), false);
        if (! unity && kind > 100)
        {
            const double zero = 1 - (double) height (kind, (float) (100 - kind)), calm = 1 - (double) height (kind, (float) (96 - kind));
            light.addColour (zero, Skin::glass (2));
            light.addColour (zero + 0.001, Skin::glass (0));
            light.addColour (calm, Skin::glass (0));
            light.addColour (calm + 0.001, Skin::glass (3));
        }
        else if (! unity)
        {
            light.addColour (0.1, Skin::glass (0));
            light.addColour (0.35, Skin::glass (3));
        }
        if (many == 2) name (c == 0 ? "L" : "R", c);
        fill (b, 0, 0, light);
        auto soft = light;
        soft.multiplyOpacity (0.4f);
        g.setGradientFill (soft);
        const float round = juce::jmin (2.5f, b.getWidth() / 3);
        if (const float part = juce::jlimit (0.0f, 1.0f, height (kind, level[m])); part > 0) g.fillRoundedRectangle (b.withTop (b.getBottom() - b.getHeight() * part), round);
        g.setGradientFill (light);
        if (const float part = juce::jlimit (0.0f, 1.0f, height (kind, juce::jmin (firm[m], level[m]))); part > 0) g.fillRoundedRectangle (b.withTop (b.getBottom() - b.getHeight() * part), round);
        g.setColour (Skin::ivory.withAlpha (0.85f));
        if (const float part = juce::jmin (1.0f, height (kind, hold[m])); part > 0) g.fillRect (b.withTop (b.getBottom() - b.getHeight() * part).withHeight (1.5f));
    }
    g.setFont (Skin::font (10));
    for (const auto& [db, text] : ticks (kind))
    {
        const float y = area.getBottom() - (area.getBottom() - top) * height (kind, db);
        g.setColour (kind > 100 && std::abs (db + (float) (kind - 100)) < 0.01f ? Skin::ivory : Skin::faint);
        g.drawText (text, juce::Rectangle<float> (box (1).getRight() + 1, juce::jlimit (top - 2, area.getBottom() - 10, y - 6), 21, 12), juce::Justification::centred);
    }
    g.setColour (Skin::muted);
    g.setFont (Skin::font (12));
    g.drawText ("Cut", box (2).getUnion (box (3)).withY (area.getY()).withHeight (15).expanded (4, 0), juce::Justification::centred);
    for (int c = 0; c < (int) many; ++c)
    {
        const auto b = slot (2, c);
        const float round = juce::jmin (2.5f, b.getWidth() / 3);
        g.setColour (Skin::raised);
        g.fillRoundedRectangle (b, round);
        g.setGradientFill (juce::ColourGradient (Skin::glass (0), 0, top, Skin::glass (2), 0, top + b.getHeight() * 0.7f, false));
        g.fillRoundedRectangle (b.withHeight (b.getHeight() * juce::jmin (1.0f, cut[(size_t) c] / 18)), round);
        g.setColour (Skin::ivory.withAlpha (0.85f));
        if (deep[(size_t) c] > 0.05f) g.fillRect (b.withTop (top + b.getHeight() * juce::jmin (0.995f, deep[(size_t) c] / 18)).withHeight (1.5f));
    }
    const auto part = [low = low, high = high] (float v) { return (v - low) / (high - low); };
    const float middle = area.getBottom() - (area.getBottom() - top) * part (aim < 0 ? aim : -23);
    const std::tuple<const char*, float, float> loud[] { { "M", reading (2), processor.real (l.topMomentary) }, { "S", reading (1), processor.real (l.topRecent) }, { "I", reading (0), -100.0f } };
    for (int i = 0; i < 3; ++i)
    {
        const auto& [letter, now, most] = loud[i];
        juce::ColourGradient light (Skin::glass (2), 0, top, Skin::glass (4), 0, area.getBottom(), false);
        const double at = juce::jlimit (0.02, 0.98, (double) ((middle - top) / (area.getBottom() - top)));
        light.addColour (juce::jmax (0.01, at - 0.03), Skin::glass (0));
        light.addColour (juce::jmin (0.99, at + 0.03), Skin::glass (3));
        name (letter, i + 4);
        fill (box (i + 4), part (now), part (most), light);
    }
    g.setFont (Skin::font (10.5f));
    const float step = high - low > 40 ? 9.0f : 3.0f, zero = aim < 0 ? aim : -23;
    for (float v = zero - 4 * step; v <= high + 0.01f; v += step)
    {
        if (v < low - 0.01f) continue;
        const float y = area.getBottom() - (area.getBottom() - top) * part (v);
        const bool here = std::abs (v - zero) < 0.01f;
        g.setColour (here ? Skin::ivory : Skin::faint);
        const float shown = relative ? v - zero : v;
        g.drawText ((relative && shown > 0.01f ? "+" : "") + juce::String (juce::roundToInt (shown)), juce::Rectangle<float> (box (6).getRight() + 1, juce::jlimit (top - 2, area.getBottom() - 10, y - 6), 24, 12), juce::Justification::centredRight);
        if (here && aim < 0) g.fillRect (box (4).getX() - 2, y - 0.5f, box (6).getRight() - box (4).getX() + 4, 1.0f);
    }

    // Numbers

    const auto number = [] (float v) { return v <= -70 ? juce::String ("--") : juce::String (std::abs (v) < 0.05f ? 0.0f : v, 1); };
    const auto against = [&] (float v) { return ! relative || v <= -70 ? number (v) : (v - aim >= 0.05f ? "+" : "") + number (v - aim); };
    const juce::String unit = relative ? "LU" : "LUFS";
    const float heard = l.seconds, limit = processor.value ("ceiling");
    struct Row { juce::String name, text, side; Colour tint, note; };
    const bool wait = heard > 0 && ! l.settled;
    const Row all[] {
        { "Integrated, " + unit, against (reading (0)), l.paused ? "paused" : wait ? "measuring" : "", Skin::ivory, Skin::glass (0) },
        { "Short term", against (reading (1)), l.topRecent > -70 ? "max " + against (processor.real (l.topRecent)) : "", Skin::ivory, Skin::muted },
        { "Momentary", against (reading (2)), l.topMomentary > -70 ? "max " + against (processor.real (l.topMomentary)) : "", Skin::ivory, Skin::muted },
        { "Loudness range", heard < 10 ? "--" : juce::String (l.range.load(), 1), "LU", Skin::ivory, Skin::faint },
        { "True peak", number (peak), peak > 0.005f ? "over 0" : peak > limit + 0.1f ? "over ceiling" : "dBTP", peak > 0.005f ? Skin::glass (2) : peak > limit + 0.1f ? Skin::glass (0) : Skin::ivory, peak > 0.005f ? Skin::glass (2) : peak > limit + 0.1f ? Skin::glass (0) : Skin::faint },
        { "Most reduction", juce::String (down < 0.05f ? 0.0f : -down, 1), "dB", Skin::ivory, Skin::faint } };
    for (size_t i = 0; i < 6; ++i)
    {
        auto r = rows[i].toFloat();
        const auto& [title, text, side, tint, note] = all[i];
        g.setFont (Skin::font (12.5f));
        g.setColour (Skin::muted);
        g.drawText (title, r.removeFromTop (15), juce::Justification::left);
        const auto line = r.removeFromTop (i == 0 ? 30.0f : 25.0f);
        g.setColour (tint);
        g.setFont (Skin::font (i == 0 ? 28.0f : 21.0f, i == 0 ? Skin::medium : Skin::light));
        g.drawText (text, line, juce::Justification::left);
        g.setColour (note);
        g.setFont (Skin::font (12));
        g.drawText (side, line, juce::Justification::right);
    }
}

// Target

Target::Target (LimiterProcessor& p) : processor (p)
{
    addAndMakeVisible (choice);
    addAndMakeVisible (match);
    match.setTooltip ("Sets Gain from what has been heard so far to reach the target, measured as integrated loudness. Play the whole piece, or a loud part, first, and press it again to get closer");
    choice.onClick = [this] { menu(); };
    match.onClick = [this] { processor.match(); };
}

void Target::menu()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&getLookAndFeel());
    const float now = processor.loudnessTarget();
    for (auto [v, name] : { std::pair { -9.0f, "-9 LUFS, loud" }, std::pair { -14.0f, "-14 LUFS, most streaming" }, std::pair { -16.0f, "-16 LUFS, podcasts and Apple Music" }, std::pair { -23.0f, "-23 LUFS, European broadcast" }, std::pair { -24.0f, "-24 LUFS, American broadcast" } })
        m.addItem (name, true, std::abs (now - v) < 0.01f, [this, v = v] { processor.aimFor (v); });
    m.addSeparator();
    m.addItem ("Other...", [this] { ask(); });
    m.addItem ("No target", true, now >= 0, [this] { processor.aimFor (0); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (choice));
}

void Target::ask()
{
    box = std::make_unique<juce::AlertWindow> ("Loudness target", "In LUFS, from -40 to -5", juce::MessageBoxIconType::NoIcon, this);
    box->addTextEditor ("lufs", juce::String (juce::jmin (-5.0f, processor.loudnessTarget()), 1));
    box->addButton ("Set", 1, juce::KeyPress (juce::KeyPress::returnKey));
    box->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    box->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<Target> (this)] (int chosen)
    {
        if (safe == nullptr || safe->box == nullptr) return;
        if (const float v = safe->box->getTextEditorContents ("lufs").getFloatValue(); chosen == 1 && v < 0) safe->processor.aimFor (juce::jlimit (-40.0f, -5.0f, v));
        safe->box->setVisible (false);
    }));
}

void Target::refresh()
{
    const float t = processor.loudnessTarget(), now = processor.loudnessNow();
    const float missed = processor.missed();
    juce::String text = "No target";
    if (t < 0)
    {
        text = juce::String (t, std::abs (t - std::round (t)) < 0.01f ? 0 : 1) + " LUFS";
        if (missed != 0) text << (missed > 0 ? ", too loud by " : ", too quiet by ") << juce::String (std::abs (missed), 1) + " dB";
        else if (now > -70) text << "  " << (now - t >= 0.05f ? "+" : "") << juce::String (std::abs (now - t) < 0.05f ? 0.0f : now - t, 1);
    }
    if (choice.getButtonText() != text) choice.setButtonText (text);
    choice.setTooltip (missed > 0 ? "Gain cannot go below 0 dB, and the sound is still louder than the target there. Turn it down before the limiter"
                       : missed < 0 ? "Even the highest Gain does not reach the target. Turn the sound up before the limiter"
                                    : "The integrated loudness you are aiming for. It is drawn as a dashed line");
    match.setEnabled (t < 0 && processor.canMatch());
}

void Target::resized()
{
    auto r = getLocalBounds();
    match.setBounds (r.removeFromRight (56));
    r.removeFromRight (6);
    choice.setBounds (r);
}

// Editor

LimiterEditor::LimiterEditor (LimiterProcessor& p)
    : Frame (p, "A true peak limiter for mixing and mastering", { "Limit" },
             { { "style", "Style", "How the volume moves", 4, 0 },
               { "gain", "Gain", "Drives the sound into the ceiling", 0, 0 },
               { "look", "Lookahead", "How early the volume starts to dip before a peak. Longer is cleaner, shorter is louder", 4, 0 },
               { "attack", "Attack", "How long the sound must stay loud before the slow recovery takes over", 4, 0 },
               { "release", "Release", "How fast the slow recovery returns to full volume", 4, 0 },
               { "auto", "Auto release", "Recovers sooner on spiky sound and later on steady sound. Release sets the time for typical music", 4, 0 },
               { "fast", "Link peaks", "How far a peak on one side also turns down the other", 5, 0 },
               { "slow", "Link recovery", "How closely the two sides recover together", 5, 0 },
               { "ceiling", "Ceiling", "The level the output never passes", 3, 0 },
               { "true", "True peak", "Also keeps peaks between samples under the ceiling", 3, 0 }, { "unity", "Unity gain", "Takes the gain back off, so loudness does not sway your judgement. Turn off before export", 0, 0 },
               { "removed", "Removed", "Hear only what the limiter takes away", 2, 0 }, { "offset", "DC filter", "Removes a constant offset below 4 Hz", 4, 0 },
               { "bits", "Dither", "Adds a trace of noise when exporting to a lower bit depth. Use it last", 4, 0 }, { "shape", "Shaping", "Moves dither noise to where the ear is least sensitive. Strong moves the most, but adds the most noise in all", 5, 0 },
               { "steady", "Steady bass", "Holds the volume still on deep notes, so bass stays clean. A little quieter", 3, 0 },
               { "trigger", "Sidechain", "Also turns down when the sidechain input passes the ceiling", 5, 0 },
               { "over", "Oversampling", "Works out the limiting at a higher rate. Lowers distortion and peaks between samples when True peak is off, and changes little when it is on. Bands and Middle and sides do not need it. Adds delay and uses more of the processor: 32x takes close to half a core", 4, 0 } }),
      display (p), processor (p), meters (p), target (p)
{
    add (display);
    levels.setVisible (false);
    addAndMakeVisible (meters);
    addAndMakeVisible (target);
    addAndMakeVisible (smart);
    smart.setTooltip ("Listens to your loudest part and shows what each Gain would do to loudness and dynamics");
    smart.setColour (juce::TextButton::buttonOnColourId, Skin::glass (3));
    smart.onClick = [this] { advise (! advising()); };
    advisor = std::make_unique<Advisor> (p, skin);
    advisor->close.onClick = [this] { advise (false); };
    addChildComponent (*advisor);
    row = std::make_unique<Row> (p);
    row->open = [this] (int kind) { openStage (kind == opened ? -1 : kind); };
    addAndMakeVisible (*row);
    panel = std::make_unique<Panel> (p, skin);
    panel->close.onClick = [this] { openStage (-1); };
    addChildComponent (*panel);
    span.toFront (false);
    showsAll = true;
    slim = { 760, 420 };
    trade ("gain", "ceiling");
    begin (1240, 700, 1080, 640);
}

LimiterEditor::~LimiterEditor() { end(); }

void LimiterEditor::moved (double passed) { meters.refresh (passed); }

void LimiterEditor::advise (bool on)
{
    if (on && opened >= 0) openStage (-1);
    smart.setToggleState (on, juce::dontSendNotification);
    advisor->setVisible (on);
    resized();
    if (on) advisor->toFront (false);
}

void LimiterEditor::openStage (int kind)
{
    if (kind >= 0 && advising()) advise (false);
    opened = row->opened = kind;
    panel->turnTo (kind);
    panel->setVisible (kind >= 0);
    resized();
    if (kind >= 0) panel->toFront (false);
}

bool LimiterEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (Advisor::readable (f)) return true;
    return false;
}

void LimiterEditor::filesDropped (const juce::StringArray& files, int, int)
{
    if (compact()) return;
    advise (true);
    advisor->add (files);
}

void LimiterEditor::follow()
{
    target.refresh();
    display.follow();
    if (advisor->isVisible()) advisor->advance();
    row->advance();
    if (panel->isVisible()) panel->advance (row->reading (opened));
    for (const char* id : { "style", "attack", "release", "auto", "steady", "trigger" }) enable (id, processor.on ("limit"));
    enable ("over", processor.on ("limit") && processor.value ("limitbands") <= 0 && ! processor.on ("limitsides"));
    for (const char* id : { "fast", "slow" }) enable (id, ! alone() && processor.on ("limit") && ! processor.on ("limitsides"));
    enable ("shape", base.pick ("bits") > 0);
}

juce::String LimiterEditor::note() { return openwork::limiter::styles[(size_t) juce::jlimit (0, (int) openwork::limiter::styles.size() - 1, base.pick ("style"))].purpose; }

bool LimiterEditor::arrange (juce::Rectangle<int> area)
{
    const bool small = compact();
    if (small && advising()) return advise (false), true;
    if (small && opened >= 0) return openStage (-1), true;
    row->setVisible (! small);
    display.setVisible (! small && ! advising() && opened < 0);
    span.setVisible (! small);
    smart.setVisible (! small);
    notes.setVisible (! small);
    dock = small ? area.withTrimmedRight (318) : area.removeFromBottom (156);
    strip = {};
    if (! small) row->setBounds (area.removeFromBottom (82));
    advisor->setBounds (area);
    meters.setBounds (area.removeFromRight (318));
    display.setBounds (area);
    panel->setBounds (area);
    target.setBounds (meters.getX() + 14, meters.getBottom() - 74, 290, 28);
    span.setBounds (meters.getRight() - 72, meters.getBottom() - 40, 58, 28);
    smart.setBounds (meters.getX() + 160, meters.getBottom() - 40, 80, 28);
    if (small)
    {
        auto d = dock.reduced (16, 14);
        auto low = d.removeFromBottom (34 * 3 + 16);
        const int each = d.getWidth() / 4, tall = d.getHeight() / 2;
        auto one = d.removeFromTop (tall), two = d;
        for (const char* id : { "gain", "ceiling", "look", "attack" }) set (id, one.removeFromLeft (each).reduced (2, 2));
        two.reduce (each / 2, 0);
        for (const char* id : { "release", "fast", "slow" }) set (id, two.removeFromLeft (each).reduced (2, 2));
        const auto pair = [&] (std::initializer_list<const char*> ids)
        {
            auto row = low.removeFromTop (34);
            low.removeFromTop (8);
            const int w = (row.getWidth() - 8 * ((int) ids.size() - 1)) / (int) ids.size();
            for (const char* id : ids) { set (id, row.removeFromLeft (w)); row.removeFromLeft (8); }
        };
        pair ({ "style", "true", "unity" });
        pair ({ "auto", "steady", "trigger", "removed", "offset" });
        pair ({ "over", "bits", "shape" });
        return true;
    }
    auto d = dock.reduced (18, 16);
    auto left = d.removeFromLeft (170);
    set ("style", left.removeFromTop (34));
    left.removeFromTop (6);
    set ("auto", left.removeFromBottom (30));
    left.removeFromBottom (4);
    notes.setBounds (left.expanded (4, 0));
    d.removeFromLeft (12);
    auto end = d.removeFromRight (330);
    for (const auto& [a, b, c] : { std::array { "true", "steady", "unity" }, std::array { "trigger", "offset", "removed" }, std::array { "over", "bits", "shape" } })
    {
        auto row = end.removeFromTop (34);
        end.removeFromTop (10);
        set (a, row.removeFromLeft (106));
        set (c, row.removeFromRight (106));
        set (b, row.reduced (6, 0));
    }
    d.removeFromRight (12);
    const int each = d.getWidth() / 7;
    for (const char* id : { "gain", "look", "attack", "release", "fast", "slow", "ceiling" }) set (id, d.removeFromLeft (each).reduced (0, 4));
    return true;
}
