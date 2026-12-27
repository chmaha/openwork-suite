#include "Editor.h"
#include "Numbers.h"

using openwork::stereo::mostPoints;
using juce::Point;
using juce::Rectangle;

Graph::Graph (StereoProcessor& p) : processor (p), work ((size_t) fft.size()), middle ((size_t) fft.size() / 2 + 1), sides (middle.size())
{
    setTooltip ("Double-click to add a point or to remove one. Drag it to move it. The yellow handle keeps everything below it in the middle. The blue area shows how wide the sound is now: at 100 % the sides are as loud as the middle");
    axis.view (20, 22000);
}

double Graph::cut (double hz) const
{
    const double f = processor.value ("low");
    return f > 20.1 ? 1 / std::sqrt (1 + std::pow (f / hz, 8)) : 1;
}

double Graph::toWidth (float y, double hz) const
{
    const double shown = juce::jmap ((double) y, (double) getHeight() - 34, 58.0, 0.0, 2.0);
    return juce::jlimit (0.0, 2.0, shown / juce::jmax (0.05, processor.value ("width") / 100.0) / juce::jmax (0.1, cut (hz)));
}

Point<float> Graph::spot (int i) const
{
    const double hz = processor.value (StereoProcessor::id (i, "hz"));
    return { toX (hz), toY (processor.value (StereoProcessor::id (i, "width")) / 100 * processor.value ("width") / 100 * cut (hz)) };
}

Point<float> Graph::handle() const { return { toX (processor.value ("low")), (float) getHeight() * 0.5f }; }

int Graph::at (Point<float> p) const
{
    int best = none;
    float near = 16;
    for (int i = 0; i < mostPoints; ++i)
        if (processor.on (StereoProcessor::id (i, "on")))
            if (const float far = spot (i).getDistanceFrom (p); far < near) { near = far; best = i; }
    if (best == none && Rectangle<float> (24, 52).withCentre (handle()).contains (p)) return bass;
    return best;
}

void Graph::mouseMove (const juce::MouseEvent& e)
{
    hover = at (e.position);
    setMouseCursor (hover == bass ? juce::MouseCursor::LeftRightResizeCursor : hover != none ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}

void Graph::mouseDown (const juce::MouseEvent& e)
{
    const int p = at (e.position);
    if (p == none) return;
    processor.undo.beginNewTransaction();
    if (e.mods.isPopupMenu() || e.mods.isAltDown()) { if (p == bass) processor.put ("low", 20); else remove (p); return; }
    held = p;
    grab = (p == bass ? handle() : spot (p)) - e.position;
}

void Graph::mouseDrag (const juce::MouseEvent& e)
{
    const int p = held;
    if (p == none) return;
    const auto to = e.position + grab;
    if (p == bass) return processor.put ("low", (float) juce::jlimit (20.0, 500.0, axis.toHz (area(), to.x)));
    const double hz = juce::jlimit (20.0, 20000.0, axis.toHz (area(), to.x));
    if (! e.mods.isCtrlDown()) processor.put (StereoProcessor::id (p, "hz"), (float) hz);
    if (! e.mods.isShiftDown()) processor.put (StereoProcessor::id (p, "width"), (float) toWidth (to.y, processor.value (StereoProcessor::id (p, "hz"))) * 100);
}

void Graph::mouseUp (const juce::MouseEvent&) { held = none; }

void Graph::remove (int p) { processor.put (StereoProcessor::id (p, "on"), 0); hover = none; }

void Graph::mouseDoubleClick (const juce::MouseEvent& e)
{
    processor.undo.beginNewTransaction();
    held = none;
    const int p = at (e.position);
    if (p == bass) return processor.put ("low", 20);
    if (p != none) return remove (p);
    for (int i = 0; i < mostPoints; ++i)
        if (! processor.on (StereoProcessor::id (i, "on")))
        {
            const double hz = juce::jlimit (20.0, 20000.0, axis.toHz (area(), e.position.x));
            processor.put (StereoProcessor::id (i, "hz"), (float) hz);
            processor.put (StereoProcessor::id (i, "width"), (float) toWidth (e.position.y, hz) * 100);
            processor.put (StereoProcessor::id (i, "on"), 1);
            hover = i;
            return;
        }
}

void Graph::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int p = at (e.position);
    if (p == none || p == bass) return;
    const auto id = StereoProcessor::id (p, "width");
    processor.put (id, juce::jlimit (0.0f, 200.0f, processor.value (id) + w.deltaY * 40));
}

void Graph::reset()
{
    processor.undo.beginNewTransaction();
    for (int i = 0; i < mostPoints; ++i) processor.put (StereoProcessor::id (i, "on"), 0);
    processor.put ("low", 20);
}

void Graph::advance (double passed)
{
    const int n = fft.size(), end = processor.middles.written(), apart = processor.sideways.written();
    for (int i = 0; i < n; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2 * std::numbers::pi * i / n);
        work[(size_t) i] = { processor.middles.at (end - n + i) * w, processor.sideways.at (apart - n + i) * w };
    }
    fft.forward (work.data());
    const double keep = std::exp (-passed / 0.35);
    double sum = 0;
    for (size_t k = 1; k + 1 < middle.size(); ++k)
    {
        const auto [a, b] = openwork::Fft::split (work[k], work[(size_t) n - k]);
        middle[k] = keep * middle[k] + (1 - keep) * std::norm (a);
        sides[k] = keep * sides[k] + (1 - keep) * std::norm (b);
        sum += middle[k] + sides[k];
    }
    loud = sum > 1e-2;
    const double bin = processor.rate() / n;
    for (int i = 0; i < columns; ++i)
    {
        const double hz = 20 * std::pow (1100.0, (double) i / (columns - 1)), centre = hz / bin, reach = std::max (1.5, centre * 0.09);
        double a = 1e-12, b = 0;
        for (int k = std::max (1, (int) std::ceil (centre - reach)); k <= (int) (centre + reach) && k + 1 < (int) middle.size(); ++k) { a += middle[(size_t) k]; b += sides[(size_t) k]; }
        wide[(size_t) i] = loud ? (float) std::min (2.0, std::sqrt (b / a)) : 0;
    }
    const auto curve = processor.curve();
    const double width = processor.value ("width") / 100;
    for (size_t i = 0; i < line.size(); ++i) line[i] = (float) (curve.at (20 * std::pow (1100.0, (double) i / 239)) * width);
    low = curve.low;
    dots.clear();
    for (int i = 0; i < mostPoints; ++i)
        if (processor.on (StereoProcessor::id (i, "on")))
        {
            const auto p = spot (i);
            const double hz = processor.value (StereoProcessor::id (i, "hz"));
            dots.push_back ({ p.x, p.y, i, hz, processor.value (StereoProcessor::id (i, "width")) / 100 * width * cut (hz) });
        }
}

void Graph::draw (juce::Graphics& g, Rectangle<float> all, float)
{
    g.fillAll (Skin::night);
    card (g, all);
    const juce::Graphics::ScopedSaveState keep (g);
    g.reduceClipRegion (all.reduced (1).toNearestInt());
    axis.grid (g, all);
    g.setFont (Skin::font (12));
    for (double w : { 0.0, 0.5, 1.0, 1.5, 2.0 })
    {
        g.setColour (Skin::rim.withAlpha (w == 1 ? 1.0f : 0.45f));
        g.fillRect (all.getX(), toY (w), all.getWidth(), 1.0f);
        g.setColour (Skin::faint);
        g.drawText ((w == 0 ? "Mono   " : w == 1 ? "Unchanged   " : "") + juce::String (juce::roundToInt (w * 100)) + " %", Rectangle<float> (all.getRight() - 150, toY (w) - 17, 142, 15), juce::Justification::right);
    }
    if (loud)
    {
        juce::Path p;
        p.startNewSubPath (all.getX(), toY (0));
        for (int i = 0; i < columns; ++i) p.lineTo (toX (20 * std::pow (1100.0, (double) i / (columns - 1))), toY (wide[(size_t) i]));
        p.lineTo (all.getRight(), toY (0));
        p.closeSubPath();
        g.setGradientFill (juce::ColourGradient::vertical (Skin::glass (1).withAlpha (0.45f), toY (2), Skin::glass (1).withAlpha (0.08f), toY (0)));
        g.fillPath (p);
    }
    const bool cuts = low > 0;
    const float x = cuts ? toX (low) : toX (20) + 6, y = all.getCentreY();
    const auto yellow = Skin::glass (0);
    if (cuts)
    {
        g.setColour (yellow.withAlpha (0.08f));
        g.fillRect (Rectangle<float>::leftTopRightBottom (all.getX(), all.getY(), x, toY (0)));
        g.setColour (yellow.withAlpha (0.6f));
        g.fillRect (x - 0.6f, all.getY(), 1.2f, toY (0) - all.getY());
    }
    g.setColour (yellow.withAlpha (hover == bass || held == bass ? 1.0f : 0.8f));
    g.fillRoundedRectangle (Rectangle<float> (hover == bass || held == bass ? 12.0f : 9.0f, 32).withCentre ({ x, y }), 4.5f);
    g.setFont (Skin::font (12.5f));
    g.drawText (cuts ? "Mono below " + Controls::write ((float) low, 0, "Hz") : juce::String ("Mono below: off"), Rectangle<float> (x + 10, toY (0) - 22, 170, 16), juce::Justification::left);
    juce::Path p;
    for (size_t i = 0; i < line.size(); ++i)
    {
        const Point<float> at (toX (20 * std::pow (1100.0, (double) i / 239)), toY (line[i]));
        if (i == 0) p.startNewSubPath (at); else p.lineTo (at);
    }
    g.setColour (Skin::ivory);
    g.strokePath (p, juce::PathStrokeType (2.3f, juce::PathStrokeType::curved));
    for (const auto& d : dots)
    {
        const bool lit = hover == d.point || held == d.point;
        const auto r = Rectangle<float> (lit ? 18.0f : 14.0f, lit ? 18.0f : 14.0f).withCentre ({ d.x, d.y });
        g.setColour (Skin::glass (4));
        g.fillEllipse (r);
        g.setColour (Skin::ivory);
        g.drawEllipse (r, 2);
        if (! lit) continue;
        const auto text = Controls::write ((float) d.hz, 0, "Hz") + "   " + juce::String (juce::roundToInt (d.width * 100)) + " %";
        auto box = Rectangle<float> (128, 24).withCentre ({ juce::jlimit (all.getX() + 70, all.getRight() - 70, d.x), d.y > all.getY() + 90 ? d.y - 28 : d.y + 28 });
        g.setColour (Skin::night.withAlpha (0.85f));
        g.fillRoundedRectangle (box, 6);
        g.setColour (Skin::ivory);
        g.setFont (Skin::font (13, Skin::bold));
        g.drawText (text, box, juce::Justification::centred);
        g.setFont (Skin::font (12.5f));
    }
}

// Scope

void Scope::advance (double passed)
{
    if (frozen) return;
    const int end = processor.after.written(), apart = processor.afterWide.written(), step = juce::jmax (1, (int) (processor.rate() / 48000)), n = dots * step;
    newest = (newest + 1) % trails;
    float top = 1e-4f;
    double cross = 0, sum = 0;
    for (int i = 0; i < dots; ++i)
    {
        const float m = processor.after.at (end - n + i * step), s = processor.afterWide.at (apart - n + i * step);
        trail[(size_t) newest][(size_t) i] = { -s, m };
    }
    for (const auto& t : trail) for (const auto& p : t) top = juce::jmax (top, std::abs (p.x) + std::abs (p.y));
    const int more = juce::jmin (Tap::size - 1, (int) (processor.rate() * juce::jmax (passed, 0.005)));
    double ll = 0, rr = 0;
    for (int i = 0; i < more; ++i)
    {
        const float m = processor.after.at (end - more + i), s = processor.afterWide.at (apart - more + i), l = m + s, r = m - s;
        cross += l * r;
        ll += l * l;
        rr += r * r;
    }
    sum = std::sqrt (ll * rr);
    const double keep = std::exp (-passed / 0.4);
    both = keep * both + (1 - keep) * cross / more;
    power = keep * power + (1 - keep) * sum / more;
    heard = power > 1e-9;
    together = heard ? (float) juce::jlimit (-1.0, 1.0, both / power) : 0;
    const float wanted = juce::jlimit (0.05f, 60.0f, 0.9f / top);
    zoom = wanted < zoom ? wanted : zoom + (wanted - zoom) * (float) (1 - std::exp (-passed / 1.2));
}

void Scope::draw (juce::Graphics& g, Rectangle<float> all, float)
{
    g.fillAll (Skin::panel);
    auto bar = all.removeFromBottom (44).reduced (12, 0);
    const float r = juce::jmin (all.getWidth(), all.getHeight()) / 2 - 12, x = all.getCentreX(), y = all.getCentreY();
    g.setColour (Skin::rim);
    juce::Path edge;
    edge.addQuadrilateral (x, y - r, x + r, y, x, y + r, x - r, y);
    g.strokePath (edge, juce::PathStrokeType (1));
    g.drawLine (x - r / 2, y - r / 2, x + r / 2, y + r / 2);
    g.drawLine (x + r / 2, y - r / 2, x - r / 2, y + r / 2);
    g.setFont (Skin::font (12.5f));
    g.setColour (Skin::muted);
    g.drawText ("L", Rectangle<float> (16, 16).withCentre ({ x - r / 2 - 11, y - r / 2 - 9 }), juce::Justification::centred);
    g.drawText ("R", Rectangle<float> (16, 16).withCentre ({ x + r / 2 + 11, y - r / 2 - 9 }), juce::Justification::centred);
    if (heard)
        for (int k = 1; k <= trails; ++k)
        {
            const auto& t = trail[(size_t) ((newest + k) % trails)];
            juce::Path p;
            for (size_t i = 0; i < t.size(); ++i)
            {
                const auto at = Point<float> (x, y) + Point<float> (t[i].x, -t[i].y) * (zoom * r);
                if (i == 0) p.startNewSubPath (at); else p.lineTo (at);
            }
            g.setColour (Skin::glass (4).withAlpha (0.08f + 0.08f * (float) k));
            g.strokePath (p, juce::PathStrokeType (1));
        }
    const auto rail = bar.removeFromTop (13);
    const auto toX = [&] (float v) { return rail.getX() + (v + 1) / 2 * rail.getWidth(); };
    g.setColour (Skin::night);
    g.fillRoundedRectangle (rail, 3);
    const auto ink = Skin::glass (together < 0 ? 2 : 3);
    if (heard)
    {
        g.setColour (ink.withAlpha (0.4f));
        g.fillRect (Rectangle<float>::leftTopRightBottom (juce::jmin (toX (0), toX (together)), rail.getY(), juce::jmax (toX (0), toX (together)), rail.getBottom()));
        g.setColour (ink);
        g.fillRect (toX (together) - 2, rail.getY(), 4.0f, rail.getHeight());
    }
    bar.removeFromTop (3);
    g.setColour (Skin::faint);
    g.setFont (Skin::font (12));
    g.drawText ("-1", bar, juce::Justification::topLeft);
    g.drawText ("+1", bar, juce::Justification::topRight);
    g.setColour (Skin::muted);
    g.drawText ("Correlation " + (heard ? (together > 0.004f ? "+" : "") + fixed (together, 2) : juce::String ("-")), bar, juce::Justification::centredTop);
}
