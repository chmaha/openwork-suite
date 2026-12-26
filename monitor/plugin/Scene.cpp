#include "Editor.h"

using namespace openwork::monitor;
using juce::Colour;
using juce::Point;
using juce::Rectangle;

// Sizes and distances come from the plans of the recordings. The Berlin room is only known by its volume

struct Plan { float wide, deep, front, side, seats[2]; const char* rings; };
static const Plan plans[] { { 7, 7, 1.4f, 1.7f, { 3.0f, 3.0f }, "0.3 s" }, { 5.2f, 6.5f, 1.3f, 0.95f, { 3.2f, 3.2f }, "0.8 s" }, { 8.3f, 17.9f, 2.7f, 2.3f, { 4.4f, 12.5f }, "0.8 s" }, { 22.4f, 20.5f, 2.6f, 4.35f, { 4.8f, 10.7f }, "1.1 s" } };

const char* Scene::words (int system)
{
    static const char* const all[] {
        "A studio of a university in Berlin with small speakers around the seat, 145 cubic metres",
        "The audio lab of a university in Cologne, 74 cubic metres. It is livelier than a control room",
        "An ordinary classroom in Cologne, 459 cubic metres, not treated for sound",
        "A large lecture hall in Cologne, 2560 cubic metres",
        "Each ear also hears a little of the other side, as it does with speakers. No room",
        "One small driver, mostly midrange. What works here works in most places",
        "One tiny speaker, so everything is mono and there is no bass",
        "Thin and close together, a little below you",
        "A flat TV. The speakers point down or to the back, so voices sound boxed in",
        "A small mono box with boosted bass",
        "You sit to one side, with strong bass and glass all around",
        "Huge mono bass and loud highs in a large hall",
        "Both sides added together. What gets quiet or thin here has a phase problem",
        "Only what differs between left and right. This is what disappears in mono",
        "Below 120 Hz, to find clashes between kick and bass",
        "Above 6 kHz: clicks, harsh attacks and sharp s sounds",
        "As if turned far down: the ear loses bass first. What still stands out?" };
    return all[system];
}

Scene::Scene (MonitorProcessor& p) : processor (p) {}

void Scene::advance (double passed)
{
    clock += passed;
    now.system = processor.pick ("system");
    now.back = processor.pick ("seat") != 0;
    now.phones = processor.phones();
    now.on = processor.on ("systemon") && ! processor.on ("bypass") && (now.phones || now.system > crossfeed);
    now.dials = processor.dials();
    heard.set (12, 4.5f, 1);
    heard.advance (processor.after, passed);
    if (std::exchange (rate, processor.rate()) != processor.rate() || rooms == nullptr)
    {
        rooms = processor.rooms();
        voice.prepare (rate, rooms);
    }
    const Voice::Key key { now.on ? now.system : -1, now.back ? 1 : 0, now.phones };
    voice.set (now.dials);
    if (! (voice.key() == key)) voice.start (key);
    line.resize (240);
    for (size_t i = 0; i < line.size(); ++i)
    {
        const float to = (float) juce::jlimit (-60.0, 24.0, voice.decibels (20 * std::pow (1100.0, (double) i / 239)));
        line[i] += (to - line[i]) * (float) juce::jmin (1.0, passed * 12);
    }
    std::array<float, 1024> last;
    processor.after.latest (last.data(), (int) last.size());
    float top = 0;
    for (float v : last) top = juce::jmax (top, std::abs (v));
    loud = juce::jmax (juce::jmin (1.0f, std::sqrt (top)), loud - (float) passed * 1.5f);
}

void Scene::head (juce::Graphics& g, Point<float> c, float s) const
{
    juce::Path nose;
    nose.startNewSubPath (c.x - s * 0.2f, c.y - s * 0.95f);
    nose.lineTo (c.x, c.y - s * 1.25f);
    nose.lineTo (c.x + s * 0.2f, c.y - s * 0.95f);
    const auto r = Rectangle<float> (s * 1.6f, s * 2).withCentre (c);
    g.setColour (Colour (0xff262b48));
    g.fillPath (nose);
    g.fillEllipse (r);
    g.setColour (Skin::muted);
    g.drawEllipse (r, 1.6f);
    g.strokePath (nose, juce::PathStrokeType (1.6f));
    if (! now.phones) return;
    juce::Path band;
    band.addCentredArc (c.x, c.y, s * 0.92f, s * 0.5f, 0, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
    g.setColour (Skin::glass (4));
    g.strokePath (band, juce::PathStrokeType (juce::jmax (2.0f, s * 0.12f)));
    for (float e : { -1.0f, 1.0f }) g.fillRoundedRectangle (Rectangle<float> (s * 0.34f, s * 0.8f).withCentre ({ c.x + e * s * 0.92f, c.y }), s * 0.15f);
}

void Scene::box (juce::Graphics& g, Point<float> c, float turn, float s, Colour colour) const
{
    const juce::Graphics::ScopedSaveState keep (g);
    g.addTransform (juce::AffineTransform::rotation (turn, c.x, c.y));
    const auto r = Rectangle<float> (2 * s, 1.6f * s).withCentre (c);
    g.setColour (Skin::raised);
    g.fillRoundedRectangle (r, 4);
    g.setColour (colour);
    g.drawRoundedRectangle (r, 4, 2);
    g.fillRect (Rectangle<float> (1.4f * s, 3).withCentre ({ c.x, r.getBottom() - 3 }));
}

void Scene::waves (juce::Graphics& g, Point<float> c, float turn, Colour colour, float far) const
{
    for (int k = 0; k < 4; ++k)
    {
        const float r = (float) std::fmod (clock * 46 + k * far / 4, far);
        juce::Path p;
        p.addCentredArc (c.x, c.y, r + 10, r + 10, turn, -0.55f, 0.55f, true);
        g.setColour (colour.withAlpha (0.75f * loud * (1 - r / far)));
        g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
}

static float towards (Point<float> from, Point<float> to) { return std::atan2 (to.x - from.x, from.y - to.y); }

void Scene::room (juce::Graphics& g, Rectangle<float> a)
{
    const auto& plan = plans[juce::jlimit (0, 3, now.system)];
    const float scale = juce::jmin (a.getWidth() / plan.wide, a.getHeight() / plan.deep), big = juce::jlimit (9.0f, 22.0f, 0.3f * scale);
    const auto r = Rectangle<float> (plan.wide * scale, plan.deep * scale).withCentre (a.getCentre());
    g.setColour (Colour (0xff0f1222));
    g.fillRoundedRectangle (r, 4);
    g.setColour (Colour (0xff363c60));
    g.drawRoundedRectangle (r, 4, 2.5f);
    const Point<float> seat (r.getCentreX(), r.getY() + (plan.front + plan.seats[now.back ? 1 : 0]) * scale);
    const float room = (float) now.dials.room;
    const Point<float> speakers[] { { r.getCentreX() - plan.side * scale, r.getY() + plan.front * scale }, { r.getCentreX() + plan.side * scale, r.getY() + plan.front * scale } };
    const float dash[] { 4, 5 };
    for (int i = 0; i < 2; ++i)
    {
        const auto s = speakers[i];
        const auto colour = Skin::glass (i == 0 ? 1 : 2);
        const float wall = i == 0 ? r.getX() : r.getRight(), near = std::abs (s.x - wall), far = std::abs (seat.x - wall), split = near / juce::jmax (0.01f, near + far);
        const Point<float> one (wall, s.y + (seat.y - s.y) * split), below (s.x + (seat.x - s.x) * (r.getBottom() - s.y) / juce::jmax (0.01f, 2 * r.getBottom() - s.y - seat.y), r.getBottom());
        g.setColour (colour.withAlpha (0.08f + 0.5f * room));
        for (const auto& p : { one, below })
        {
            g.drawDashedLine ({ s, p }, dash, 2, 1.4f);
            g.drawDashedLine ({ p, seat }, dash, 2, 1.4f);
        }
        g.setColour (colour);
        g.drawLine ({ s, seat }, 2);
        waves (g, s, towards (s, seat), colour, juce::jmax (40.0f, 0.7f * s.getDistanceFrom (seat)));
        box (g, s, towards (s, seat) + juce::MathConstants<float>::pi, big * 0.8f, colour);
    }
    if (processor.rooms()->places (now.system) > 1)
    {
        const Point<float> other (seat.x, r.getY() + (plan.front + plan.seats[now.back ? 0 : 1]) * scale);
        g.setColour (Skin::faint);
        g.drawEllipse (Rectangle<float> (big * 1.4f, big * 1.4f).withCentre (other), 1.4f);
    }
    head (g, seat, big);
    g.setColour (Skin::muted);
    g.setFont (Skin::font (12.5f));
    g.drawText (juce::String ("Rings for ") + plan.rings, a.withTop (a.getBottom() - 18).toNearestInt(), juce::Justification::bottomLeft);
}

void Scene::things (juce::Graphics& g, Rectangle<float> a)
{
    const float x = a.getCentreX(), y = a.getY() + a.getHeight() * 0.32f, pi = juce::MathConstants<float>::pi;
    const Point<float> ear (x, a.getBottom() - 34);
    const auto blue = Skin::glass (1), red = Skin::glass (2), both = Skin::glass (4);
    const auto body = [&] (Rectangle<float> r, float corner) { g.setColour (Skin::raised); g.fillRoundedRectangle (r, corner); g.setColour (Skin::muted); g.drawRoundedRectangle (r, corner, 1.8f); };
    const auto sound = [&] (Point<float> p, Colour c) { waves (g, p, towards (p, ear), c, 0.8f * p.getDistanceFrom (ear)); };
    switch (now.system)
    {
        case crossfeed:
        {
            const Point<float> c (x, a.getCentreY() + 30);
            for (int i = 0; i < 2; ++i)
            {
                const float e = i == 0 ? -1 : 1;
                const Point<float> from (x + e * 150, c.y - 90);
                const float dash[] { 4, 5 };
                g.setColour (i == 0 ? blue : red);
                g.setFont (Skin::font (14, Skin::bold));
                g.drawText (i == 0 ? "Left" : "Right", Rectangle<float> (80, 18).withCentre ({ from.x, from.y - 14 }), juce::Justification::centred);
                g.drawLine ({ from, { x + e * 56, c.y - 6 } }, 2.6f);
                g.setColour ((i == 0 ? blue : red).withAlpha ((float) juce::jmap (now.dials.feed, 1.0, 15.0, 1.0, 0.25)));
                g.drawDashedLine ({ from, { x - e * 34, c.y - 56 } }, dash, 2, 2);
            }
            head (g, c, 46);
            return;
        }
        case cube:
            for (float e : { -1.0f, 1.0f }) { const Point<float> p (x + e * 96, y); sound (p, e < 0 ? blue : red); box (g, p, 0, 26, e < 0 ? blue : red); }
            break;
        case phone:
            sound ({ x, y + 62 }, both);
            body (Rectangle<float> (70, 128).withCentre ({ x, y }), 11);
            g.setColour (Skin::night);
            g.fillRoundedRectangle (Rectangle<float> (60, 104).withCentre ({ x, y }), 4);
            break;
        case laptop:
        {
            for (float e : { -1.0f, 1.0f }) sound ({ x + e * 84, y + 66 }, e < 0 ? blue : red);
            body (Rectangle<float> (190, 112).withCentre ({ x, y - 4 }), 7);
            juce::Path p;
            p.startNewSubPath (x - 95, y + 54);
            p.lineTo (x - 116, y + 80);
            p.lineTo (x + 116, y + 80);
            p.lineTo (x + 95, y + 54);
            p.closeSubPath();
            g.setColour (Skin::raised);
            g.fillPath (p);
            g.setColour (Skin::muted);
            g.strokePath (p, juce::PathStrokeType (1.8f));
            break;
        }
        case television:
            for (float e : { -1.0f, 1.0f }) sound ({ x + e * 105, y + 72 }, e < 0 ? blue : red);
            body (Rectangle<float> (300, 140).withCentre ({ x, y }), 5);
            break;
        case kitchen:
            sound ({ x, y + 30 }, both);
            box (g, { x, y }, 0, 32, both);
            break;
        case car:
        {
            const auto r = a.reduced (juce::jmax (0.0f, (a.getWidth() - 210) / 2), 2);
            juce::Path p;
            p.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), 48);
            g.setColour (Colour (0xff0f1222));
            g.fillPath (p);
            g.setColour (Skin::rim.brighter (0.4f));
            g.strokePath (p, juce::PathStrokeType (2));
            juce::Path glass;
            glass.startNewSubPath (r.getX() + 20, r.getY() + r.getHeight() * 0.3f);
            glass.quadraticTo (x, r.getY() + r.getHeight() * 0.18f, r.getRight() - 20, r.getY() + r.getHeight() * 0.3f);
            g.strokePath (glass, juce::PathStrokeType (2));
            const Point<float> me (x - 44, r.getY() + r.getHeight() * 0.58f);
            for (float e : { -1.0f, 1.0f })
            {
                const Point<float> p2 (x + e * 82, r.getY() + r.getHeight() * 0.38f);
                waves (g, p2, towards (p2, me), e < 0 ? blue : red, 120);
                box (g, p2, towards (p2, me) + pi, 11, e < 0 ? blue : red);
            }
            g.setColour (Skin::muted);
            g.drawEllipse (Rectangle<float> (34, 12).withCentre ({ me.x, me.y - 40 }), 2);
            head (g, me, 19);
            return;
        }
        case club:
            for (float e : { -1.0f, 1.0f })
            {
                const auto c = e < 0 ? blue : red;
                sound ({ x + e * 170, y + 60 }, c);
                for (int i = 0; i < 4; ++i) box (g, { x + e * 170, y - 50 + (float) i * 34 }, 0, i > 1 ? 23.0f : 17.0f, c);
            }
            break;
        default:
        {
            const float wide = juce::jmin (150.0f, a.getWidth() / 5), foot = a.getBottom() - 46;
            for (int i = 0; i < 3; ++i)
            {
                const bool out = (now.system == mono && i != 1) || (now.system == sides && i == 1);
                const Point<float> p (x + (float) (i - 1) * wide, foot);
                const auto c = i == 0 ? blue : i == 1 ? both : red;
                if (! out) waves (g, p, 0, c, juce::jmin (150.0f, a.getHeight() - 60));
                g.setColour (out ? Skin::faint.withAlpha (0.5f) : c);
                g.setFont (Skin::font (14, Skin::bold));
                g.drawText (i == 0 ? "Left" : i == 1 ? "Middle" : "Right", Rectangle<float> (90, 20).withCentre ({ p.x, foot + 20 }), juce::Justification::centred);
            }
            return;
        }
    }
    head (g, ear, 21);
}

void Scene::curve (juce::Graphics& g, Rectangle<float> a)
{
    const auto toY = [&] (float db) { return juce::jmap (juce::jlimit (-30.0f, 12.0f, db), 12.0f, -30.0f, a.getY() + 24, a.getBottom() - 20); };
    heard.grid (g, a);
    g.setFont (Skin::font (12));
    for (int db : { 0, -12, -24 })
    {
        g.setColour (Skin::rim.withAlpha (db == 0 ? 1.0f : 0.45f));
        g.fillRect (a.getX(), toY ((float) db), a.getWidth(), 1.0f);
        g.setColour (Skin::faint);
        g.drawText (juce::String (db), Rectangle<float> (a.getRight() - 40, toY ((float) db) - 15, 34, 14), juce::Justification::right);
    }
    g.setColour (Skin::glass (3).withAlpha (0.16f));
    g.fillPath (heard.path (a.withTrimmedBottom (1), rate > 0 ? rate : 48000, true));
    juce::Path p;
    for (size_t i = 0; i < line.size(); ++i)
    {
        const Point<float> at (heard.toX (a, 20 * std::pow (1100.0, (double) i / 239)), toY (line[i]));
        if (i == 0) p.startNewSubPath (at); else p.lineTo (at);
    }
    g.setColour (now.on ? Skin::glass (0) : Skin::faint);
    g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved));
    g.setColour (Skin::muted);
    g.setFont (Skin::font (12.5f));
    g.drawText ("What it does to the sound. Green is what you hear", a.reduced (12, 5).withHeight (16), juce::Justification::centredLeft);
}

void Scene::draw (juce::Graphics& g, Rectangle<float> all, float)
{
    if (now.system < 0) return;
    g.fillAll (Skin::night);
    const auto below = all.removeFromBottom (juce::jlimit (120.0f, 190.0f, all.getHeight() * 0.27f));
    all.removeFromBottom (8);
    for (const auto& r : { all, below })
    {
        g.setColour (Skin::panel);
        g.fillRoundedRectangle (r, 10);
        g.setColour (Skin::rim.withAlpha (0.7f));
        g.drawRoundedRectangle (r.reduced (0.5f), 10, 1);
    }
    auto inner = all.reduced (16, 12);
    g.setColour (Skin::ivory);
    g.setFont (Skin::font (22, Skin::light));
    g.drawText (MonitorProcessor::systems()[now.system], inner.removeFromTop (28), juce::Justification::centredLeft);
    g.setColour (Skin::muted);
    g.setFont (Skin::font (13.5f));
    g.drawText (words (now.system), inner.removeFromTop (20), juce::Justification::centredLeft);
    inner.removeFromTop (10);
    g.beginTransparencyLayer (now.on ? 1.0f : 0.35f);
    if (Kit::isRoom (now.system)) room (g, inner); else things (g, inner);
    g.endTransparencyLayer();
    const juce::Graphics::ScopedSaveState keep (g);
    g.reduceClipRegion (below.toNearestInt());
    curve (g, below);
}
