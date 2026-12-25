#include "Rack.h"

using openwork::limiter::Kind;

const std::array<Block, 4>& blocks()
{
    static const std::array<Block, 4> all { {
        { "comp", "Compressor", "Evens out the body of the sound, so the later stages work less.", 1, Kind::compressor },
        { "limit", "Limiter", "The main limiter. Its controls are in the row at the bottom, Bands is here.", 2, Kind::limiter },
        { "high", "High limiter", "Turns down only the highs when they get too strong.", 4, Kind::high },
        { "clip", "Clipper", "Flattens the tops of very short peaks, with no recovery.", 0, Kind::clipper } } };
    return all;
}

static juce::String minus (float db) { return db < 0.05f ? "0.0 dB" : "-" + juce::String (db, 1) + " dB"; }

// Row

Row::Row (LimiterProcessor& p) : processor (p)
{
    setTitle ("Stages");
    usual.setTooltip ("Puts the stages back in the order compressor, limiter, high limiter, clipper");
    usual.onClick = [this] { processor.arrange ({ Kind::compressor, Kind::limiter, Kind::high, Kind::clipper }); };
    addChildComponent (usual);
}

int Row::wide() const { return juce::jmin (176, (getWidth() - 132 - 2 * 40 - 6 * 16 - 2 * 104) / 4); }

juce::Rectangle<int> Row::box (int place) const
{
    const int w = wide(), last = place == 4 ? 132 : w, whole = 4 * (w + 16) + 132;
    return { (getWidth() - whole) / 2 + place * (w + 16), warning().isEmpty() ? 14 : 6, last, 54 };
}

int Row::over (juce::Point<int> p) const
{
    for (int i = 0; i < 4; ++i)
        if (box (i).contains (p)) return i;
    return -1;
}

juce::String Row::warning() const
{
    if (! processor.on ("limit")) return "Limiter is off. The ceiling still catches every peak, but it is only meant for the few that are left.";
    if (! processor.on ("clip") || processor.value ("clipat") < 0) return {};
    bool after = false;
    for (auto k : processor.order())
    {
        if (k == Kind::clipper && after) return "The limiter leaves nothing for the clipper here. Move the clipper in front of the limiter, or set Clip at below 0 dB.";
        after = after || k == Kind::limiter;
    }
    return {};
}

void Row::advance()
{
    for (size_t i = 0; i < now.size(); ++i)
    {
        const float cut = processor.taken ((int) i);
        now[i] = juce::jmax (cut, now[i] * 0.86f);
        if (cut >= held[i]) { held[i] = cut; age[i] = 0; }
        else if (++age[i] > 45) held[i] = juce::jmax (now[i], held[i] - 0.1f);
    }
    usual.setVisible (processor.pick ("order") != 0);
    repaint();
}

void Row::resized() { usual.setBounds (getWidth() - 104, 26, 92, 28); }

void Row::mouseMove (const juce::MouseEvent& e)
{
    const int i = over (e.getPosition());
    setMouseCursor (i < 0 ? juce::MouseCursor::NormalCursor : flick (i).expanded (6).contains (e.getPosition()) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::DraggingHandCursor);
    setTooltip (i < 0 ? (box (4).contains (e.getPosition()) ? juce::String ("Catches whatever is still over the ceiling. Always last, always on") : juce::String()) : juce::String (blocks()[(size_t) processor.order()[(size_t) i]].help) + " Click for settings, drag to move, use the switch to turn it on or off");
}

void Row::mouseDown (const juce::MouseEvent& e)
{
    const int i = over (e.getPosition());
    moving = switching = false;
    grabbed = -1;
    if (i < 0) return;
    const int kind = (int) processor.order()[(size_t) i];
    if (flick (i).expanded (6).contains (e.getPosition()))
    {
        switching = true;
        processor.press (blocks()[(size_t) kind].id, processor.on (blocks()[(size_t) kind].id) ? 0.0f : 1.0f);
        repaint();
        return;
    }
    grabbed = kind;
    from = i;
    at = e.x;
}

void Row::mouseDrag (const juce::MouseEvent& e)
{
    if (grabbed < 0) return;
    at = e.x;
    moving = moving || std::abs (e.getDistanceFromDragStartX()) > 5;
    repaint();
}

void Row::mouseUp (const juce::MouseEvent& e)
{
    const int kind = std::exchange (grabbed, -1);
    if (kind < 0) return;
    if (! std::exchange (moving, false))
    {
        if (open) open (kind);
        return;
    }
    int to = 0;
    for (int i = 0; i < 4; ++i)
        if (i != from && e.x > box (i).getCentreX()) ++to;
    if (to != from)
    {
        auto next = processor.order();
        const auto what = next[(size_t) from];
        if (to < from) std::move_backward (next.begin() + to, next.begin() + from, next.begin() + from + 1);
        else std::move (next.begin() + from + 1, next.begin() + to + 1, next.begin() + from);
        next[(size_t) to] = what;
        processor.arrange (next);
    }
    repaint();
}

void Row::paint (juce::Graphics& g)
{
    g.fillAll (Skin::panel);
    g.setColour (Skin::rim);
    g.fillRect (0, 0, getWidth(), 1);
    g.fillRect (0, getHeight() - 1, getWidth(), 1);
    const auto order = processor.order();
    g.setFont (Skin::font (12));
    g.setColour (Skin::muted);
    g.drawText ("In", box (0).translated (-56, 0).withWidth (40), juce::Justification::centredRight);
    g.drawText ("Out", box (4).translated (box (4).getWidth() + 16, 0).withWidth (40), juce::Justification::centredLeft);
    g.setColour (Skin::rim.brighter (0.3f));
    for (int i = 0; i < 5; ++i) g.fillRect (box (i).getX() - 13, box (i).getCentreY() - 1, 10, 2);
    g.fillRect (box (4).getRight() + 3, box (4).getCentreY() - 1, 10, 2);
    const auto draw = [&] (juce::Rectangle<int> area, int kind, float fade)
    {
        const bool fixed = kind == 4, on = fixed || processor.on (blocks()[(size_t) kind].id);
        const auto tint = Skin::glass (fixed ? 6 : blocks()[(size_t) kind].tint);
        const auto a = area.toFloat().reduced (0.5f);
        if (! on) fade *= 0.6f;
        g.setColour (Skin::raised.interpolatedWith (tint, on ? 0.14f : 0.0f).withMultipliedAlpha (fade));
        g.fillRoundedRectangle (a, 9);
        g.setColour ((on ? tint : Skin::rim).withMultipliedAlpha (fade));
        g.drawRoundedRectangle (a, 9, kind == opened ? 2.5f : 1.1f);
        auto words = area.reduced (12, 6);
        g.setColour (Skin::ivory.withMultipliedAlpha (fade));
        g.setFont (Skin::font (13.5f, Skin::bold));
        g.drawText (fixed ? "Ceiling" : blocks()[(size_t) kind].name, words.removeFromTop (18), juce::Justification::centredLeft);
        g.setFont (Skin::font (12));
        g.setColour (Skin::muted.withMultipliedAlpha (fade));
        const bool heard = ! fixed && on && kind == processor.heard();
        const auto reading = minus (held[(size_t) kind]);
        g.drawText (! on ? "Off" : heard ? "Hearing what it removes" : fixed && held[4] < 0.05f ? "Always last" : reading, words.removeFromTop (16), juce::Justification::centredLeft);
        const auto line = juce::Rectangle<float> (a.getX() + 12, a.getBottom() - 7, a.getWidth() - 24, 3);
        g.setColour (Skin::rim.withMultipliedAlpha (fade));
        g.fillRoundedRectangle (line, 1.5f);
        if (on && now[(size_t) kind] > 0.02f)
        {
            g.setColour (tint.withMultipliedAlpha (fade));
            g.fillRoundedRectangle (line.withWidth (line.getWidth() * juce::jmin (1.0f, now[(size_t) kind] / 6)), 1.5f);
        }
        if (fixed) return;
        const auto s = area.withHeight (32).removeFromRight (46).reduced (8, 7).toFloat();
        g.setColour (on ? tint : Skin::rim.brighter (0.15f));
        g.fillRoundedRectangle (s, s.getHeight() / 2);
        g.setColour (on ? Skin::night : Skin::muted);
        g.fillEllipse ((on ? s.withLeft (s.getRight() - s.getHeight()) : s.withWidth (s.getHeight())).reduced (2.5f));
    };
    for (int i = 0; i < 4; ++i)
        if (! moving || i != from) draw (box (i), (int) order[(size_t) i], 1);
    draw (box (4), 4, 1);
    if (moving)
    {
        int to = 0;
        for (int i = 0; i < 4; ++i) if (i != from && at > box (i).getCentreX()) ++to;
        g.setColour (Skin::ivory);
        const int x = to < from ? box (to).getX() - 9 : to > from ? box (to).getRight() + 7 : -10;
        g.fillRect (x, box (0).getY() + 4, 2, 46);
        draw (box (from).withCentre ({ juce::jlimit (wide() / 2, juce::jmax (wide() / 2, getWidth() - wide() / 2), at), box (from).getCentreY() }), grabbed, 0.85f);
    }
    if (const auto w = warning(); w.isNotEmpty())
    {
        g.setColour (Skin::glass (0));
        g.setFont (Skin::font (12));
        g.drawText (w, getLocalBounds().withTop (62).withHeight (16), juce::Justification::centred);
    }
}

// Panel

Panel::Panel (LimiterProcessor& p, Skin& skin) : processor (p)
{
    setLookAndFeel (&skin);
    addAndMakeVisible (close);
    power.setClickingTogglesState (true);
    addAndMakeVisible (power);
    hear.setTooltip ("Plays only what this stage takes away");
    hear.onClick = [this] { choose ("hear", processor.heard() == kind ? 0 : kind == 0 ? 1 : kind); };
    addAndMakeVisible (hear);
    for (int i = 0; i < 2; ++i)
    {
        sides[i].setTooltip (i == 0 ? "Works on the left and right channel" : "Works on the middle and the sides of the sound, each on its own");
        sides[i].onClick = [this, i] { choose (juce::String (blocks()[(size_t) kind].id) + "sides", i); };
        addAndMakeVisible (sides[i]);
    }
}

void Panel::choose (const juce::String& id, int v) { processor.press (id, (float) v); }

void Panel::turnTo (int k)
{
    processor.range = -1;
    over = -1;
    setMouseCursor (juce::MouseCursor::NormalCursor);
    setTooltip ({});
    if (k == kind || k < 0) return;
    kind = k;
    cut = deep = rough = {};
    hear.setVisible (k != (int) Kind::limiter);
    now = held = 0;
    const auto& b = blocks()[(size_t) k];
    const auto tint = Skin::glass (b.tint);
    struct Knobs { const char *id, *name, *help; };
    struct Way { const char *name, *help; };
    static const std::vector<Knobs> all[] {
        { { "compdrive", "Drive", "Turns the sound up before the compressor" }, { "compat", "Threshold", "The level where it starts to turn down. Measured on the sound that reaches this stage" }, { "compratio", "Ratio", "How firmly it holds the sound" }, { "compattack", "Attack", "How fast it turns down" }, { "comprelease", "Release", "How fast it lets go" }, { "compmix", "Mix", "How much of the compressed sound is used" } },
        { { "limitbands", "Bands", "At 0 % every peak turns the whole sound down. Higher values turn down mostly the ranges that make the peak, so a bass drum leaves the highs alone. Adds 9 ms of delay. It always measures between the samples too, so Oversampling is not needed" }, { "limitfocus", "Focus", "Which ranges give way first when Bands is up. To the right bass and top, so voices and the middle stay forward. To the left the middle" }, { "limitedge1", "Edge 1", "Where the lowest range ends" }, { "limitedge2", "Edge 2", "Where the second range ends" }, { "limitedge3", "Edge 3", "Where the third range ends" }, { "limitedge4", "Edge 4", "Where the highest range begins" } },
        { { "highat", "Threshold", "The level the highs may reach. Used with Fixed level" }, { "highrange", "Range", "The most it takes away. Used with Relative" }, { "highhertz", "Frequency", "Where the highs begin" }, { "highmix", "Mix", "How much of the effect is used" } },
        { { "clipat", "Clip at", "The clip level, counted from the ceiling. Lower clips more" }, { "clipsoft", "Softness", "Bends the sound gently into the clip level. Cleaner edges, but it reaches more of the sound" }, { "clipedge", "Bass edge", "Where the bass ends when bass and highs are treated apart" }, { "clipdrive", "Drive", "Turns the sound up before the clipper" }, { "clipmix", "Mix", "How much of the clipping is used" } } };
    static const std::vector<Way> modes[] {
        { { "Clean", "Exact and neutral" }, { "Leveller", "Holds still in pauses and moves slowly, for an even level" }, { "Three bands", "Bass, middle and highs are each held on their own" } },
        {},
        { { "Fixed level", "Highs never get louder than Threshold" }, { "Relative", "Turns the highs down when they make up too much of the whole sound, at any loudness" } },
        { { "Whole sound", "Clips everything together. The strongest effect, and bass peaks take some highs with them" }, { "Bass and highs", "Clips bass and highs separately, so a bass drum leaves the highs alone. Adds 8 ms of delay at 48 kHz" }, { "Bass only", "Clips only the bass and leaves the rest alone. Adds 8 ms of delay at 48 kHz" } } };
    linkPower.reset();
    knobs.clear();
    ways.clear();
    setTitle (b.name);
    power.setTitle (juce::String (b.name) + " on");
    power.setTooltip (b.help);
    linkPower = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.tree, b.id, power);
    power.getProperties().set ("parameter", juce::String (b.id));
    for (const auto& i : all[k])
    {
        auto* n = knobs.add (new Knob);
        n->dial.setTitle (i.name);
        n->dial.setTooltip (i.help);
        n->dial.setComponentID (i.id);
        n->dial.setLookAndFeel (&getLookAndFeel());
        n->dial.setColour (juce::Slider::rotarySliderFillColourId, tint);
        addAndMakeVisible (n->dial);
        n->link = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.tree, i.id, n->dial);
        n->dial.getProperties().set ("parameter", juce::String (i.id));
    }
    for (int i = 0; i < (int) modes[k].size(); ++i)
    {
        auto* w = ways.add (new Tool (modes[k][(size_t) i].name));
        w->setTooltip (modes[k][(size_t) i].help);
        w->onClick = [this, i] { choose (juce::String (blocks()[(size_t) kind].id) + "way", i); };
        addAndMakeVisible (w);
    }
    for (auto* t : ways) t->setColour (juce::TextButton::buttonOnColourId, tint);
    for (auto* t : { &power, &hear, &sides[0], &sides[1] }) t->setColour (juce::TextButton::buttonOnColourId, tint);
    resized();
    advance (0);
}

void Panel::advance (float reduction)
{
    if (kind < 0) return;
    now = reduction;
    if (now >= held) { held = now; age = 0; }
    else if (++age > 45) held = juce::jmax (now, held - 0.08f);
    const juce::String id = blocks()[(size_t) kind].id;
    for (size_t i = 0; i < cut.size(); ++i)
    {
        cut[i] = juce::jmax (processor.takenBy ((int) i), cut[i] * 0.86f);
        deep[i] = juce::jmax (cut[i], deep[i] - 0.05f);
    }
    if (kind == (int) Kind::limiter)
    {
        for (auto* k : knobs) if (k->dial.getComponentID() != "limitbands") k->dial.setEnabled (processor.value ("limitbands") > 0);
        std::array<float, openwork::limiter::Damage::length> in, out;
        processor.before.latest (in.data(), (int) in.size());
        processor.after.latest (out.data(), (int) out.size());
        const auto now = processor.canCompare() ? damage.read (in.data(), out.data(), processor.rate(), processor.settings().edges) : std::array<double, openwork::limiter::Damage::ranges> {};
        for (size_t i = 0; i < rough.size(); ++i) rough[i] += ((float) now[i] - rough[i]) * ((float) now[i] > rough[i] ? 0.3f : 0.05f);
    }
    const int way = ways.isEmpty() ? 0 : processor.pick (id + "way");
    for (int i = 0; i < ways.size(); ++i) ways[i]->setToggleState (way == i, juce::dontSendNotification);
    for (int i = 0; i < 2; ++i) sides[i].setToggleState (processor.pick (id + "sides") == i, juce::dontSendNotification);
    hear.setToggleState (processor.heard() == kind, juce::dontSendNotification);
    for (auto* k : knobs)
    {
        const auto name = k->dial.getComponentID();
        if (name == "clipedge" || name == "highrange") k->dial.setEnabled (way > 0);
        if (name == "highat") k->dial.setEnabled (way == 0);
    }
    repaint();
}

void Panel::resized()
{
    auto a = getLocalBounds().removeFromRight (side).reduced (18, 12);
    auto top = a.removeFromTop (28);
    close.setBounds (top.removeFromRight (62));
    top.removeFromRight (8);
    power.setBounds (top.removeFromRight (52));
    a.removeFromTop (8);
    const auto spread = [&] (juce::Rectangle<int> row, std::vector<juce::Component*> parts)
    {
        const int each = (row.getWidth() - 6 * ((int) parts.size() - 1)) / juce::jmax (1, (int) parts.size());
        for (auto* p : parts) { p->setBounds (row.removeFromLeft (each)); row.removeFromLeft (6); }
    };
    std::vector<juce::Component*> modes;
    for (auto* w : ways) modes.push_back (w);
    if (kind != (int) Kind::limiter)
    {
        spread (a.removeFromTop (28), modes);
        spread (a.removeFromBottom (28), { &sides[0], &sides[1], &hear });
    }
    else spread (a.removeFromBottom (28), { &sides[0], &sides[1] });
    a.reduce (0, 6);
    const int tall = juce::jmin (120, a.getHeight() / 2);
    const int columns = 3;
    for (int i = 0; i < knobs.size(); ++i)
    {
        const int w = a.getWidth() / columns;
        knobs[i]->dial.setBounds (a.getX() + (i % columns) * w, a.getY() + (i / columns) * tall + 18, w, tall - 20);
    }
}

void Panel::paint (juce::Graphics& g)
{
    if (kind < 0) return;
    const auto& b = blocks()[(size_t) kind];
    g.fillAll (Skin::night);
    const auto panel = getLocalBounds().removeFromRight (side);
    g.setColour (Skin::panel);
    g.fillRect (panel);
    g.setColour (Skin::rim);
    g.fillRect (panel.withWidth (1));
    g.setColour (Skin::glass (b.tint));
    g.setFont (Skin::font (15, Skin::bold));
    g.drawText (b.name, panel.reduced (18, 12).removeFromTop (28), juce::Justification::centredLeft);
    g.setFont (Skin::font (13));
    for (auto* k : knobs)
    {
        g.setColour (k->dial.isEnabled() ? Skin::muted : Skin::faint);
        g.drawText (k->dial.getTitle(), k->dial.getBounds().withY (k->dial.getY() - 18).withHeight (18), juce::Justification::centred);
    }
    const bool on = processor.on (b.id);
    g.setColour (Skin::muted);
    g.setFont (Skin::font (12.5f));
    juce::String words = b.help;
    if (on) words = held < 0.05f ? "Takes nothing away right now." : "Takes away up to " + juce::String (held, 1) + " dB." + (kind == 3 && held > 4 ? " That is a lot and can sound rough." : "");
    g.drawText (words, juce::Rectangle<int> (18, 8, getWidth() - side - 36, 18), juce::Justification::centredLeft);
    const auto tint = Skin::glass (b.tint).withMultipliedAlpha (on ? 1.0f : 0.35f);
    kind == 1 ? ranges (g, tint, on) : kind == 2 ? shelf (g, tint, on) : curve (g, tint, on);
}

juce::Rectangle<float> Panel::bar (int range) const
{
    constexpr float low = 20, high = 20000;
    const auto a = graph();
    const auto x = [&] (float hz) { return a.getX() + a.getWidth() * std::log (hz / low) / std::log (high / low); };
    float from = low, to = low;
    for (int i = 0; i <= range; ++i)
    {
        from = to;
        to = i + 1 == (int) cut.size() ? high : juce::jmax (from * 1.2f, processor.value ("limitedge" + juce::String (i + 1)));
    }
    return juce::Rectangle<float>::leftTopRightBottom (x (from) + 2, a.getY(), x (to) - 2, a.getBottom());
}

int Panel::rangeAt (juce::Point<float> at) const
{
    if (kind == (int) Kind::limiter) for (int i = 0; i < (int) cut.size(); ++i) if (bar (i).contains (at)) return i;
    return -1;
}

void Panel::mouseMove (const juce::MouseEvent& e)
{
    if (const int now = rangeAt (e.position); std::exchange (over, now) == now) return;
    setMouseCursor (over < 0 ? juce::MouseCursor::NormalCursor : juce::MouseCursor::PointingHandCursor);
    setTooltip (over < 0 ? "" : "Click to hear only this range. The meters keep showing the whole sound");
    repaint();
}

void Panel::mouseDown (const juce::MouseEvent& e)
{
    const int i = rangeAt (e.position);
    if (i < 0) return;
    processor.range = processor.range == i ? -1 : i;
    repaint();
}

void Panel::ranges (juce::Graphics& g, juce::Colour tint, bool on)
{
    const auto a = graph();
    constexpr float low = 20, high = 20000, most = 12;
    const auto x = [&] (float hz) { return a.getX() + a.getWidth() * std::log (hz / low) / std::log (high / low); };
    const auto y = [&] (float db) { return juce::jmap (juce::jmin (most, db), 0.0f, most, a.getY(), a.getBottom()); };
    g.setFont (Skin::font (12));
    for (float db = 0; db <= most; db += 3)
    {
        g.setColour (Skin::rim.withAlpha (db == 0 ? 0.9f : 0.4f));
        g.fillRect (a.getX(), y (db), a.getWidth(), 1.0f);
        g.setColour (Skin::muted);
        g.drawText (juce::String ((int) -db), juce::Rectangle<float> (a.getX() - 42, y (db) - 8, 34, 16), juce::Justification::centredRight);
    }
    for (float hz : { 20.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f, 20000.0f })
    {
        g.setColour (Skin::muted);
        g.drawText (hz < 1000 ? juce::String ((int) hz) : juce::String ((int) hz / 1000) + "k", juce::Rectangle<float> (36, 16).withCentre ({ x (hz), a.getBottom() + 12 }), juce::Justification::centred);
    }
    g.setColour ((processor.range >= 0) ? Skin::glass (4) : Skin::muted);
    g.drawText ((processor.range >= 0) ? "Hearing one range, click it again to stop" : "dB taken from each range, distortion below. Click a range to hear it", juce::Rectangle<float> (a.getX(), a.getY() - 20, a.getWidth(), 16), juce::Justification::left);
    const bool apart = on && (processor.value ("limitbands") > 0 || processor.on ("limitsides"));
    const int heard = processor.range;
    for (int i = 0; i < (int) cut.size(); ++i)
    {
        const auto bar = this->bar (i);
        const float down = apart ? cut[(size_t) i] : on ? now : 0, kept = apart ? deep[(size_t) i] : on ? held : 0;
        g.setColour (i == heard ? Skin::glass (4).withAlpha (0.3f) : Skin::raised.withAlpha (i == over ? 0.85f : 0.45f));
        g.fillRoundedRectangle (bar, 4);
        if (i == heard)
        {
            g.setColour (Skin::glass (4));
            g.drawRoundedRectangle (bar.reduced (0.75f), 4, 1.5f);
        }
        g.setColour (tint.withMultipliedAlpha (0.55f));
        g.fillRoundedRectangle (bar.withBottom (juce::jmax (a.getY(), y (down))), 4);
        g.setColour (Skin::ivory.withAlpha (0.7f));
        if (kept > 0.05f) g.fillRect (bar.withY (y (kept)).withHeight (1.5f));
        g.setColour (Skin::muted);
        g.drawText (minus (kept).upToFirstOccurrenceOf (" ", false, false), bar.withTop (a.getBottom() - 42).withHeight (18), juce::Justification::centred);
        const float part = 100 * rough[(size_t) i];
        g.setColour (part > 10 ? Skin::glass (2) : part > 3 ? Skin::glass (0) : Skin::muted);
        g.drawText ((part < 9.95f ? juce::String (part, 1) : juce::String (juce::roundToInt (part))) + " %", bar.withTop (a.getBottom() - 22).withHeight (18), juce::Justification::centred);
    }
    if (! apart) g.drawText (on ? "Bands is at 0 %, so all ranges move together" : "The limiter is off", a.withSizeKeepingCentre (a.getWidth(), 20).translated (0, 20), juce::Justification::centred);
}

void Panel::curve (juce::Graphics& g, juce::Colour tint, bool on)
{
    const auto a = graph();
    const bool clips = kind == 3;
    const float low = clips ? -18.0f : -48.0f, high = clips ? 18.0f : 0.0f, roof = clips ? 15.0f : 0.0f, step = clips ? 6.0f : 12.0f;
    const auto x = [&] (float db) { return juce::jmap (juce::jlimit (low, high, db), low, high, a.getX(), a.getRight()); };
    const auto y = [&] (float db) { return juce::jmap (juce::jlimit (low, roof, db), low, roof, a.getBottom(), a.getY()); };
    g.setFont (Skin::font (12));
    for (float db = low; db <= high; db += step)
    {
        g.setColour (Skin::rim.withAlpha (std::abs (db) < 0.1f ? 0.9f : 0.4f));
        g.fillRect (x (db), a.getY(), 1.0f, a.getHeight());
        if (db <= roof) g.fillRect (a.getX(), y (db), a.getWidth(), 1.0f);
        g.setColour (Skin::muted);
        const auto text = (db > 0 ? "+" : "") + juce::String ((int) db);
        g.drawText (text, juce::Rectangle<float> (36, 16).withCentre ({ x (db), a.getBottom() + 12 }), juce::Justification::centred);
        if (db <= roof) g.drawText (text, juce::Rectangle<float> (a.getX() - 42, y (db) - 8, 34, 16), juce::Justification::centredRight);
    }
    g.drawText (clips ? "dB over the ceiling, going in" : "dB, going in", a.withY (a.getBottom() + 22).withHeight (16), juce::Justification::centred);
    g.drawText ("Coming out", juce::Rectangle<float> (a.getX(), a.getY() - 20, 120, 16), juce::Justification::left);
    const float level = processor.value ("clipat"), start = processor.value ("compat"), slope = 1 - 1 / processor.value ("compratio");
    const float drive = processor.value (clips ? "clipdrive" : "compdrive"), mix = processor.value (clips ? "clipmix" : "compmix") / 100;
    const double bend = processor.value ("clipsoft") / 100 * 0.7;
    const auto out = [&] (float in)
    {
        const double pushed = juce::Decibels::decibelsToGain ((double) (in + drive), -200.0);
        const double wet = clips ? openwork::limiter::Clipper::shape (pushed, juce::Decibels::decibelsToGain ((double) level), bend) : pushed * juce::Decibels::decibelsToGain (-openwork::compressor::knee (in + drive - start, 6) * slope);
        return (float) juce::Decibels::gainToDecibels (pushed + mix * (wet - pushed), -200.0);
    };
    juce::Path line, gone;
    for (int i = 0; i <= 240; ++i)
    {
        const float db = low + (high - low) * (float) i / 240;
        i == 0 ? line.startNewSubPath (x (db), y (out (db))) : line.lineTo (x (db), y (out (db)));
        i == 0 ? gone.startNewSubPath (x (db), y (out (db))) : gone.lineTo (x (db), y (out (db)));
    }
    for (int i = 240; i >= 0; --i)
    {
        const float db = low + (high - low) * (float) i / 240;
        gone.lineTo (x (db), y (db + drive));
    }
    gone.closeSubPath();
    g.setColour (tint.withMultipliedAlpha (0.12f));
    g.fillPath (gone);
    g.setColour (tint);
    g.strokePath (line, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved));
    if (! on) return;
    const auto spot = [&] (float cut, float size, float strong)
    {
        if (cut < 0.02f) return;
        float in = low;
        while (in < high && in + drive - out (in) < cut) in += 0.05f;
        g.setColour (Skin::ivory.withAlpha (strong));
        g.fillEllipse (juce::Rectangle<float> (size, size).withCentre ({ x (in), y (out (in)) }));
    };
    spot (held, 8, 0.45f);
    spot (now, 12, 1);
}

void Panel::shelf (juce::Graphics& g, juce::Colour tint, bool on)
{
    const auto a = graph();
    constexpr float low = 100, high = 20000, deep = -18;
    const auto x = [&] (float hz) { return a.getX() + a.getWidth() * std::log (hz / low) / std::log (high / low); };
    const auto y = [&] (float db) { return juce::jmap (juce::jmax (deep, db), 0.0f, deep, a.getY(), a.getBottom()); };
    g.setFont (Skin::font (12));
    for (float hz : { 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f, 20000.0f })
    {
        g.setColour (Skin::rim.withAlpha (0.4f));
        g.fillRect (x (hz), a.getY(), 1.0f, a.getHeight());
        g.setColour (Skin::muted);
        g.drawText (hz < 1000 ? juce::String ((int) hz) : juce::String ((int) hz / 1000) + "k", juce::Rectangle<float> (36, 16).withCentre ({ x (hz), a.getBottom() + 12 }), juce::Justification::centred);
    }
    for (float db = 0; db >= deep; db -= 6)
    {
        g.setColour (Skin::rim.withAlpha (db == 0 ? 0.9f : 0.4f));
        g.fillRect (a.getX(), y (db), a.getWidth(), 1.0f);
        g.setColour (Skin::muted);
        g.drawText (juce::String ((int) db), juce::Rectangle<float> (a.getX() - 42, y (db) - 8, 34, 16), juce::Justification::centredRight);
    }
    g.drawText ("dB taken from the highs", juce::Rectangle<float> (a.getX(), a.getY() - 20, 200, 16), juce::Justification::left);
    const float edge = processor.value ("highhertz");
    const auto shape = [&] (float cut)
    {
        juce::Path p;
        const float kept = juce::Decibels::decibelsToGain (-cut);
        for (int i = 0; i <= 200; ++i)
        {
            const float hz = low * std::pow (high / low, (float) i / 200), r = hz / edge;
            const float db = 10 * std::log10 ((1 + kept * kept * r * r) / (1 + r * r));
            i == 0 ? p.startNewSubPath (x (hz), y (db)) : p.lineTo (x (hz), y (db));
        }
        return p;
    };
    g.setColour (tint.withMultipliedAlpha (0.35f));
    g.fillRect (x (edge), a.getY(), 1.0f, a.getHeight());
    const float most = processor.pick ("highway") == 1 ? processor.value ("highrange") * processor.value ("highmix") / 100 : on ? held : 0;
    g.strokePath (shape (most), juce::PathStrokeType (1.5f));
    auto fill = shape (on ? now : 0);
    g.setColour (tint);
    g.strokePath (fill, juce::PathStrokeType (2.5f));
    fill.lineTo (a.getRight(), a.getY());
    fill.lineTo (a.getX(), a.getY());
    fill.closeSubPath();
    g.setColour (tint.withMultipliedAlpha (0.14f));
    g.fillPath (fill);
}
