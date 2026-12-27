#include "Editor.h"
#include "Numbers.h"

using juce::Rectangle;
using namespace openwork::rider;

static constexpr int gap = 8;

static void card (juce::Graphics& g, Rectangle<float> r)
{
    g.setColour (Skin::panel);
    g.fillRoundedRectangle (r, 10);
    g.setColour (Skin::rim.withAlpha (0.7f));
    g.drawRoundedRectangle (r.reduced (0.5f), 10, 1);
}

static juce::String clock (double seconds)
{
    const auto s = (juce::int64) std::floor (std::abs (seconds));
    const auto two = [] (juce::int64 v) { return juce::String (v).paddedLeft ('0', 2); };
    return (seconds < 0 ? "-" : "") + (s >= 3600 ? juce::String (s / 3600) + ":" + two (s / 60 % 60) : juce::String (s / 60)) + ":" + two (s % 60);
}

static juce::String change (double db) { const auto t = fixed (db, 1); return (db > 0 && t != "0.0" ? "+" : "") + t + " dB"; }
static juce::String figure (double v) { return v <= -99 ? juce::String ("--") : fixed (v, 1); }
static juce::String exactly (double v) { const auto t = fixed (v, 2); return t.endsWithChar ('0') ? t.dropLastCharacters (1) : t; }

// Map

void Map::advance (double)
{
    view = processor.view();
    aim = processor.aim();
    target = processor.target();
    ceiling = processor.value ("ceiling");
    at = processor.position();
    older = processor.older();
    taking = processor.listening();
    reading = processor.reading();
    mode = processor.mode();
    marks = processor.marks();
    if (mode != RiderProcessor::live) return;
    const int n = processor.lived(), many = juce::jmin (n, RiderProcessor::history - 8);
    past.resize ((size_t) many);
    for (int i = 0; i < many; ++i) past[(size_t) i] = processor.past (n - many + i);
}

Map::Place Map::places (Rectangle<float> all)
{
    auto area = all.withTrimmedLeft (46).withTrimmedRight (12).withTrimmedTop (30).withTrimmedBottom (26);
    auto lane = area.removeFromBottom (area.getHeight() * 0.32f);
    area.removeFromBottom (22);
    return { area, lane };
}

double Map::reach (const RiderProcessor::View& v)
{
    double most = std::abs (v.fit.gain);
    for (float g : v.fit.curve) most = juce::jmax (most, (double) std::abs (g));
    return juce::jmax (6.0, 3 * std::ceil (most / 3 + 0.2));
}

int Map::slotAt (float x, const RiderProcessor::View& v) const
{
    const auto a = places (getLocalBounds().toFloat()).area;
    return juce::roundToInt ((v.from + juce::jlimit (0.0, 1.0, (double) (x - a.getX()) / a.getWidth()) * v.seconds) * slots);
}

juce::Point<float> Map::spot (double seconds) const
{
    const auto v = processor.view();
    const auto [a, lane] = places (getLocalBounds().toFloat());
    return { a.getX() + (float) ((seconds - v->from) / juce::jmax (0.01, v->seconds)) * a.getWidth(), juce::jmap ((float) openwork::rider::at (v->fit.curve, (seconds - v->from) * 10), (float) -reach (*v), (float) reach (*v), lane.getBottom(), lane.getY()) };
}

// The plan is changed by dragging up or down in the lower graph

static int nearest (const std::vector<Edit>& all, int slot)
{
    int best = -1;
    for (int i = 0; i < (int) all.size(); ++i)
        if (std::abs (all[(size_t) i].slot - slot) < 5 * slots && (best < 0 || std::abs (all[(size_t) i].slot - slot) < std::abs (all[(size_t) best].slot - slot))) best = i;
    return best;
}

void Map::mouseDown (const juce::MouseEvent& e)
{
    const auto v = processor.view();
    const auto lane = places (getLocalBounds().toFloat()).lane;
    pressed = processor.mode() == RiderProcessor::riding && ! v->fit.curve.empty() && lane.expanded (0, 6).contains (e.position);
    if (! pressed) return;
    const auto now = processor.marks();
    const int i = nearest (now.edits, slotAt (e.position.x, *v));
    slot = i < 0 ? slotAt (e.position.x, *v) : now.edits[(size_t) i].slot;
    from = i < 0 ? 0 : now.edits[(size_t) i].by;
    scale = 2 * reach (*v) / lane.getHeight();
    start = e.position.y;
}

void Map::mouseDrag (const juce::MouseEvent& e)
{
    hover = e.position.x;
    if (! pressed || (! held && std::abs (e.position.y - start) < 3)) return;
    if (! std::exchange (held, true)) processor.undo.beginNewTransaction();
    auto now = processor.marks();
    const auto same = [this] (const Edit& x) { return x.slot == slot; };
    if (std::none_of (now.edits.begin(), now.edits.end(), same)) now.edits.push_back ({ slot, 0 });
    std::find_if (now.edits.begin(), now.edits.end(), same)->by = juce::jlimit (-12.0, 12.0, from + (start - e.position.y) * scale);
    processor.mark (now);
}

void Map::mouseDoubleClick (const juce::MouseEvent& e)
{
    pressed = held = false;
    const auto v = processor.view();
    if (processor.mode() != RiderProcessor::riding || v->seconds <= 0) return;
    auto now = processor.marks();
    if (const int i = nearest (now.edits, slotAt (e.position.x, *v)); i >= 0)
    {
        processor.undo.beginNewTransaction();
        now.edits.erase (now.edits.begin() + i);
        processor.mark (now);
    }
}

// What happened in the last minutes, live

void Map::drawLive (juce::Graphics& g, Rectangle<float> all)
{
    const auto [area, lane] = places (all);
    const float wide = area.getWidth() / (float) RiderProcessor::history;
    const auto toY = [area = area] (float lufs) { return juce::jmap (juce::jlimit (-60.0f, 0.0f, lufs), -60.0f, 0.0f, area.getBottom(), area.getY()); };
    float most = 6;
    for (const auto& p : past) most = juce::jmax (most, 3 * std::ceil (std::abs (p.gain) / 3 + 0.2f));
    const auto toZ = [&, lane = lane] (float db) { return juce::jmap (db, -most, most, lane.getBottom(), lane.getY()); };
    g.setFont (Skin::font (11.5f));
    const auto mark = [&] (float y, float x, float w, const juce::String& t, float alpha)
    {
        g.setColour (Skin::rim.withAlpha (alpha));
        g.fillRect (x, y, w, 1.0f);
        g.setColour (Skin::faint);
        g.drawText (t, Rectangle<float> (0, y - 8, 38, 16), juce::Justification::centredRight);
    };
    for (int d = -10; d >= -50; d -= 10) mark (toY ((float) d), area.getX(), area.getWidth(), juce::String (d), 0.45f);
    g.setColour (Skin::night.withAlpha (0.6f));
    g.fillRect (lane);
    for (float d : { -most, 0.0f, most }) mark (toZ (d), lane.getX(), lane.getWidth(), (d > 0 ? "+" : "") + juce::String (juce::roundToInt (d)), d == 0 ? 0.9f : 0.45f);
    for (int m = 0; m <= 5; ++m)
    {
        const float x = area.getRight() - (float) (m * 600) * wide;
        g.setColour (Skin::rim.withAlpha (0.28f));
        g.fillRect (x, area.getY(), 1.0f, lane.getBottom() - area.getY());
        g.setColour (Skin::faint);
        g.drawText (m == 0 ? juce::String ("now") : juce::String (m) + " min ago", Rectangle<float> (70, 16).withCentre ({ juce::jlimit (area.getX() + 30, area.getRight() - 14, x), lane.getBottom() + 13 }), juce::Justification::centred);
    }
    const auto line = [&] (auto&& value)
    {
        juce::Path p;
        for (size_t i = 0; i < past.size(); i += 2)
        {
            const float x = area.getRight() - (float) (past.size() - i) * wide, y = value (past[i]);
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        return p;
    };
    g.setColour (Skin::glass (1).withAlpha (0.75f));
    g.strokePath (line ([&] (const auto& p) { return toY (p.before); }), juce::PathStrokeType (1.2f));
    g.setColour (Skin::glass (4));
    g.strokePath (line ([&] (const auto& p) { return toY (p.after); }), juce::PathStrokeType (1.8f));
    g.setColour (Skin::glass (3));
    g.strokePath (line ([&] (const auto& p) { return toZ (p.gain); }), juce::PathStrokeType (2));
    const float y = toY ((float) target), dash[] { 5, 5 };
    g.setColour (Skin::ivory.withAlpha (0.7f));
    g.drawDashedLine ({ area.getX(), y, area.getRight(), y }, dash, 2, 1.2f);
}

void Map::draw (juce::Graphics& g, Rectangle<float> all, float)
{
    g.fillAll (Skin::panel);
    if (view == nullptr) return;
    const auto& v = *view;
    const auto where = places (all);
    const auto area = where.area, lane = where.lane;
    float x = area.getX() + 8;
    const auto key = [&] (juce::Colour c, const juce::String& words, float wide)
    {
        g.setFont (Skin::font (12.5f));
        g.setColour (c);
        g.fillRoundedRectangle (x, 14, 14, 3, 1.5f);
        g.setColour (Skin::muted);
        g.drawText (words, Rectangle<float> (x + 20, 7, wide, 17), juce::Justification::centredLeft);
        x += wide + 28;
    };
    const auto legend = [&]
    {
        key (Skin::glass (1), "Short-term loudness before", 166);
        key (Skin::glass (4), "After", 36);
        if (aim != truePeak) key (Skin::ivory, juce::String ("Target, ") + juce::String (RiderProcessor::aimName (aim)).toLowerCase(), 150);
    };
    if (mode == RiderProcessor::live)
    {
        drawLive (g, all);
        legend();
        g.drawText ("Volume change, dB", lane.withY (lane.getY() - 20).withHeight (18).reduced (8, 0), juce::Justification::centredLeft);
        return;
    }
    if (v.seconds <= 0)
    {
        g.setColour (Skin::ivory);
        g.setFont (Skin::font (20, Skin::light));
        g.drawText (reading ? "Reading the file" : taking ? "Listening. Play the piece" : "Press Listen and play the piece from start to end", all.withTrimmedBottom (30), juce::Justification::centred);
        g.setColour (Skin::muted);
        g.setFont (Skin::font (14));
        if (! reading && ! taking) g.drawText ("Or open its file, or drop the file here", all.withTrimmedTop (30), juce::Justification::centred);
        return;
    }
    const auto toX = [&] (double seconds) { return area.getX() + (float) ((seconds - v.from) / v.seconds) * area.getWidth(); };
    const auto toY = [&] (double lufs) { return juce::jmap ((float) juce::jlimit (-60.0, 0.0, lufs), -60.0f, 0.0f, area.getBottom(), area.getY()); };
    const double reach = Map::reach (v);
    const auto toZ = [&] (double db) { return juce::jmap ((float) juce::jlimit (-reach, reach, db), (float) -reach, (float) reach, lane.getBottom(), lane.getY()); };

    // Grid

    g.setFont (Skin::font (11.5f));
    for (int d = -10; d >= -50; d -= 10)
    {
        g.setColour (Skin::rim.withAlpha (0.45f));
        g.fillRect (area.getX(), toY (d), area.getWidth(), 1.0f);
        g.setColour (Skin::faint);
        g.drawText (juce::String (d), Rectangle<float> (0, toY (d) - 8, 38, 16), juce::Justification::centredRight);
    }
    g.setColour (Skin::night.withAlpha (0.6f));
    g.fillRect (lane);
    for (double d : { -reach, 0.0, reach })
    {
        g.setColour (Skin::rim.withAlpha (d == 0 ? 0.9f : 0.45f));
        g.fillRect (lane.getX(), toZ (d), lane.getWidth(), 1.0f);
        g.setColour (Skin::faint);
        g.drawText ((d > 0 ? "+" : "") + juce::String (juce::roundToInt (d)), Rectangle<float> (0, toZ (d) - 8, 38, 16), juce::Justification::centredRight);
    }
    double step = 7200;
    for (double s : { 1.0, 5.0, 10.0, 30.0, 60.0, 120.0, 300.0, 600.0, 1800.0, 3600.0 })
        if (s / v.seconds * area.getWidth() > 58) { step = s; break; }
    for (double s = std::ceil (v.from / step) * step; s <= v.from + v.seconds; s += step)
    {
        g.setColour (Skin::rim.withAlpha (0.28f));
        g.fillRect (toX (s), area.getY(), 1.0f, lane.getBottom() - area.getY());
        g.setColour (Skin::faint);
        g.drawText (clock (s), Rectangle<float> (60, 16).withCentre ({ juce::jlimit (area.getX() + 14, area.getRight() - 14, toX (s)), lane.getBottom() + 13 }), juce::Justification::centred);
    }

    // Loudness

    const auto turned = [&] (double part) { return v.fit.curve.empty() ? v.fit.gain : openwork::rider::at (v.fit.curve, part * v.seconds * 10); };
    const auto line = [&] (int after, bool closed)
    {
        juce::Path p;
        const auto n = v.course.size();
        bool open = false;
        float x = area.getX();
        const auto shut = [&] { if (open && closed) { p.lineTo (x, area.getBottom()); p.closeSubPath(); } open = false; };
        for (size_t i = 0; i < n; ++i)
        {
            if (v.course[i] <= -150) { shut(); continue; }
            x = area.getX() + area.getWidth() * (float) (i + 1) / (float) n;
            const float y = toY (v.course[i] + (after != 0 ? turned ((double) (i + 1) / (double) n) : 0));
            if (open) p.lineTo (x, y);
            else if (closed) { p.startNewSubPath (x, area.getBottom()); p.lineTo (x, y); }
            else p.startNewSubPath (x, y);
            open = true;
        }
        shut();
        return p;
    };
    const auto blue = Skin::glass (1), violet = Skin::glass (4);
    g.setColour (blue.withAlpha (0.2f));
    g.fillPath (line (0, true));
    g.setColour (blue.withAlpha (0.6f));
    g.strokePath (line (0, false), juce::PathStrokeType (1));
    g.setColour (violet);
    g.strokePath (line (1, false), juce::PathStrokeType (1.8f, juce::PathStrokeType::curved));
    if (aim != truePeak)
    {
        const float y = toY (target), dash[] { 5, 5 };
        g.setColour (Skin::ivory.withAlpha (0.7f));
        g.drawDashedLine ({ area.getX(), y, area.getRight(), y }, dash, 2, 1.2f);
    }
    for (const auto& p : v.fit.above)
    {
        const float x = toX ((double) p.slot / Recorder::each);
        juce::Path mark;
        mark.addTriangle (x - 5, area.getY(), x + 5, area.getY(), x, area.getY() + 9);
        g.setColour (mode == RiderProcessor::riding && p.done <= 0 ? Skin::glass (2) : Skin::glass (0));
        g.fillPath (mark);
    }
    juce::Path fader;
    const int columns = juce::jmax (2, juce::jmin (4000, juce::jmax ((int) lane.getWidth(), (int) v.fit.curve.size())));
    for (int i = 0; i < columns; ++i)
    {
        const double part = (double) i / (columns - 1);
        const juce::Point<float> p (lane.getX() + (float) part * lane.getWidth(), toZ (turned (part)));
        if (i == 0) fader.startNewSubPath (p); else fader.lineTo (p);
    }
    auto body = fader;
    body.lineTo (lane.getRight(), toZ (0));
    body.lineTo (lane.getX(), toZ (0));
    body.closeSubPath();
    g.setColour (Skin::glass (3).withAlpha (0.14f));
    g.fillPath (body);
    if (mode == RiderProcessor::riding)
    {
        const float y = toZ (v.fit.gain), dash[] { 4, 5 };
        g.setColour (Skin::glass (3).withAlpha (0.55f));
        g.drawDashedLine ({ lane.getX(), y, lane.getRight(), y }, dash, 2, 1.1f);
    }
    g.setColour (Skin::glass (3));
    g.strokePath (fader, juce::PathStrokeType (2));
    if (mode == RiderProcessor::riding)
    {
        juce::Path some;
        const auto& marked = v.fit.against;
        const double last = juce::jmax (1.0, (double) marked.size() - 1);
        for (size_t k = 1; k < marked.size(); ++k)
        {
            if (! marked[k]) continue;
            const double a = (double) (k - 1) / last, b = (double) k / last;
            some.startNewSubPath (lane.getX() + (float) a * lane.getWidth(), toZ (turned (a)));
            some.lineTo (lane.getX() + (float) b * lane.getWidth(), toZ (turned (b)));
        }
        g.setColour (Skin::glass (0));
        g.strokePath (some, juce::PathStrokeType (2.6f));
    }
    if (mode == RiderProcessor::riding)
        for (const auto& e : marks.edits)
        {
            const double seconds = (double) e.slot / slots, part = (seconds - v.from) / v.seconds;
            if (part < 0 || part > 1) continue;
            const auto dot = Rectangle<float> (13, 13).withCentre ({ toX (seconds), toZ (turned (part)) });
            g.setColour (Skin::glass (3));
            g.fillEllipse (dot);
            g.setColour (Skin::ivory);
            g.drawEllipse (dot, 2);
        }

    if (older > v.from && older < v.from + v.seconds)
    {
        const float edge = toX (older);
        g.setColour (Skin::panel.withAlpha (0.6f));
        g.fillRect (Rectangle<float> (edge, area.getY(), area.getRight() - edge, lane.getBottom() - area.getY()));
        g.setColour (Skin::glass (0));
        g.fillRect (edge, area.getY(), 1.5f, lane.getBottom() - area.getY());
    }

    // Words

    legend();
    if (! v.fit.above.empty()) key (Skin::glass (0), mode == RiderProcessor::riding ? "Peak turned down" : "Peak in the way", 110);
    g.setColour (Skin::muted);
    g.setFont (Skin::font (12.5f));
    const auto above = lane.withY (lane.getY() - 20).withHeight (18).reduced (8, 0);
    g.drawText (mode == RiderProcessor::riding ? "Volume change, dB. Drag up or down to change it" : "Volume change, dB", above, juce::Justification::centredLeft);
    if (mode == RiderProcessor::riding) g.drawText ("Whole piece " + change (v.fit.gain) + (v.fit.building > 0.005 ? ". Yellow: down in a build-up, " + juce::String (juce::roundToInt (100 * v.fit.building)) + " %" : juce::String (", the ride moves around it")), above, juce::Justification::centredRight);
    const auto stand = [&] (float where, juce::Colour c)
    {
        g.setColour (c);
        g.fillRect (where, area.getY(), 1.0f, lane.getBottom() - area.getY());
    };
    if (at >= v.from && at <= v.from + v.seconds) stand (toX (at), Skin::ivory.withAlpha (0.55f));
    if (const float h = hover; h >= area.getX() && h <= area.getRight())
    {
        stand (h, Skin::ivory.withAlpha (0.3f));
        const double part = (h - area.getX()) / area.getWidth();
        const float now = v.course[(size_t) juce::jlimit (0, (int) v.course.size() - 1, (int) (part * (double) v.course.size()))];
        const auto words = clock (v.from + part * v.seconds) + "   " + (now <= -150 ? juce::String ("not heard") : figure (now) + " to " + figure (now + turned (part)) + " LUFS");
        const auto tag = Rectangle<float> (juce::jmin (h + 8, area.getRight() - 178), area.getY() + 14, 178, 20);
        g.setColour (Skin::raised);
        g.fillRoundedRectangle (tag, 5);
        g.setColour (Skin::ivory);
        g.drawText (words, tag, juce::Justification::centred);
    }
}

// Board

void Board::resized()
{
    auto r = getLocalBounds();
    r.removeFromTop (22);
    for (auto& one : rows) one = r.removeFromTop (juce::jlimit (30, 42, getHeight() / 9));
    spread = r.removeFromTop (juce::jlimit (28, 38, getHeight() / 10));
    r.removeFromTop (12);
    box = r.removeFromTop (juce::jmin (r.getHeight(), 98));
}

int Board::at (juce::Point<int> p) const
{
    for (int i = 0; i < aims; ++i) if (rows[(size_t) i].contains (p)) return i;
    return -1;
}

void Board::mouseMove (const juce::MouseEvent& e)
{
    if (std::exchange (hover, at (e.getPosition())) != at (e.getPosition())) repaint();
    if (processor.mode() == RiderProcessor::live) hover = -1;
    setMouseCursor (hover >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    setTooltip (hover >= 0 ? juce::String ("Click to aim for the ") + juce::String (RiderProcessor::aimName (hover)).toLowerCase() : spread.contains (e.getPosition()) ? "How far quiet and loud passages lie apart. A symphony often has 10 to 20 LU, pop about 6. It is shown so you can see what the ride takes away" : juce::String());
}

void Board::mouseDown (const juce::MouseEvent& e)
{
    if (const int i = at (e.getPosition()); i >= 0 && processor.mode() != RiderProcessor::live && i != processor.pick ("aim"))
    {
        processor.undo.beginNewTransaction();
        processor.put ("aim", (float) i);
    }
}

void Board::refresh()
{
    view = processor.view();
    const auto& f = view->fit;
    const int aim = processor.aim();
    const auto goal = exactly (processor.target()) + " " + RiderProcessor::unitOf (aim);
    known = f.any;
    good = f.any && f.missing() < 0.05;
    if (processor.mode() == RiderProcessor::live)
    {
        const auto after = processor.liveAfter();
        const double off = after[integrated] - processor.target();
        known = after[integrated] > -70;
        good = known && std::abs (off) < 1;
        if (! known) words = "Waiting for sound. It adapts by itself.";
        else words = "Now " + change (processor.volume()) + ". So far " + fixed (after[integrated], 1) + " LUFS, " + (std::abs (off) < 0.05 ? juce::String ("on the target") : fixed (std::abs (off), 1) + " dB " + (off > 0 ? "above" : "below") + " the target." ) + (after[truePeak] > -1 ? " Peaks reach " + fixed (after[truePeak], 1) + " dBTP: put a limiter behind it." : juce::String());
        return repaint();
    }
    if (const auto t = processor.trouble(); t.isNotEmpty()) { words = t + "."; good = false; known = true; }
    else if (processor.reading()) words = "Reading the file.";
    else if (processor.listening()) words = "Listening, " + clock (view->heard) + " so far. The volume changes when you stop.";
    else if (view->seconds <= 0) words = "Nothing heard yet.";
    else if (! f.any) words = "Only silence was heard.";
    else if (processor.mode() == RiderProcessor::riding)
    {
        const double over = f.after[truePeak] - processor.value ("ceiling"), off = f.after[(size_t) aim] - processor.target();
        const auto turned = std::count_if (f.above.begin(), f.above.end(), [] (const Peak& p) { return p.done > 0; });
        double most = 0;
        for (const auto& p : f.above) most = juce::jmax (most, p.done);
        const bool there = std::abs (off) < 0.06;
        good = there && over < 0.06 && turned < 7;
        if (! there) words = "Ends at " + fixed (f.after[(size_t) aim], 1) + " " + RiderProcessor::unitOf (aim) + ", the closest it gets while single peaks are turned down.";
        else if (over >= 0.06) words = "Reaches " + goal + ", but passes the ceiling by " + fixed (over, 1) + " dB. Lower the target by as much, or allow more for single peaks.";
        else if (turned == 0) words = "Reaches " + goal + " under the ceiling.";
        else words = "Reaches " + goal + " under the ceiling. " + (turned == 1 ? juce::String ("One peak is") : juce::String (turned) + " peaks are") + " turned down, by " + fixed (most, 1) + " dB at most." + (turned > 6 ? " A lower target would leave more of them alone." : "");
        if (processor.lost()) { good = false; words = "This host does not tell where the song is, so the ride cannot follow it. One volume is used."; }
    }
    else if (good) words = "Reaches " + goal + " with " + change (f.gain) + " for the whole piece.";
    else words = "The ceiling stops it " + fixed (f.missing(), 1) + " dB short of " + goal + ". " + (f.above.size() == 1 ? juce::String ("One peak is") : juce::String (f.above.size()) + " peaks are") + " in the way.";
    if (known && processor.strange() && ! processor.listening()) { good = false; words = "The sound no longer fits what was heard. Listen again."; }
    else if (const double from = processor.older(); known && from >= 0 && ! processor.listening()) { good = false; words += " From " + clock (from) + " on it is still the older sound."; }
    repaint();
}

void Board::paint (juce::Graphics& g)
{
    if (view == nullptr) return;
    const bool lives = processor.mode() == RiderProcessor::live;
    const auto first = lives ? processor.liveBefore() : view->fit.before, second = lives ? processor.liveAfter() : view->fit.after;
    const int aim = processor.aim(), last = getWidth() - 8, before = last - 84;
    const auto cell = [&] (Rectangle<int> r, int right) { return r.withLeft (right - 78).withRight (right); };
    g.setColour (Skin::faint);
    g.setFont (Skin::font (12));
    const auto head = getLocalBounds().removeFromTop (20);
    g.drawText ("Before", cell (head, before), juce::Justification::centredRight);
    g.drawText ("After", cell (head, last), juce::Justification::centredRight);
    for (int i = 0; i < aims; ++i)
    {
        const auto r = rows[(size_t) i];
        const bool on = i == aim;
        if (on || i == hover)
        {
            g.setColour (on ? Skin::glass (4).withAlpha (0.2f) : Skin::raised.withAlpha (0.6f));
            g.fillRect (r);
        }
        g.setColour (on ? Skin::glass (4) : Skin::rim.withAlpha (0.6f));
        if (on) g.fillRect (r.withWidth (3)); else g.fillRect (r.withHeight (1));
        g.setColour (on ? Skin::ivory : Skin::muted);
        g.setFont (Skin::font (13.5f));
        g.drawText (RiderProcessor::aimName (i), r.withTrimmedLeft (11), juce::Justification::centredLeft);
        g.drawText (figure (first[(size_t) i]), cell (r, before), juce::Justification::centredRight);
        g.setColour (Skin::ivory);
        g.setFont (Skin::font (18, Skin::bold));
        g.drawText (figure (second[(size_t) i]), cell (r, last), juce::Justification::centredRight);
    }
    g.setColour (Skin::rim.withAlpha (0.6f));
    g.fillRect (spread.withHeight (1));
    g.setColour (Skin::muted);
    g.setFont (Skin::font (13.5f));
    g.drawText ("Loudness range", spread.withTrimmedLeft (11), juce::Justification::centredLeft);
    const auto reach = [] (double v) { return v > 0.05 ? fixed (v, 1) + " LU" : juce::String ("--"); };
    const double wide = lives ? processor.loudIn.range.load() : view->fit.rangeBefore, now = lives ? processor.loudOut.range.load() : view->fit.rangeAfter;
    g.drawText (reach (wide), cell (spread, before), juce::Justification::centredRight);
    g.setColour (Skin::ivory);
    g.drawText (reach (now), cell (spread, last), juce::Justification::centredRight);
    if (words.isEmpty() || box.getHeight() < 30) return;
    const auto b = box.toFloat();
    g.setColour (Skin::raised.withAlpha (0.7f));
    g.fillRoundedRectangle (b, 8);
    g.setColour (! known ? Skin::faint : good ? Skin::glass (3) : Skin::glass (0));
    g.fillRoundedRectangle (b.withWidth (3), 1.5f);
    g.setColour (Skin::ivory);
    g.setFont (Skin::font (14));
    g.drawFittedText (words, box.reduced (13, 8), juce::Justification::centredLeft, 4, 1);
}

// Single peaks

Rectangle<int> Hits::chip (int i) const
{
    const int wide = 104, tall = 26, across = juce::jmax (1, (getWidth() + 6) / (wide + 6));
    return { i % across * (wide + 6), i / across * (tall + 5), wide, tall };
}

void Hits::refresh()
{
    const auto now = processor.view();
    if (std::exchange (view, now) != now) repaint();
}

void Hits::paint (juce::Graphics& g)
{
    if (view == nullptr) return;
    const auto& all = view->fit.above;
    g.setFont (Skin::font (13));
    if (all.empty())
    {
        g.setColour (Skin::faint);
        g.drawText (view->fit.any ? "None above the ceiling" : "Nothing heard yet", getLocalBounds().removeFromTop (22), juce::Justification::centredLeft);
        return;
    }
    int shown = 0;
    while (shown < (int) all.size() && chip (shown).getBottom() <= getHeight()) ++shown;
    if (shown < (int) all.size()) --shown;
    for (int i = 0; i < juce::jmin (shown + 1, (int) all.size()); ++i)
    {
        const auto& p = all[(size_t) i];
        const bool rest = i == shown, on = ! rest && p.done > 0;
        g.setColour (on ? Skin::glass (4).withAlpha (0.35f) : Skin::raised);
        g.fillRoundedRectangle (chip (i).toFloat(), 6);
        g.setColour (on ? Skin::ivory : Skin::muted);
        g.drawText (rest ? "and " + juce::String ((int) all.size() - shown) + " more" : clock ((double) p.slot / slots) + "   " + (on ? "-" + fixed (p.done, 1) + " dB" : p.lasting() ? juce::String ("long") : juce::String ("left")), chip (i), juce::Justification::centred);
    }
}

void Hits::mouseDown (const juce::MouseEvent& e)
{
    if (view == nullptr) return;
    for (int i = 0; i < (int) view->fit.above.size(); ++i)
    {
        const auto& p = view->fit.above[(size_t) i];
        if (! chip (i).contains (e.getPosition()) || chip (i + 1).getBottom() > getHeight() + 40 || p.lasting()) continue;
        auto now = processor.marks();
        const auto close = [&] (int s) { return std::abs (s - p.slot) <= spareReach * slots; };
        const auto kept = std::remove_if (now.spared.begin(), now.spared.end(), close);
        if (kept != now.spared.end()) now.spared.erase (kept, now.spared.end());
        else now.spared.push_back (p.slot);
        processor.undo.beginNewTransaction();
        return processor.mark (now);
    }
}

// Window

RiderEditor::RiderEditor (RiderProcessor& p)
    : Frame (p, "Hears the whole piece, then sets its volume", {},
             { { "wholegoal", "Integrated", "The loudness of the whole piece you are aiming for. Click the number to type it in", 4, 0 },
               { "shortgoal", "Max short-term", "How loud the loudest three seconds should be. Click the number to type it in", 4, 0 },
               { "momentgoal", "Max momentary", "How loud the loudest 0.4 seconds should be. Click the number to type it in", 4, 0 },
               { "peakgoal", "True peak", "Where the highest peak should stand. Click the number to type it in", 4, 0 },
               { "ceiling", "Ceiling", "The true peak that is never passed, whatever you aim for. Click the number to type it in", 0, 0 },
               { "ride", "Ride", "How far quiet and loud passages are brought together. At 0 % only single peaks are turned down", 4, 0 },
               { "down", "Most down", "The most a loud passage is turned down", 1, 0 },
               { "up", "Most up", "The most a quiet passage is turned up", 3, 0 },
               { "fall", "Down speed", "How fast the volume may go down. Slower moves begin earlier before a loud passage", 1, 0 },
               { "rise", "Up speed", "How fast the volume may come back. It never rises while the sound dies away", 3, 0 },
               { "floor", "No lift below", "Sound this quiet is not turned up, so the noise of the room stays where it is", 2, 0 },
               { "hits", "Most", "The most a single peak may be turned down to stay under the ceiling", 2, 0 },
               { "time", "Time", "How much of what was just heard counts. Longer is calmer", 4, 0 },
               { "livedown", "Most down", "The most it turns down", 1, 0 },
               { "liveup", "Most up", "The most it turns up", 3, 0 },
               { "hold", "Hold below", "The volume stands still while the sound is quieter than this, so pauses are not pulled up", 2, 0 } },
             false, false),
      map (p), board (p), hits (p), processor (p)
{
    levels.setVisible (false);
    notes.setVisible (false);
    add (map);
    addAndMakeVisible (board);
    addAndMakeVisible (hits);
    const char* const about[] { "Changes the whole piece by the same amount", "Plans a fader move for the whole piece from what was heard", "Follows the sound as it comes, without hearing it first" };
    for (int i = 0; i < 3; ++i)
    {
        auto& t = modes[(size_t) i];
        t.setTooltip (about[i]);
        t.setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
        t.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < 2 ? juce::Button::ConnectedOnRight : 0));
        t.onClick = [&p, i] { p.undo.beginNewTransaction(); p.put ("mode", (float) i); };
        addAndMakeVisible (t);
    }
    here.setTooltip ("The piece in the file starts at the song position of your host. Put the cursor there first");
    here.onClick = [&p] { p.startHere(); };
    drop.setTooltip ("You stopped before the end of what was heard earlier. If the piece is shorter now, remove the rest. If you only updated a part, leave it");
    drop.onClick = [&p] { p.dropOlder(); };
    for (auto* t : { &here, &ear, &browse, &forget, &drop }) addAndMakeVisible (t);
    ear.setColour (juce::TextButton::buttonOnColourId, Skin::glass (3));
    ear.setTooltip ("Press this and play the piece. It stops by itself when playback or a render stops. Listen again from just before a change, and only what you play is measured anew");
    ear.onClick = [&p] { p.listen (! p.listening()); };
    browse.setTooltip ("Measures a file instead of listening. You can also drop it on the window");
    browse.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Open the file", juce::File (processor.library.settings.get ("folder")), "*.wav;*.flac;*.mp3;*.aif;*.aiff;*.ogg");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe = SafePointer<RiderEditor> (this)] (const juce::FileChooser& c)
        {
            const auto f = c.getResult();
            if (safe == nullptr || f == juce::File()) return;
            safe->processor.library.settings.set ("folder", f.getParentDirectory().getFullPathName());
            safe->processor.open (f);
        });
    };
    forget.setTooltip ("Forgets what was heard. The volume goes back to 0 dB");
    forget.onClick = [&p] { if (p.mode() == RiderProcessor::live) p.restartMeters(); else p.forget(); };
    tale.setFont (Skin::font (15));
    tale.setJustificationType (juce::Justification::topLeft);
    tale.setColour (juce::Label::textColourId, Skin::muted);
    tale.setMinimumHorizontalScale (1);
    addAndMakeVisible (tale);
    begin (1240, 760, 1060, 600);
}

bool RiderEditor::arrange (Rectangle<int> area)
{
    dock = strip = {};
    area.reduce (gap, gap);
    auto below = area.removeFromBottom (170);
    area.removeFromBottom (gap);
    side = area.removeFromRight (316);
    area.removeFromRight (gap);
    auto top = area.removeFromTop (34);
    area.removeFromTop (gap - 2);
    for (auto& t : modes) t.setBounds (top.removeFromLeft (110));
    drop.setBounds (top.withLeft (top.getRight() - 170));
    here.setBounds (top.removeFromRight (100));
    map.setBounds (area);
    auto r = side.reduced (12);
    auto row = r.removeFromBottom (30);
    ear.setBounds (row.removeFromLeft (100));
    row.removeFromLeft (6);
    forget.setBounds (row.removeFromRight (72));
    row.removeFromRight (6);
    browse.setBounds (row);
    r.removeFromBottom (8);
    r.removeFromTop (20);
    board.setBounds (r);
    const int mode = laid = processor.mode();
    const auto cut = [&] (int wide) { auto one = below.removeFromLeft (wide); below.removeFromLeft (gap); return one; };
    middle = peaks = {};
    const int spare = getWidth() - 1060;
    aims = cut (mode == RiderProcessor::live ? 116 : mode == RiderProcessor::riding ? 206 + spare / 9 : 330);
    if (mode != RiderProcessor::oneVolume) middle = cut (478 + spare / 3);
    if (mode == RiderProcessor::riding) peaks = below;
    happens = mode == RiderProcessor::riding ? Rectangle<int>() : below;
    const auto dials = [&] (Rectangle<int> r, std::initializer_list<const char*> ids)
    {
        r = r.reduced (6, 0).withTrimmedTop (34).withTrimmedBottom (10);
        const int each = r.getWidth() / (int) ids.size();
        for (const char* id : ids) set (id, r.removeFromLeft (each).withSizeKeepingCentre (juce::jmin (each, 110), r.getHeight()));
    };
    for (int i = 0; i < openwork::rider::aims; ++i)
        if (mode == RiderProcessor::live) dials (aims, { RiderProcessor::targetId (i) }); else dials (aims, { RiderProcessor::targetId (i), "ceiling" });
    if (mode == RiderProcessor::riding) dials (middle, { "ride", "down", "up", "fall", "rise", "floor" });
    if (mode == RiderProcessor::live) dials (middle, { "time", "livedown", "liveup", "fall", "rise", "hold" });
    tale.setBounds (happens.reduced (9, 0).withTrimmedTop (32).withTrimmedBottom (8));
    if (mode == RiderProcessor::riding)
    {
        auto r = peaks;
        dials (r.removeFromLeft (100), { "hits" });
        hits.setBounds (r.reduced (6, 0).withTrimmedTop (36).withTrimmedBottom (10));
    }
    return true;
}

void RiderEditor::paint (juce::Graphics& g)
{
    Frame::paint (g);
    const auto name = [&g] (const juce::String& words, Rectangle<int> r)
    {
        card (g, r.toFloat());
        g.setColour (Skin::muted);
        g.setFont (Skin::font (13, Skin::bold));
        g.drawText (words, r.reduced (13, 0).withTrimmedTop (9).withHeight (20), juce::Justification::centredLeft);
    };
    const int mode = processor.mode();
    name (mode == RiderProcessor::live ? "Since the last restart" : "Click a row to aim for it", side);
    name ("Aim for", aims);
    if (mode == RiderProcessor::riding) { name ("Riding", middle); name ("Single peaks: click one to leave it alone", peaks); }
    if (mode == RiderProcessor::live) name ("Levelling", middle);
    if (mode != RiderProcessor::riding) name (mode == RiderProcessor::live ? "Good to know" : "What happens", happens);
}

void RiderEditor::follow()
{
    const int mode = processor.mode();
    if (laid != mode) { resized(); repaint(); }
    for (int i = 0; i < openwork::rider::aims; ++i) show (RiderProcessor::targetId (i), i == processor.aim());
    show ("ceiling", mode != RiderProcessor::live);
    for (const char* id : { "ride", "down", "up", "floor", "hits" }) show (id, mode == RiderProcessor::riding);
    for (const char* id : { "time", "livedown", "liveup", "hold" }) show (id, mode == RiderProcessor::live);
    for (const char* id : { "fall", "rise" }) show (id, mode != RiderProcessor::oneVolume);
    for (int i = 0; i < 3; ++i) modes[(size_t) i].setToggleState (i == mode, juce::dontSendNotification);
    hits.setVisible (mode == RiderProcessor::riding);
    tale.setVisible (mode != RiderProcessor::riding);
    hits.refresh();
    drop.setVisible (mode != RiderProcessor::live && processor.older() >= 0 && ! processor.listening());
    here.setVisible (mode == RiderProcessor::riding && processor.source().isNotEmpty());
    for (auto* t : { &ear, &browse }) t->setVisible (mode != RiderProcessor::live);
    if (const juce::String words = mode == RiderProcessor::live ? "Restart" : "Forget"; forget.getButtonText() != words) forget.setButtonText (words);
    const bool on = processor.listening();
    ear.setToggleState (on, juce::dontSendNotification);
    const auto now = processor.view();
    if (const juce::String words = on ? "Stop" : now->seconds > 0 && processor.source().isEmpty() ? "Listen again" : "Listen"; ear.getButtonText() != words) ear.setButtonText (words);
    ear.setEnabled (! processor.reading());
    browse.setEnabled (! on && ! processor.reading());
    forget.setEnabled (mode == RiderProcessor::live || (! on && now->seconds > 0));
    board.refresh();
    tell();
}

void RiderEditor::tell()
{
    const auto v = processor.view();
    const auto& f = v->fit;
    juce::String s;
    if (processor.mode() == RiderProcessor::live) s = "It only looks back, so it reacts late. Below Hold below the volume stands still, so pauses and room sound are not pulled up. The first seconds start without any change.";
    else if (f.any)
    {
        const auto goal = exactly (processor.target()) + " " + RiderProcessor::unitOf (processor.aim());
        s << "The whole piece changes by " << change (f.gain) << ". The difference between quiet and loud stays exactly as it was recorded.";
        if (f.missing() >= 0.05) s << " To reach " << goal << " it would need " << change (f.wish) << ", and the highest peak would then stand at " << fixed (f.before[truePeak] + f.wish, 1) << " dBTP.";
        s << "\n\n" << (processor.source().isNotEmpty() ? "Measured from " + processor.source() + ", " + clock (v->heard) + "." : "Heard " + clock (v->heard) + ", from " + clock (v->from) + " to " + clock (v->from + v->seconds) + (v->seconds - v->heard > 0.5 ? ". Parts in between were not heard." : "."));
    }
    else s = "Nothing changes yet. The volume is set once the piece was heard, and stays the same from start to end.";
    if (tale.getText() != s) tale.setText (s, juce::dontSendNotification);
}

bool RiderEditor::isInterestedInFileDrag (const juce::StringArray& f) { return f.size() == 1 && juce::File (f[0]).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3"); }
void RiderEditor::filesDropped (const juce::StringArray& f, int, int) { if (isInterestedInFileDrag (f)) processor.open (juce::File (f[0])); }
