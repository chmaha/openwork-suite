#include "Editor.h"

using namespace openwork::space;
using juce::Point;
using juce::Rectangle;

static double wrapped (double a) { a = std::fmod (a + 180, 360); return (a < 0 ? a + 360 : a) - 180; }

std::vector<Dots::Dot> Dots::of (const SpaceProcessor& p)
{
    std::vector<Dot> all;
    for (const auto& place : layout (p.inFormat()))
    {
        const int k = kind (place);
        if (k >= SpaceProcessor::movable) continue;
        const auto v = [&] (const char* what) { return p.value (SpaceProcessor::id (k, what)); };
        const int side = place.azimuth > 0 ? 1 : place.azimuth < 0 ? -1 : 0;
        const double open = std::abs (place.azimuth) + v ("open") - home (k).open;
        all.push_back ({ k, side, (float) wrapped (v ("turn") + side * open), v ("height"), v ("distance"), v ("size") / 100, v ("level") <= -39.9f });
    }
    return all;
}

static void title (juce::Graphics& g, Rectangle<float> area, const char* words)
{
    g.setColour (Skin::muted);
    g.setFont (Skin::font (13, Skin::bold));
    g.drawText (words, area.reduced (13, 0).withTrimmedTop (9).withHeight (20), juce::Justification::centredLeft);
}

static void face (juce::Graphics& g, Point<float> c, float r)
{
    juce::Path p;
    p.addTriangle (c.x - r * 0.28f, c.y - r * 0.9f, c.x + r * 0.28f, c.y - r * 0.9f, c.x, c.y - r * 1.4f);
    p.addEllipse (c.x - r * 1.22f, c.y - r * 0.3f, r * 0.4f, r * 0.6f);
    p.addEllipse (c.x + r * 0.82f, c.y - r * 0.3f, r * 0.4f, r * 0.6f);
    p.addEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
    g.setColour (Skin::raised);
    g.fillPath (p);
    juce::Path nose;
    nose.startNewSubPath (c.x - r * 0.3f, c.y - r * 0.95f);
    nose.lineTo (c.x, c.y - r * 1.4f);
    nose.lineTo (c.x + r * 0.3f, c.y - r * 0.95f);
    g.setColour (Skin::muted);
    g.drawEllipse (c.x - r, c.y - r, 2 * r, 2 * r, 1.4f);
    g.strokePath (nose, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

static juce::String label (const Place& p, const Layout& l)
{
    const bool two = holds (l, sides) && holds (l, rear);
    const juce::String side = p.azimuth > 0 ? "L" : p.azimuth < 0 ? "R" : "";
    switch (kind (p))
    {
        case fronts: return side.isEmpty() ? juce::String ("M") : side;
        case centres: return "C";
        case wides: return side + "w";
        case Kind::side: return side + (two ? "ss" : "s");
        case rears: return side + "rs";
        case topFront: return "T" + side.toLowerCase() + "f";
        case topSide: return "T" + side.toLowerCase() + "m";
        case topRear: return "T" + side.toLowerCase() + "r";
        default: return "LFE";
    }
}

// From above

Room::Room (SpaceProcessor& p) : processor (p)
{
    setTooltip ("Drag a dot to change how far apart left and right are, and how far away. Drag the ring between them, or hold Ctrl, to turn both. The wheel changes the size, a double-click puts the sound back");
}

Point<float> Room::spot (double azimuth, double height, double distance) const
{
    const double a = juce::degreesToRadians (azimuth), r = ring() * (1 - 0.42 * height / 90) * std::pow (distance, 0.35);
    return middle().translated ((float) (-std::sin (a) * r), (float) (-std::cos (a) * r));
}

int Room::at (Point<float> p) const
{
    int best = none;
    float near = 17;
    const auto now = Dots::of (processor);
    for (const auto& d : now)
        if (const float far = spot (d.azimuth, d.height, d.distance).getDistanceFrom (p) - (d.kind == chosen ? 3.0f : 0.0f); far < near) { near = far; best = d.kind; }
    if (best != none) return best;
    for (const auto& d : now)
        if (d.side > 0 && d.kind == chosen)
            if (spot (processor.value (SpaceProcessor::id (d.kind, "turn")), d.height, d.distance).getDistanceFrom (p) < 14) return d.kind + turns;
    return none;
}

void Room::mouseMove (const juce::MouseEvent& e)
{
    hover = at (e.position);
    setMouseCursor (hover != none ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}

static double angle (Point<float> from, Point<float> to) { return juce::radiansToDegrees (std::atan2 (-(to.x - from.x), -(to.y - from.y))); }

void Room::mouseDown (const juce::MouseEvent& e)
{
    held = at (e.position);
    if (held == none) return;
    const int k = held % turns;
    if (choose != nullptr) choose (k);
    processor.undo.beginNewTransaction();
    grabbed = wrapped (angle (middle(), e.position) - processor.value (SpaceProcessor::id (k, "turn")));
}

void Room::mouseDrag (const juce::MouseEvent& e)
{
    if (held == none) return;
    const int k = held % turns;
    const auto put = [&] (const char* what, double v) { processor.put (SpaceProcessor::id (k, what), (float) v); };
    bool single = true;
    double native = 0;
    for (const auto& p : layout (processor.inFormat())) if (kind (p) == k && p.azimuth != 0) { single = false; native = std::abs (p.azimuth) - openwork::space::home (k).open; }
    const double a = angle (middle(), e.position), turn = processor.value (SpaceProcessor::id (k, "turn"));
    if (single) put ("turn", wrapped (a));
    else if (held >= turns || e.mods.isCtrlDown()) put ("turn", wrapped (a - grabbed));
    else put ("open", juce::jlimit (0.0, 180.0, std::abs (wrapped (a - turn)) - native));
    if (e.mods.isShiftDown() || held >= turns) return;
    const double full = ring() * (1 - 0.42 * processor.value (SpaceProcessor::id (k, "height")) / 90), far = std::pow (juce::jmax (0.05, e.position.getDistanceFrom (middle()) / full), 1 / 0.35);
    put ("distance", juce::jlimit (0.5, 4.0, std::abs (far - 1) < 0.12 ? 1.0 : far));
}

void Room::home (int k)
{
    processor.undo.beginNewTransaction();
    for (const char* what : { "turn", "open", "height", "size", "distance", "level", "delay" })
    {
        auto* q = processor.tree.getParameter (SpaceProcessor::id (k, what));
        processor.put (SpaceProcessor::id (k, what), q->convertFrom0to1 (q->getDefaultValue()));
    }
}

void Room::mouseDoubleClick (const juce::MouseEvent& e) { if (const int k = at (e.position); k != none) { held = none; home (k % turns); } }

void Room::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int k = at (e.position);
    if (k == none) return;
    const auto id = SpaceProcessor::id (k % turns, "size");
    processor.put (id, juce::jlimit (0.0f, 100.0f, processor.value (id) + w.deltaY * 40));
}

void Room::advance (double passed)
{
    dots = Dots::of (processor);
    for (size_t i = 0; i < light.size(); ++i)
    {
        const float now = juce::jlimit (0.0f, 1.0f, juce::jmap (juce::Decibels::gainToDecibels (processor.level ((int) i), -80.0f), -48.0f, -3.0f, 0.0f, 1.0f));
        light[i] = juce::jmax (now, light[i] - (float) passed * 1.4f);
    }
}

void Room::draw (juce::Graphics& g, Rectangle<float> area, float)
{
    g.fillAll (Skin::night);
    card (g, area);
    title (g, area, "From above");
    const auto c = middle();
    const float r = ring();
    const auto& l = layout (processor.target());
    g.setColour (Skin::rim.withAlpha (0.55f));
    g.drawEllipse (Rectangle<float> (2 * r, 2 * r).withCentre (c), 1.2f);
    g.setColour (Skin::rim.withAlpha (0.25f));
    for (double d : { 0.5, 2.0, 4.0 }) { const float q = r * (float) std::pow (d, 0.35); g.drawEllipse (Rectangle<float> (2 * q, 2 * q).withCentre (c), 1); }
    if (holds (l, tops)) { const float q = r * 0.79f, dash[] { 4, 5 }; juce::Path p, o; p.addEllipse (Rectangle<float> (2 * q, 2 * q).withCentre (c)); juce::PathStrokeType (1).createDashedStroke (o, p, dash, 2); g.setColour (Skin::rim.withAlpha (0.6f)); g.fillPath (o); }
    face (g, c, juce::jlimit (12.0f, 24.0f, r * 0.13f));

    int sub = -1;
    for (size_t i = 0; i < l.size(); ++i)
    {
        if (l[i].row == lfe) { sub = (int) i; continue; }
        const auto p = spot (l[i].azimuth, l[i].height, 1);
        const float lit = light[i], w = l[i].row == tops ? 13.0f : 17.0f;
        if (lit > 0.01f)
        {
            const float glow = 20 + 26 * lit;
            g.setGradientFill (juce::ColourGradient (Skin::glass (2).withAlpha (0.45f * lit), p, Skin::glass (2).withAlpha (0.0f), p.translated (glow, 0), true));
            g.fillEllipse (Rectangle<float> (2 * glow, 2 * glow).withCentre (p));
        }
        juce::Path box;
        box.addRoundedRectangle (Rectangle<float> (w, w * 0.8f).withCentre (p), 3);
        box.applyTransform (juce::AffineTransform::rotation ((float) juce::degreesToRadians (-l[i].azimuth), p.x, p.y));
        g.setColour (Skin::raised.interpolatedWith (Skin::glass (2), 0.2f + 0.8f * lit));
        g.fillPath (box);
        g.setColour (Skin::muted.withAlpha (0.8f));
        g.strokePath (box, juce::PathStrokeType (1));
        const float out = l[i].row == tops ? -21.0f : 21.0f;
        const auto at = p + Point<float> ((float) -std::sin (juce::degreesToRadians (l[i].azimuth)), (float) -std::cos (juce::degreesToRadians (l[i].azimuth))) * out;
        g.setFont (Skin::font (12, Skin::bold));
        g.setColour (Skin::muted);
        g.drawText (label (l[i], l), Rectangle<float> (40, 16).withCentre (at), juce::Justification::centred);
    }
    if (sub >= 0)
    {
        const auto box = Rectangle<float> (44, 22).withPosition (area.getRight() - 58, area.getBottom() - 36);
        g.setColour (Skin::raised.interpolatedWith (Skin::glass (2), 0.8f * light[(size_t) sub]));
        g.fillRoundedRectangle (box, 5);
        g.setColour (Skin::muted);
        g.setFont (Skin::font (12, Skin::bold));
        g.drawText ("LFE", box, juce::Justification::centred);
    }

    for (const auto& d : dots)
    {
        if (d.side <= 0 || d.kind != chosen) continue;
        const double turn = processor.value (SpaceProcessor::id (d.kind, "turn")), open = wrapped (d.azimuth - turn);
        juce::Path arc;
        for (int i = 0; i <= 40; ++i)
        {
            const auto p = spot (turn - std::abs (open) + 2 * std::abs (open) * i / 40, d.height, d.distance);
            i == 0 ? arc.startNewSubPath (p) : arc.lineTo (p);
        }
        g.setColour (Dots::colour (d.kind).withAlpha (0.55f));
        g.strokePath (arc, juce::PathStrokeType (2));
        const auto p = spot (turn, d.height, d.distance);
        g.setColour (Skin::night);
        g.fillEllipse (Rectangle<float> (15, 15).withCentre (p));
        g.setColour (Dots::colour (d.kind).withAlpha (hover == d.kind + turns || held == d.kind + turns ? 1.0f : 0.75f));
        g.drawEllipse (Rectangle<float> (15, 15).withCentre (p), 2.4f);
    }
    for (const auto& d : dots)
    {
        const auto p = spot (d.azimuth, d.height, d.distance);
        const auto hue = Dots::colour (d.kind).withMultipliedAlpha (d.off ? 0.3f : 1.0f);
        if (d.size > 0.005f)
        {
            const float s = 16 + d.size * r * 0.9f;
            g.setGradientFill (juce::ColourGradient (hue.withMultipliedAlpha (0.4f), p, hue.withAlpha (0.02f), p.translated (s, 0), true));
            g.fillEllipse (Rectangle<float> (2 * s, 2 * s).withCentre (p));
        }
        const bool on = d.kind == chosen, over = d.kind == hover || d.kind == held;
        const float s = on || over ? 11.5f : 9.0f;
        g.setColour (hue);
        g.fillEllipse (Rectangle<float> (2 * s, 2 * s).withCentre (p));
        if (on) { g.setColour (Skin::ivory); g.drawEllipse (Rectangle<float> (2 * s, 2 * s).withCentre (p), 2); }
        g.setColour (Skin::night);
        g.setFont (Skin::font (11.5f, Skin::bold));
        g.drawText (d.side > 0 ? "L" : d.side < 0 ? "R" : d.kind == centres ? "C" : "M", Rectangle<float> (20, 16).withCentre (p), juce::Justification::centred);
    }
}

// From the side

Height::Height (SpaceProcessor& p, Room& r) : processor (p), room (r) { setTooltip ("Drag a dot up to raise the sound. Heights need loudspeakers above, such as 5.1.4"); }

Point<float> Height::spot (double azimuth, double height) const
{
    const double a = juce::degreesToRadians (azimuth), h = juce::degreesToRadians (height);
    return middle().translated ((float) (-std::cos (a) * std::cos (h) * ring()), (float) (-std::sin (h) * ring()));
}

void Height::mouseDown (const juce::MouseEvent& e)
{
    held = -1;
    float near = 18;
    for (const auto& d : Dots::of (processor))
        if (const float far = spot (d.azimuth, d.height).getDistanceFrom (e.position) - (d.kind == room.chosen ? 4.0f : 0.0f); far < near) { near = far; held = d.kind; }
    if (held < 0) return;
    if (room.choose != nullptr) room.choose (held);
    processor.undo.beginNewTransaction();
}

void Height::mouseDrag (const juce::MouseEvent& e)
{
    if (held < 0) return;
    processor.put (SpaceProcessor::id (held, "height"), (float) juce::radiansToDegrees (std::asin (juce::jlimit (0.0f, 1.0f, (middle().y - e.position.y) / ring()))));
}

void Height::draw (juce::Graphics& g, Rectangle<float> area, float)
{
    g.fillAll (Skin::night);
    card (g, area);
    title (g, area, "From the side");
    const auto c = middle();
    const float r = ring();
    juce::Path dome;
    dome.addCentredArc (c.x, c.y, r, r, 0, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
    g.setColour (Skin::rim.withAlpha (0.6f));
    g.strokePath (dome, juce::PathStrokeType (1.2f));
    g.drawLine (c.x - r - 12, c.y, c.x + r + 12, c.y, 1.2f);
    g.setColour (Skin::muted);
    g.setFont (Skin::font (12));
    g.drawText ("Front", Rectangle<float> (c.x - r - 14, c.y + 6, 60, 16), juce::Justification::centredLeft);
    g.drawText ("Back", Rectangle<float> (c.x + r - 46, c.y + 6, 60, 16), juce::Justification::centredRight);
    g.setColour (Skin::raised);
    g.fillEllipse (Rectangle<float> (22, 26).withCentre (c.translated (0, -4)));
    g.setColour (Skin::muted);
    g.drawEllipse (Rectangle<float> (22, 26).withCentre (c.translated (0, -4)), 1.2f);
    for (const auto& p : layout (processor.target()))
    {
        if (p.row == lfe || p.azimuth < 0) continue;
        g.setColour (Skin::muted.withAlpha (0.7f));
        g.drawRoundedRectangle (Rectangle<float> (11, 11).withCentre (spot (p.azimuth, p.height)), 2.5f, 1.4f);
    }
    for (int pass = 0; pass < 2; ++pass)
        for (const auto& d : dots)
        {
            if ((d.kind == room.chosen) != (pass == 1)) continue;
            const auto box = Rectangle<float> (17, 17).withCentre (spot (d.azimuth, d.height));
            g.setColour (Dots::colour (d.kind).withMultipliedAlpha (d.off ? 0.3f : 1.0f));
            g.fillEllipse (box);
            if (pass == 1) { g.setColour (Skin::ivory); g.drawEllipse (box, 2); }
        }
}

// Back to stereo

Check::Check (SpaceProcessor& p) : processor (p), work ((size_t) fft.size())
{
    axis.view (30, 18000);
    for (auto& v : power) v.assign ((size_t) fft.size() / 2 + 1, 0);
    setTooltip ("What people hear who play the result in stereo. The nearer the line is to the middle, the closer it is to the sound that came in");
}

void Check::advance (double passed)
{
    const int n = fft.size();
    const double keep = std::exp (-passed / 0.8);
    double sum[2] {};
    for (size_t pair = 0; pair < 2; ++pair)
    {
        const auto &a = processor.taps[2 * pair], &b = processor.taps[2 * pair + 1];
        const int end = a.written(), last = b.written();
        for (int i = 0; i < n; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (2 * std::numbers::pi * i / n);
            work[(size_t) i] = { a.at (end - n + i) * w, b.at (last - n + i) * w };
        }
        fft.forward (work.data());
        for (size_t k = 1; k + 1 < power[pair].size(); ++k)
        {
            power[pair][k] = keep * power[pair][k] + (1 - keep) * 0.5 * (std::norm (work[k]) + std::norm (work[(size_t) n - k]));
            sum[pair] += power[pair][k];
        }
    }
    heard = sum[0] > 1e-3 && sum[1] > 1e-6;
    overall = heard ? (float) (10 * std::log10 (sum[1] / sum[0])) : 0;
    const double bin = processor.rate() / n;
    for (int i = 0; i < columns; ++i)
    {
        const double hz = 30 * std::pow (600.0, i / (columns - 1.0)), centre = hz / bin, reach = std::max (2.0, centre * 0.18);
        double a = 1e-9, b = 1e-9;
        for (int k = std::max (1, (int) (centre - reach)); k <= (int) (centre + reach) && k + 1 < (int) power[0].size(); ++k) { a += power[0][(size_t) k]; b += power[1][(size_t) k]; }
        gap[(size_t) i] = heard && a > 1e-5 ? (float) (10 * std::log10 (b / a)) : 0;
    }
}

void Check::draw (juce::Graphics& g, Rectangle<float> area, float)
{
    g.fillAll (Skin::night);
    card (g, area);
    title (g, area, "Back in stereo, compared with the original (dB)");
    const auto r = area.reduced (14, 0).withTrimmedTop (44).withTrimmedBottom (26);
    const auto toY = [&] (float db) { return juce::jmap (juce::jlimit (-9.0f, 9.0f, db), -9.0f, 9.0f, r.getBottom(), r.getY()); };
    g.setFont (Skin::font (11.5f));
    for (float db : { -6.0f, 0.0f, 6.0f })
    {
        g.setColour (Skin::rim.withAlpha (db == 0 ? 0.9f : 0.4f));
        g.drawHorizontalLine ((int) toY (db), r.getX() + 24, r.getRight());
        g.setColour (Skin::muted);
        g.drawText ((db > 0 ? "+" : "") + juce::String ((int) db), Rectangle<float> (r.getX(), toY (db) - 8, 22, 16), juce::Justification::centredLeft);
    }
    const auto graph = r.withTrimmedLeft (24);
    for (auto [hz, name] : { std::pair { 100.0, "100" }, std::pair { 1000.0, "1k" }, std::pair { 10000.0, "10k" } })
    {
        const float x = axis.toX (graph, hz);
        g.setColour (Skin::rim.withAlpha (0.4f));
        g.drawVerticalLine ((int) x, graph.getY(), graph.getBottom());
        g.setColour (Skin::muted);
        g.drawText (name, Rectangle<float> (x - 20, graph.getBottom() + 4, 40, 14), juce::Justification::centred);
    }
    juce::Path p;
    for (int i = 0; i < columns; ++i)
    {
        const Point<float> at (axis.toX (graph, 30 * std::pow (600.0, i / (columns - 1.0))), toY (gap[(size_t) i]));
        i == 0 ? p.startNewSubPath (at) : p.lineTo (at);
    }
    g.setColour (Skin::glass (3).withAlpha (heard ? 1.0f : 0.35f));
    g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved));
}
