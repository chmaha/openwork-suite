#include "Editor.h"
#include "Numbers.h"

using namespace openwork;
using juce::Colour;
using P = MultibandProcessor;

// Drawing

void Graph::advance (double passed)
{
    {
        const std::lock_guard lock (guard);
        now = shared;
    }
    sight.settings = processor.settings();
    for (size_t i = 0; i < P::bands; ++i)
    {
        const auto& b = sight.settings.band[i];
        const double goal = b.active() ? processor.moved[i].load() : 0;
        sight.moved[i] += (goal - sight.moved[i]) * (1 - std::exp (-passed / 0.018));
        sight.gain[i] = b.level * sight.settings.mix + sight.moved[i];
    }
    const auto area = getLocalBounds().toFloat();
    const auto low = area.withTrimmedTop (area.getHeight() * 0.3f).withTrimmedBottom (38);
    for (const auto& [bit, eye, tap, path] : { std::tuple { 1, &before, &processor.before, &input }, { 2, &analyser, &processor.after, &result }, { 4, &aside, &processor.outside, &outside } })
    {
        path->clear();
        if ((shows & bit) == 0) continue;
        eye->advance (*tap, passed, keeps);
        *path = eye->path (low, rate(), false, -90, 0);
    }
}

juce::Path Graph::line (const std::function<double (double)>& level) const
{
    juce::Path p;
    for (float x = 0; x <= (float) getWidth() + 3; x += 3)
    {
        const juce::Point<float> at (x, juce::jlimit (-40.0f, (float) getHeight() + 40, toY (level (toHz (x)))));
        if (x <= 0) p.startNewSubPath (at);
        else p.lineTo (at);
    }
    return p;
}

void Graph::drawBackdrop (float scale)
{
    const auto a = getLocalBounds().toFloat();
    backdrop = juce::Image (juce::Image::RGB, juce::roundToInt (a.getWidth() * scale), juce::roundToInt (a.getHeight() * scale), false);
    juce::Graphics g (backdrop);
    g.addTransform (juce::AffineTransform::scale (scale));
    g.setGradientFill (juce::ColourGradient (Colour (0xff1b1d2d), a.getCentreX(), a.getCentreY(), Skin::night, a.getCentreX() + a.getWidth() * 0.52f, a.getCentreY(), true));
    g.fillAll();
    g.setFont (Skin::font (12));
    std::vector<float> taken;
    const double octaves = std::log2 (highest / lowest);
    for (int turn = 0; turn < (octaves > 6 ? 1 : 2); ++turn)
    for (int ten : { 10, 100, 1000, 10000 })
    for (int digit : turn == 0 ? std::vector<int> { 1, 2, 5 } : std::vector<int> { 3, 4, 6, 7, 8, 9 })
    {
        const int hz = ten * digit;
        const float x = analyser.toX (a, hz);
        if (hz < 30 || hz > 20000 || x < 8 || x > a.getRight() - 8) continue;
        g.setColour (Skin::rim.withAlpha (turn == 0 ? 0.4f : 0.2f));
        g.fillRect (x, 0.0f, 1.0f, a.getHeight() - 24);
        if (std::any_of (taken.begin(), taken.end(), [x] (float t) { return std::abs (t - x) < 40; })) continue;
        taken.push_back (x);
        g.setColour (Skin::faint);
        g.drawText (hz < 1000 ? juce::String (hz) : juce::String (hz / 1000) + "k", juce::Rectangle<float> (x - 20, a.getHeight() - 21, 40, 14), juce::Justification::centred);
    }
    const int gap = reach < 8 ? 2 : reach < 15 ? 3 : reach < 25 ? 6 : 10;
    drawn = { (double) reach, lowest, highest };
    const auto low = a.withTrimmedTop (a.getHeight() * 0.3f).withTrimmedBottom (38);
    g.setColour (Skin::faint);
    for (int db = -80; db <= -20; db += 20) g.drawText (juce::String (db), juce::Rectangle<float> (8, juce::jmap ((float) db, -90.0f, 0.0f, low.getBottom(), low.getY()) - 7, 40, 14), juce::Justification::left);
    for (int db = -4 * gap; db <= 3 * gap; db += gap)
    {
        g.setColour (Skin::rim.withAlpha (db == 0 ? 0.8f : 0.3f));
        g.fillRect (0.0f, toY (db), a.getWidth(), 1.0f);
        g.setColour (Skin::muted);
        g.drawText ((db > 0 ? "+" : "") + juce::String (db) + (db == 0 ? " dB" : ""), juce::Rectangle<float> (a.getRight() - 64, toY (db) - 16, 54, 14), juce::Justification::right);
    }
}

void Graph::drawBand (juce::Graphics& g, int i)
{
    const auto& b = sight.settings.band[(size_t) i];
    const auto tint = Skin::glass (i);
    const bool chosenOne = now.group[(size_t) i], busy = chosenOne || i == now.over.band;
    bool any = false;
    for (const auto& other : sight.settings.band) any = any || (other.active() && other.solo);
    const float fade = ! b.on || b.mute || (any && ! b.solo) ? 0.3f : 1.0f, left = toX (b.low), right = toX (b.high), tall = (float) getHeight();
    g.setGradientFill (juce::ColourGradient (tint.withAlpha ((busy ? 0.15f : 0.06f) * fade), 0, 0, tint.withAlpha (0.0f), 0, tall, false));
    g.fillRect (left, 0.0f, right - left, tall);
    const auto curve = [&] (double db) { return line ([&, db] (double hz) { return multiband::shape (b, db, hz, rate(), sight.settings.phase); }); };
    const auto rest = curve (b.level * sight.settings.mix), reach = curve ((b.level + b.range) * sight.settings.mix);
    auto fill = rest;
    std::vector<juce::Point<float>> back;
    for (juce::Path::Iterator it (reach); it.next();) back.push_back ({ it.x1, it.y1 });
    for (size_t k = back.size(); k-- > 0;) fill.lineTo (back[k]);
    fill.closeSubPath();
    g.setColour (tint.withAlpha ((busy ? 0.24f : 0.12f) * fade));
    g.fillPath (fill);
    juce::Path dashes;
    const float gaps[] { 4, 5 };
    juce::PathStrokeType (1.3f).createDashedStroke (dashes, reach, gaps, 2);
    g.setColour (tint.withAlpha ((busy ? 0.75f : 0.4f) * fade));
    g.fillPath (dashes);
    g.setColour (tint.withAlpha ((busy ? 1.0f : 0.6f) * fade));
    g.strokePath (rest, juce::PathStrokeType (1.4f));
}

void Graph::drawGrips (juce::Graphics& g)
{
    const float bottom = (float) getHeight() - 26;
    const auto wide = [&] (int i) { return now.group[(size_t) i] || i == now.over.band || i == now.over.left || i == now.over.right; };
    for (int i = 0; i < P::bands; ++i)
    {
        const auto& b = sight.settings.band[(size_t) i];
        if (! b.used) continue;
        const auto tint = Skin::glass (i);
        const int above = neighbour (i, true), below = neighbour (i, false);
        for (int end = 0; end < 2; ++end)
        {
            if (end == 0 ? b.fromBottom() : b.toTop()) continue;
            const float x = toX (end == 0 ? b.low : b.high);
            const bool lit = (now.over.grip == Grip::both || now.over.grip == Grip::either) && (end == 0 ? now.over.right : now.over.left) == i;
            const bool mine = now.over.band == i && now.over.grip == (end == 0 ? Grip::low : Grip::high);
            g.setColour (tint.withAlpha (lit || mine ? 1.0f : i == now.selected ? 0.7f : wide (i) ? 0.5f : 0.32f));
            const float shift = end == 0 ? 0.5f : -1.5f;
            g.fillRect (x + shift, 0.0f, lit || mine ? 2.0f : 1.2f, bottom);
            g.setColour (tint);
            if (end == 0 ? joined (below, i) : joined (i, above))
            {
                const float w = now.over.grip == Grip::both && lit ? 9.0f : 7.0f;
                juce::Path half;
                half.addRoundedRectangle (end == 0 ? x + 1 : x - 1 - w, 16.0f, w, 28.0f, 4.0f, 4.0f, end == 1, end == 0, end == 1, end == 0);
                g.fillPath (half);
            }
            else g.fillRoundedRectangle (juce::Rectangle<float> (mine ? 8.0f : 6.0f, 24).withCentre ({ x, 30 }), 3);
        }
    }
}

void Graph::drawNodes (juce::Graphics& g)
{
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < P::bands; ++i)
        {
            const auto& b = sight.settings.band[(size_t) i];
            const bool lead = i == now.selected, chosenOne = lead || now.group[(size_t) i], hovered = now.over.band == i && now.over.grip == Grip::node;
            if (! b.used || lead != (pass == 1)) continue;
            const auto tint = Skin::glass (i).withMultipliedAlpha (b.on ? 1.0f : 0.45f);
            const auto at = node (i);
            if (chosenOne || hovered)
            {
                g.setGradientFill (juce::ColourGradient (tint.withAlpha (0.5f), at.x, at.y, tint.withAlpha (0.0f), at.x + 32, at.y, true));
                g.fillEllipse (juce::Rectangle<float> (64, 64).withCentre (at));
            }
            if (lead)
            {
                const auto end = rangeGrip (i);
                g.setColour (Skin::night);
                g.fillPath (Skin::lozenge (end, 7.5f));
                g.setColour (tint);
                g.strokePath (Skin::lozenge (end, 7.5f), juce::PathStrokeType (now.over.grip == Grip::range ? 2.8f : 2.0f));
                g.setFont (Skin::font (12));
                if (std::abs (end.y - at.y) > 16) g.drawText ("Range " + processor.parameter (i, P::range).getCurrentValueAsText(), juce::Rectangle<float> (130, 16).withCentre ({ end.x, end.y + (end.y > at.y ? 19.0f : -19.0f) }), juce::Justification::centred);
            }
            const float r = lead ? 13.0f : hovered ? 12.0f : 10.5f;
            const auto pane = Skin::lozenge (at, r);
            g.setGradientFill (juce::ColourGradient (tint.brighter (0.45f), at.x, at.y - r, tint.darker (0.12f), at.x, at.y + r, false));
            g.fillPath (pane);
            g.setColour (chosenOne ? Skin::ivory : Skin::night.withAlpha (0.85f));
            g.strokePath (pane, juce::PathStrokeType (chosenOne ? 2.0f : 1.5f));
            g.setColour (Skin::night);
            g.setFont (Skin::font (11.5f, Skin::bold));
            g.drawText (juce::String (i + 1), juce::Rectangle<float> (26, 16).withCentre (at), juce::Justification::centred);
            const double moved = sight.moved[(size_t) i];
            g.setColour (chosenOne ? tint : Skin::muted);
            g.setFont (Skin::font (13, Skin::bold));
            g.drawText (! b.on ? juce::String ("Off") : b.mute ? juce::String ("Muted") : (moved > 0.05 ? "+" : "") + fixed (moved, 1), juce::Rectangle<float> (60, 16).withCentre ({ at.x, 13 }), juce::Justification::centred);
        }
}

void Graph::drawReadout (juce::Graphics& g, juce::Point<float> at, int i) const
{
    const auto text = [&] (P::Field f) { return processor.parameter (i, f).getCurrentValueAsText(); };
    const auto& b = sight.settings.band[(size_t) i];
    const auto grip = now.held.band >= 0 ? now.held.grip : now.over.grip;
    juce::String words;
    if (grip == Grip::range) words = "Range " + text (P::range);
    else if (grip == Grip::both || grip == Grip::high || grip == Grip::low) words = text (grip == Grip::low ? P::low : P::high);
    else words = (b.fromBottom() ? "Lowest" : text (P::low)) + " to " + (b.toTop() ? "highest" : text (P::high)) + "    " + text (P::level);
    const auto font = Skin::font (13);
    const float wide = juce::GlyphArrangement::getStringWidth (font, words) + 26;
    auto box = juce::Rectangle<float> (wide, 28).withCentre ({ at.x, at.y - 36 });
    if (box.getY() < 8) box.setY (at.y + 22);
    box.setX (juce::jlimit (8.0f, (float) getWidth() - wide - 8, box.getX()));
    g.setColour (Skin::panel.withAlpha (0.94f));
    g.fillRoundedRectangle (box, 8);
    g.setColour (Skin::glass (i).withAlpha (0.65f));
    g.drawRoundedRectangle (box, 8, 1);
    g.setColour (Skin::ivory);
    g.setFont (font);
    g.drawText (words, box, juce::Justification::centred);
}

static void button (juce::Graphics& g, juce::Point<float> at, const juce::String& text, juce::Colour tint, bool on, bool lit)
{
    const auto spot = juce::Rectangle<float> (20, 20).withCentre (at);
    g.setColour (on ? tint : Skin::panel.withAlpha (0.92f));
    g.fillEllipse (spot);
    g.setColour (on || lit ? Skin::ivory : tint.withAlpha (0.8f));
    g.drawEllipse (spot, lit ? 1.6f : 1.1f);
    g.setColour (on ? Skin::night : Skin::ivory);
    g.setFont (Skin::font (text == "+" ? 16.0f : 11.5f, Skin::bold));
    g.drawText (text, spot, juce::Justification::centred);
}

void Graph::drawButtons (juce::Graphics& g)
{
    const auto grip = now.over.grip;
    const bool free = std::any_of (sight.settings.band.begin(), sight.settings.band.end(), [] (const auto& b) { return ! b.used; });
    if (now.held.grip != Grip::none && now.held.grip != Grip::solo && now.held.grip != Grip::mute) return;
    if (grip == Grip::fresh) button (g, { now.mouse.x, buttons }, "+", Skin::ivory, false, true);
    if (now.over.left >= 0 && now.over.right >= 0)
    {
        const float x = toX (sight.settings.band[(size_t) now.over.left].high);
        if (free) button (g, { x, 66 }, "+", Skin::ivory, false, grip == Grip::between);
        button (g, { x, 90 }, "", Skin::ivory, false, grip == Grip::part);
        g.setColour (Skin::ivory);
        for (float side : { -1.0f, 1.0f })
        {
            juce::Path arrow;
            arrow.addTriangle (x + side * 7, 90, x + side * 2.5f, 86.5f, x + side * 2.5f, 93.5f);
            g.fillPath (arrow);
        }
        return;
    }
    const int i = now.over.band;
    if (i < 0) return;
    const auto& b = sight.settings.band[(size_t) i];
    if (! b.used || toX (b.high) - toX (b.low) <= 76) return;
    const float x = node (i).x;
    button (g, { x - 24, buttons }, "S", Skin::glass (0), b.solo, grip == Grip::solo);
    button (g, { x, buttons }, "M", Skin::glass (2), b.mute, grip == Grip::mute);
    if (free) button (g, { x + 24, buttons }, "+", Skin::ivory, false, grip == Grip::plus);
}

void Graph::drawHearing (juce::Graphics& g)
{
    if (! now.box.isEmpty())
    {
        g.setColour (Skin::ivory.withAlpha (0.08f));
        g.fillRect (now.box);
        g.setColour (Skin::ivory.withAlpha (0.5f));
        g.drawRect (now.box, 1);
    }
    if (now.selected < 0) return;
    const auto& b = sight.settings.band[(size_t) now.selected];
    if (! b.used || ! b.ranged) return;
    const float y = (float) getHeight() - ruler - 10, x = toX (b.sideLow), end = toX (b.sideHigh);
    const auto grip = now.held.grip == Grip::none ? now.over.grip : now.held.grip;
    const bool lit = grip == Grip::hearLow || grip == Grip::hearHigh || grip == Grip::hearBody;
    g.setColour (Skin::glass (6).withAlpha (lit ? 0.9f : 0.6f));
    g.fillRoundedRectangle (x, y - 2, end - x, 4, 2);
    for (float at : { x, end }) g.fillEllipse (juce::Rectangle<float> (12, 12).withCentre ({ at, y }));
    g.setFont (Skin::font (12));
    g.drawText (lit ? "Hears " + processor.parameter (now.selected, P::sideLow).getCurrentValueAsText() + " to " + processor.parameter (now.selected, P::sideHigh).getCurrentValueAsText() : juce::String ("Hears"), juce::Rectangle<float> (220, 14).withCentre ({ juce::jlimit (112.0f, (float) getWidth() - 112, (juce::jmax (0.0f, x) + juce::jmin ((float) getWidth(), end)) / 2), y - 14 }), juce::Justification::centred);
}

void Graph::drawEntry (juce::Graphics& g) const
{
    const auto& e = now.entry;
    if (e.what == Typed::none) return;
    const char* names[] { "", "Level", "Centre", "Range", "From", "To", "Name" };
    const auto& b = sight.settings.band[(size_t) e.band];
    const auto at = e.what == Typed::low || e.what == Typed::high ? juce::Point<float> (toX (e.what == Typed::low ? b.low : b.high), 110) : e.what == Typed::range ? rangeGrip (e.band) : node (e.band);
    const auto font = Skin::font (14, Skin::bold);
    const float name = 62, wide = name + juce::jmax (96.0f, juce::GlyphArrangement::getStringWidth (font, e.text) + 30);
    auto box = juce::Rectangle<float> (wide, 32).withCentre ({ at.x, at.y - 38 });
    if (box.getY() < 8) box.setY (at.y + 22);
    box.setX (juce::jlimit (8.0f, (float) getWidth() - wide - 8, box.getX()));
    g.setColour (Skin::panel);
    g.fillRoundedRectangle (box, 8);
    g.setColour (Skin::glass (e.band));
    g.drawRoundedRectangle (box, 8, 1.6f);
    g.setFont (Skin::font (13));
    g.setColour (Skin::muted);
    g.drawText (names[(int) e.what], box.removeFromLeft (name).withTrimmedLeft (12), juce::Justification::left);
    g.setFont (font);
    const auto field = box.withTrimmedRight (10);
    const float long1 = juce::GlyphArrangement::getStringWidth (font, e.text);
    if (e.fresh)
    {
        g.setColour (Skin::glass (e.band).withAlpha (0.3f));
        g.fillRect (field.withWidth (long1 + 2).reduced (0, 7));
    }
    g.setColour (Skin::ivory);
    g.drawText (e.text, field, juce::Justification::left);
    if (! e.fresh) g.fillRect (field.getX() + long1 + 1, field.getCentreY() - 8, 1.4f, 16.0f);
}

void Graph::draw (juce::Graphics& g, juce::Rectangle<float> a, float scale)
{
    if (backdrop.isNull() || drawn != std::array { (double) reach, lowest.load(), highest.load() } || backdrop.getWidth() != juce::roundToInt (a.getWidth() * scale) || backdrop.getHeight() != juce::roundToInt (a.getHeight() * scale)) drawBackdrop (scale);
    g.drawImage (backdrop, a);
    for (const auto& [path, tint, solid, edge] : { std::tuple { &outside, Skin::glass (4), 0.05f, 0.5f }, { &input, Skin::glass (1), 0.1f, 0.0f }, { &result, Skin::glass (6), 0.12f, 0.45f } })
    {
        if (path->isEmpty()) continue;
        auto fill = *path;
        fill.lineTo (a.getRight() + 4, a.getBottom());
        fill.lineTo (a.getX(), a.getBottom());
        fill.closeSubPath();
        g.setColour (tint.withAlpha (solid));
        g.fillPath (fill);
        g.setColour (tint.withAlpha (edge));
        if (edge > 0) g.strokePath (*path, juce::PathStrokeType (1.2f));
    }
    bool any = false;
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < P::bands; ++i)
            if (sight.settings.band[(size_t) i].used && (i == now.selected) == (pass == 1)) { drawBand (g, i); any = true; }
    drawGrips (g);
    const auto total = line ([&] (double hz) { return multiband::response (sight.settings, sight.gain, hz, rate()); });
    for (const auto& [width, alpha] : { std::pair { 11.0f, 0.05f }, { 6.0f, 0.08f }, { 2.4f, 1.0f } })
    {
        g.setColour (Skin::ivory.withAlpha (alpha));
        g.strokePath (total, juce::PathStrokeType (width, juce::PathStrokeType::curved));
    }
    drawNodes (g);
    drawButtons (g);
    drawHearing (g);
    const auto& shown = now.held.band >= 0 ? now.held : now.over;
    if (const auto grip = shown.grip; shown.band >= 0 && (grip == Grip::node || grip == Grip::range || grip == Grip::low || grip == Grip::high || grip == Grip::both))
    {
        const int i = grip == Grip::both ? shown.left : shown.band;
        const auto& b = sight.settings.band[(size_t) i];
        drawReadout (g, grip == Grip::range ? rangeGrip (i) : grip == Grip::node ? node (i) : juce::Point<float> (toX (grip == Grip::low ? b.low : b.high), 84), i);
    }
    if (! any)
    {
        g.setColour (Skin::muted);
        g.setFont (Skin::font (15));
        g.drawText ("Click where you want a band", juce::Rectangle<float> (a.getWidth(), 24).withY (toY (0) - 44), juce::Justification::centred);
    }    drawEntry (g);
}
