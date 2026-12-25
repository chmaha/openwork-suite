#include "Around.h"
#include "Bond.h"

using openwork::Bond;

Around::Around (Base& b, Skin& skin) : base (b)
{
    setLookAndFeel (&skin);
    setTitle ("Speakers");
    const bool links = b.tree.getParameter ("speakerlink") != nullptr;
    link.getProperties().set ("parameter", "speakerlink");
    if (links) linked = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (b.tree, "speakerlink", link);
    door.setTooltip ("How the speakers of this surround layout work together");
    door.onClick = [this] { turn (! isVisible()); };
    done.onClick = [this] { turn (false); };
    calm.getProperties().set ("parameter", "speakercalm");
    if (links && b.tree.getParameter ("speakercalm") != nullptr) calmed = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (b.tree, "speakercalm", calm);
    for (auto* l : { &link, &calm })
    {
        l->setSliderStyle (juce::Slider::LinearHorizontal);
        l->setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        l->setDoubleClickReturnValue (true, 50);
        l->setTitle ("Speakers together");
        l->setTooltip ("Left: every speaker works alone. Middle: left and right work together. Right: all of them do");
        l->setColour (juce::Slider::trackColourId, Skin::glass (4));
        l->setColour (juce::Slider::backgroundColourId, Skin::rim);
        l->setColour (juce::Slider::thumbColourId, Skin::ivory);
    }
    if (splits())
    {
        link.setTooltip ("How short peaks work together. " + link.getTooltip());
        calm.setTitle ("Speakers together, recovery");
        calm.setTooltip ("How the slower recovery works together. " + calm.getTooltip());
        addAndMakeVisible (calm);
    }
    follows.setTooltip ("On: the centre works together with the front left and right, as closely as those two do");
    follows.onClick = [this] { base.undo.beginNewTransaction(); base.put ("centrefollows", base.on ("centrefollows") ? 0.0f : 1.0f); };
    centre.setTooltip ("Off: the centre works alone, whatever the others do");
    if (b.guardsLfe()) lfe.setButtonText ("LFE joins in");
    lfe.setTooltip (b.guardsLfe() ? "Off: the LFE is held under the ceiling by itself. On: it also works together with all the others" : "Off: the LFE passes unchanged. On: it is processed by itself and never moves the others");
    door.setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
    const auto flag = [&b] (const char* id) { b.undo.beginNewTransaction(); b.put (id, b.on (id) ? 0 : 1); };
    centre.onClick = [flag] { flag ("centrejoins"); };
    lfe.onClick = [flag] { flag ("lfe"); };
    sides.setTooltip ("Off: the pairs beside and behind you never follow the others. Each pair still works together");
    tops.setTooltip ("Off: the pairs above you never follow the others. Each pair still works together");
    sides.onClick = [flag] { flag ("sidesjoin"); };
    tops.onClick = [flag] { flag ("topsjoin"); };
    for (auto* t : { &follows, &centre, &lfe, &sides, &tops }) t->setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
    addAndMakeVisible (done);
    if (links) for (auto* c : std::initializer_list<juce::Component*> { &link, &follows, &centre, &lfe, &sides, &tops }) addAndMakeVisible (c);
    level.fill (-80);
    hold.fill (-80);
    setVisible (false);
}

void Around::offer (Points p)
{
    points = std::move (p);
    for (int g = 0; g < Speakers::groups; ++g)
    {
        auto* t = groupTools.add (new Tool (g == 0 && points.mixes ? juce::String ("Mixed") : Speakers::groupName (g)));
        t->setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
        t->onClick = [this, g] { points.choose (g); advance (0); };
        addChildComponent (t);
    }
    static const char* const names[] { "Both", "L", "R", "M", "S" };
    static const char* const help[] { "Both speakers of each pair", "Only the left one", "Only the right one", "The middle of each pair", "The sides of each pair" };
    for (int i = 0; i < 5; ++i)
    {
        auto* t = partTools.add (new Tool (names[i]));
        t->setTooltip (help[i]);
        t->setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
        t->onClick = [this, i] { points.pick (i); advance (0); };
        t->setVisible (points.within);
        addChildComponent (t);
    }
    earlier.onClick = [this] { points.step (-1); advance (0); };
    later.onClick = [this] { points.step (1); advance (0); };
    for (auto* t : { &earlier, &later }) if (points.within) addAndMakeVisible (t);
    door.setTooltip ("Which speakers each point works on");
}

void Around::add (Page p)
{
    page = std::move (p);
    front.setButtonText (page.name);
    back.setButtonText (page.other);
    for (auto* t : { &front, &back })
    {
        t->setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
        t->onClick = [this, t] { open (t == &front); };
        addAndMakeVisible (t);
    }
    addChildComponent (page.side);
    door.setTooltip ("How the reverb surrounds the listener");
    open (true);
}

void Around::open (bool own)
{
    first = own;
    front.setToggleState (own, juce::dontSendNotification);
    back.setToggleState (! own, juce::dontSendNotification);
    page.side->setVisible (own);
    for (auto* t : { &earlier, &later }) t->setVisible (! own && points.within);
    for (auto* t : partTools) t->setVisible (! own && points.within);
    lay();
    advance (0);
}

void Around::turn (bool on)
{
    on = on && useful();
    if (on == isVisible()) return;
    setVisible (on);
    door.setToggleState (on, juce::dontSendNotification);
    if (on) { toFront (false); lay(); }
    if (changed) changed();
}

void Around::advance (double passed)
{
    if (isVisible() && ! useful()) turn (false);
    if (! isVisible()) return;
    for (int c = 0; c < base.speakers().count; ++c)
    {
        const auto i = (size_t) c;
        level[i] = juce::jmax (juce::Decibels::gainToDecibels (base.speakerPeak (c), -80.0f), level[i] - (float) (40 * passed));
        hold[i] = juce::jmax (level[i], hold[i] - (float) (8 * passed));
        down[i] = base.downs[i].load (std::memory_order_relaxed);
    }
    if (picks())
    {
        const bool any = points.any();
        for (int g = 0; g < groupTools.size(); ++g) groupTools[g]->setToggleState (points.group() == g, juce::dontSendNotification);
        for (int i = 0; i < partTools.size(); ++i) { partTools[i]->setToggleState (any && points.part() == i, juce::dontSendNotification); partTools[i]->setEnabled (any && (points.splits == nullptr || points.splits())); }
        for (auto* t : { &earlier, &later }) t->setEnabled (any);
        repaint();
        return;
    }
    centre.setToggleState (base.on ("centrejoins"), juce::dontSendNotification);
    lfe.setToggleState (base.on ("lfe"), juce::dontSendNotification);
    follows.setToggleState (base.on ("centrefollows"), juce::dontSendNotification);
    follows.setEnabled (base.speakers().has (Speakers::centre));
    centre.setEnabled (base.speakers().has (Speakers::centre));
    lfe.setEnabled (base.speakers().has (Speakers::lfe));
    sides.setToggleState (base.on ("sidesjoin"), juce::dontSendNotification);
    tops.setToggleState (base.on ("topsjoin"), juce::dontSendNotification);
    sides.setEnabled (base.speakers().has (Speakers::sides) || base.speakers().has (Speakers::rear));
    tops.setEnabled (base.speakers().has (Speakers::tops));
    repaint();
}

juce::String Around::words() const
{
    const auto v = link.getValue();
    if (splits() && std::abs (v - calm.getValue()) > 0.5) return "Peaks and recovery work together differently";
    return v < 0.5 ? "Each speaker on its own" : v < 49.5 ? "Left and right partly together" : v < 50.5 ? "Left and right together" : v < 99.5 ? "Pairs together, the rest partly" : "All speakers together";
}

// Drawing

juce::Colour Around::tint (Speakers::Row r)
{
    switch (r)
    {
        case Speakers::front: return Skin::glass (5);
        case Speakers::centre: return Skin::ivory;
        case Speakers::wide: return Skin::glass (6);
        case Speakers::sides: return Skin::glass (3);
        case Speakers::rear: return Skin::glass (1);
        case Speakers::tops: return Skin::glass (4);
        default: return Skin::glass (0);
    }
}

juce::Rectangle<float> Around::box (int pair, bool second) const
{
    const auto& p = base.speakers().pairs[(size_t) pair];
    const auto a = canvas();
    const float wide = juce::jmin (62.0f, a.getWidth() / 12), tall = juce::jmin (50.0f, a.getHeight() / 9);
    const bool bass = p.row == Speakers::lfe;
    const double angle = juce::degreesToRadians (bass ? 14.5 : p.azimuth), reach = p.elevation > 60 ? 0 : p.elevation > 0 ? 0.52 : 1;
    const float x = (float) (std::sin (angle) * reach) * (a.getWidth() / 2 - wide) * (second ? 1.0f : -1.0f), y = (float) (std::cos (angle) * reach) * (a.getHeight() / 2 - tall);
    return juce::Rectangle<float> (wide, tall).withCentre ({ a.getCentreX() + x, a.getCentreY() - y });
}

int Around::pairAt (juce::Point<float> at) const
{
    for (int i = 0; i < (int) base.speakers().pairs.size(); ++i)
        for (bool second : { false, true })
            if ((! second || ! base.speakers().pairs[(size_t) i].single()) && box (i, second).contains (at)) return i;
    return -1;
}

void Around::mouseMove (const juce::MouseEvent& e)
{
    const int now = picks() ? pairAt (e.position) : -1;
    if (std::exchange (over, now) == now) return;
    setMouseCursor (now < 0 ? juce::MouseCursor::NormalCursor : juce::MouseCursor::PointingHandCursor);
    repaint();
}

void Around::mouseDown (const juce::MouseEvent& e)
{
    if (! picks()) return;
    const int i = pairAt (e.position);
    if (i < 0) return;
    if (paged()) { page.choose (base.speakers().pairs[(size_t) i].row); return advance (0); }
    const int g = (int) base.speakers().pairs[(size_t) i].row + 2;
    points.choose (points.group() == g ? 0 : g);
    advance (0);
}

void Around::lay()
{
    if (! picks()) return;
    auto r = getLocalBounds().removeFromRight (side).reduced (16, 16);
    if (page.side != nullptr)
    {
        auto tabs = r.removeFromTop (30);
        r.removeFromTop (below() - 30);
        front.setBounds (tabs.removeFromLeft (tabs.getWidth() / 2 - 3));
        back.setBounds (tabs.withTrimmedLeft (6));
        page.side->setBounds (r.withTrimmedBottom (36));
    }
    auto top = r.removeFromTop (30);
    later.setBounds (top.removeFromRight (30));
    earlier.setBounds (top.removeFromRight (30));
    r.removeFromTop (12);
    int at = 0, y = r.getY();
    const int wide = (r.getWidth() - 12) / 3;
    for (int g = 0; g < groupTools.size(); ++g)
    {
        groupTools[g]->setVisible ((base.speakers().offers (g) || points.group() == g) && ! (points.mixes && g == 1) && ! paged());
        if (! groupTools[g]->isVisible()) continue;
        groupTools[g]->setBounds (r.getX() + (at % 3) * (wide + 6), y + (at / 3) * 34, wide, 28);
        ++at;
    }
    y += (at + 2) / 3 * 34 + 34;
    for (int i = 0; i < partTools.size(); ++i) partTools[i]->setBounds (r.getX() + i * ((r.getWidth() - 24) / 5 + 6), y, (r.getWidth() - 24) / 5, 28);
}

void Around::resized()
{
    lay();
    auto r = getLocalBounds().removeFromRight (side).reduced (16, 16);
    done.setBounds (r.removeFromBottom (30).removeFromRight (76));
    r.removeFromTop (26);
    link.setBounds (r.removeFromTop (24));
    if (splits())
    {
        r.removeFromTop (4);
        calm.setBounds (r.removeFromTop (24).withTrimmedLeft ((int) label));
        link.setBounds (link.getBounds().withTrimmedLeft ((int) label));
    }
    r.removeFromTop (54);
    for (auto* t : { &follows, &centre, &sides, &tops, &lfe })
    {
        t->setBounds (r.removeFromTop (30));
        r.removeFromTop (8);
    }
}

void Around::paint (juce::Graphics& g)
{
    const auto& speakers = base.speakers();
    const auto a = canvas();
    const auto say = [&g] (const juce::String& t, juce::Rectangle<float> at, juce::Justification how, juce::Colour c, float size = 13, Skin::Weight w = Skin::medium)
    {
        g.setColour (c);
        g.setFont (Skin::font (size, w));
        g.drawText (t, at, how);
    };
    g.fillAll (Skin::night);
    g.setGradientFill (juce::ColourGradient (Skin::dusk, a.getCentreX(), 0, Skin::night, a.getCentreX(), a.getBottom(), false));
    g.fillRect (a);
    g.setColour (Skin::rim.withAlpha (0.7f));
    const auto ring = juce::Rectangle<float> (a.getWidth() - 124, a.getHeight() - 100).withCentre (a.getCentre());
    g.drawEllipse (ring, 1.2f);
    if (speakers.has (Speakers::tops)) g.drawEllipse (ring.withSizeKeepingCentre (ring.getWidth() * 0.52f, ring.getHeight() * 0.52f), 1.2f);
    g.setColour (Skin::muted);
    g.fillEllipse (juce::Rectangle<float> (14, 14).withCentre (a.getCentre()));
    say ("You", juce::Rectangle<float> (60, 18).withCentre (a.getCentre().translated (0, 20)), juce::Justification::centred, Skin::muted);
    const auto together = Bond { link.getValue() / 100 };
    for (int i = 0; i < (int) speakers.pairs.size(); ++i)
    {
        const auto& p = speakers.pairs[(size_t) i];
        if (picks()) break;
        const bool joins = base.part (p) == Bond::Part::joins;
        if (! p.single() && together.pairs() > 0)
        {
            g.setColour (tint (p.row).withAlpha ((float) together.pairs() * 0.55f));
            g.drawLine ({ box (i, false).getCentre(), box (i, true).getCentre() }, 2);
        }
        if (! joins || together.all() <= 0) continue;
        g.setColour (Skin::ivory.withAlpha ((float) together.all() * 0.35f));
        for (bool second : { false, true }) if (! second || ! p.single()) g.drawLine ({ box (i, second).getCentre(), a.getCentre() }, 1.5f);
    }
    for (int i = 0; i < (int) speakers.pairs.size(); ++i)
        for (bool second : { false, true })
        {
            const auto& p = speakers.pairs[(size_t) i];
            const int c = second ? p.b : p.a;
            if (c < 0) continue;
            const auto at = box (i, second);
            const bool reached = ! picks() || paged() || Speakers::covers (points.group(), p);
            const auto colour = tint (p.row).withMultipliedAlpha (reached ? 1.0f : 0.35f);
            juce::Path shape;
            shape.addRoundedRectangle (at, 9);
            g.setColour (Skin::night);
            g.fillPath (shape);
            {
                const juce::Graphics::ScopedSaveState keep (g);
                g.reduceClipRegion (shape);
                g.setColour (colour.withAlpha (0.32f));
                g.fillRect (at.withTop (at.getBottom() - at.getHeight() * juce::jlimit (0.0f, 1.0f, level[(size_t) c] / 60 + 1)));
            }
            g.setColour (colour);
            g.strokePath (shape, juce::PathStrokeType ((picks() && over == i) || (paged() && page.chosen (p.row)) ? 2.8f : 1.6f));
            if (picks())
            {
                const bool words = points.numbers || paged();
                const auto name = words ? at.withHeight (at.getHeight() / 2 + 2).translated (0, 3) : at;
                say (speakers.labels[c], name, juce::Justification::centred, Skin::ivory.withAlpha (reached ? 1.0f : 0.5f), 14, Skin::bold);
                if (paged()) say (page.mark (i), at.withTop (at.getCentreY() - 1), juce::Justification::centred, Skin::ivory, 12.5f);
                else if (points.numbers) say (hold[(size_t) c] < -70 ? juce::String ("--") : juce::String (hold[(size_t) c], 1), at.withTop (at.getCentreY() - 1), juce::Justification::centred, Skin::ivory, 12.5f);
                continue;
            }
            const float d = down[(size_t) c];
            say (speakers.labels[c], at.withHeight (at.getHeight() / 2 + 2).translated (0, 3), juce::Justification::centred, Skin::ivory, 14, Skin::bold);
            say (base.part (p) == Bond::Part::idle ? juce::String ("off") : std::abs (d) < 0.05f ? juce::String ("0.0") : (d > 0 ? "-" : "+") + juce::String (std::abs (d), 1), at.withTop (at.getCentreY() - 1), juce::Justification::centred, Skin::ivory, 12.5f);
        }
    auto r = getLocalBounds().toFloat().removeFromRight ((float) side);
    g.setColour (Skin::panel);
    g.fillRect (r);
    g.setColour (Skin::rim);
    g.fillRect (r.withWidth (1));
    r.reduce (16, 16);
    r.removeFromTop ((float) below());
    if (paged()) return;
    if (picks())
    {
        say (points.title(), r.withHeight (30).withTrimmedRight (66), juce::Justification::centredLeft, Skin::ivory, 14, Skin::bold);
        const auto parts = partTools[0]->getBounds().toFloat();
        if (points.within) say ("Within each pair", { parts.getX(), parts.getY() - 26, 200, 22 }, juce::Justification::centredLeft, Skin::muted, 12.5f);
        g.setColour (Skin::muted);
        g.setFont (Skin::font (12.5f));
        g.drawFittedText (points.note, juce::Rectangle<float> (r.getX(), points.within ? parts.getBottom() + 14 : parts.getY() - 20, r.getWidth(), 120).toNearestInt(), juce::Justification::topLeft, 6, 1.0f);
        return;
    }
    say ("Speakers together", r.removeFromTop (22), juce::Justification::centredLeft, Skin::ivory, 14, Skin::bold);
    r.removeFromTop (28);
    if (splits())
    {
        say ("Peaks", link.getBounds().toFloat().withX (r.getX()).withWidth (label), juce::Justification::centredLeft, Skin::muted);
        say ("Recovery", calm.getBounds().toFloat().withX (r.getX()).withWidth (label), juce::Justification::centredLeft, Skin::muted);
        r.removeFromTop (28);
    }
    const auto ends = r.removeFromTop (18).withTrimmedLeft (splits() ? label : 0);
    say ("Each alone", ends, juce::Justification::centredLeft, Skin::muted, 12);
    say ("Pairs", ends, juce::Justification::centred, Skin::muted, 12);
    say ("All", ends, juce::Justification::centredRight, Skin::muted, 12);
    say (words(), r.removeFromTop (24), juce::Justification::centredLeft, Skin::ivory);
    r.removeFromTop (206);
    g.setColour (Skin::muted);
    g.setFont (Skin::font (12.5f));
    g.drawFittedText ("The numbers show how many dB each speaker is turned down.", r.removeFromTop (40).toNearestInt(), juce::Justification::topLeft, 2, 1.0f);
}
