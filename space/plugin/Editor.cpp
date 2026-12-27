#include "Editor.h"
#include "Numbers.h"

using namespace openwork::space;
using juce::Rectangle;

static constexpr int gap = 8;

Segments::Segments (Base& b, juce::String parameter, juce::StringArray w, int t) : base (b), id (std::move (parameter)), words (std::move (w)), tint (t)
{
    getProperties().set ("parameter", id);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void Segments::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    const float wide = r.getWidth() / (float) words.size();
    g.setColour (Skin::night);
    g.fillRoundedRectangle (r, 8);
    g.setColour (Skin::rim);
    g.drawRoundedRectangle (r.reduced (0.5f), 8, 1);
    for (int i = 0; i < words.size(); ++i)
    {
        const auto part = Rectangle<float> (r.getX() + wide * (float) i, r.getY(), wide, r.getHeight()).reduced (3);
        const bool on = i == base.pick (id), meant = base.pick (id) == 0 && i == own + 1;
        if (on) { g.setColour (Skin::glass (tint).withAlpha (0.9f)); g.fillRoundedRectangle (part, 6); }
        if (meant) { g.setColour (Skin::glass (tint).withAlpha (0.7f)); g.drawRoundedRectangle (part.reduced (0.5f), 6, 1.4f); }
        g.setColour (on ? Skin::night : meant ? Skin::ivory : Skin::muted);
        g.setFont (Skin::font (13.5f, on ? Skin::bold : Skin::medium));
        g.drawFittedText (words[i], part.toNearestInt(), juce::Justification::centred, 1);
    }
}

void Segments::mouseDown (const juce::MouseEvent& e)
{
    base.undo.beginNewTransaction();
    base.put (id, (float) juce::jlimit (0, words.size() - 1, e.x * words.size() / juce::jmax (1, getWidth())));
    repaint();
}

SpaceEditor::SpaceEditor (SpaceProcessor& p)
    : Frame (p, "Places sound around you, from mono to 9.1.6, and on headphones", {},
             { { "input", "Input", "What comes in. Choose Stereo if a stereo recording sits on a track with more channels", 4, 0 },
               { "target", "Loudspeakers", "The loudspeakers to make. Automatic takes those of the track, or 5.1 on a stereo track", 4, 0 },
               { "*turn", "Turn", "Turns the sound around you. Above zero is to the left", 0, 0 },
               { "*open", "Opening", "How far left and right are from their middle", 0, 0 },
               { "*height", "Height", "Raises the sound. It needs loudspeakers above you", 0, 0 },
               { "*size", "Size", "Spreads the sound over more loudspeakers", 0, 0 },
               { "*distance", "Distance", "Farther away is quieter, with softer highs. 1 is as far as the loudspeakers", 0, 0 },
               { "*level", "Level", "Level of this sound", 0, 0 },
               { "*delay", "Delay", "Holds this sound back", 0, 0 },
               { "centre", "Centre", "Takes what is in the middle of left and right into the centre loudspeaker", 2, 0 },
               { "around", "Around", "Adds the room sound of the recording to the loudspeakers around you. The front stays as it is", 2, 0 },
               { "above", "Above", "How much of it comes from above", 2, 0 },
               { "wides", "Wides", "How much of it comes from the wide loudspeakers of 9.1", 2, 0 },
               { "soft", "Softness", "Takes highs off the room sound behind and above you", 2, 0 },
               { "late", "Lateness", "Holds the room sound back, so that you still hear the music in front", 2, 0 },
               { "lowest", "LFE", "Sends bass to the LFE loudspeaker. Music seldom needs it", 2, 0 },
               { "foldcentre", "Centre", "Level of the centre when there is no centre loudspeaker", 3, 0 },
               { "foldaround", "Surrounds", "Level of the sides and rears when there are no loudspeakers around you", 3, 0 },
               { "foldabove", "Tops", "Level of the sound from above when there are no loudspeakers above you", 3, 0 },
               { "foldbass", "LFE", "Level of the LFE when there is no LFE loudspeaker. Usually it is left out", 3, 0 },
               { "room", "Room", "Headphones only: how much you hear of the studio the loudspeakers stand in", 6, 0 },
               { "output", "Output", "Level at the end", 6, 0 },
               { "even", "Equally loud", "Plays headphones, stereo, mono and 5.1 as loud as the loudspeakers, to compare them. Switch it off before you export", 6, 0 } },
             false, false),
      room (p), height (p, room), check (p), hear (p, "hear", { "Automatic", "Speakers", "Headphones", "Stereo", "Mono", "5.1" }, 6), processor (p)
{
    levels.setVisible (false);
    notes.setVisible (false);
    add (room);
    add (height);
    add (check);
    addAndMakeVisible (hear);
    hear.setTooltip ("How you hear it, and what leaves the plugin. Automatic: loudspeakers if the track has enough channels, otherwise headphones");
    for (auto* t : { &reset, &all }) addAndMakeVisible (t);
    reset.setTooltip ("Puts this sound back where it belongs");
    all.setTooltip ("Puts every sound back where it belongs");
    reset.onClick = [this] { room.home (room.chosen); };
    all.onClick = [this] { for (int k = 0; k < SpaceProcessor::movable; ++k) room.home (k); };
    room.choose = [this] (int k) { select (k); };
    bind ("s1");
    begin (1260, 800, 1100, 700);
}

void SpaceEditor::select (int k)
{
    room.chosen = k;
    bind ("s" + juce::String (k + 1));
    follow();
    repaint();
}

bool SpaceEditor::arrange (Rectangle<int> area)
{
    dock = strip = {};
    area.reduce (gap, gap);
    top = area.removeFromTop (46);
    area.removeFromTop (gap);
    auto below = area.removeFromBottom (158);
    area.removeFromBottom (gap);
    auto t = top.reduced (10, 8);
    t.removeFromLeft (28);
    control ("input").setBounds (t.removeFromLeft (128));
    t.removeFromLeft (104);
    control ("target").setBounds (t.removeFromLeft (118));
    t.removeFromLeft (52);
    hear.setBounds (t.removeFromLeft (juce::jmin (500, t.getWidth())));

    const int right = juce::jlimit (560, 720, area.getWidth() / 2);
    auto side = area.removeFromRight (right);
    area.removeFromRight (gap);
    room.setBounds (area);
    cards[0] = side.removeFromBottom (170);
    side.removeFromBottom (gap);
    height.setBounds (side.removeFromLeft ((side.getWidth() - gap) / 2));
    side.removeFromLeft (gap);
    check.setBounds (side);

    const int spare = below.getWidth() - 2 * gap;
    const int wides[] { spare * 7 / 13, spare * 4 / 13, spare - spare * 7 / 13 - spare * 4 / 13 };
    for (size_t i = 0; i < 3; ++i) { cards[i + 1] = below.removeFromLeft (wides[i]); below.removeFromLeft (gap); }
    const auto dials = [&] (Rectangle<int> at, std::initializer_list<const char*> ids)
    {
        const int each = at.getWidth() / (int) ids.size();
        for (const char* id : ids) set (id, at.removeFromLeft (each).withSizeKeepingCentre (juce::jmin (each, 104), at.getHeight()));
    };
    const auto inside = [&] (size_t i) { return cards[i].reduced (10, 0).withTrimmedTop (36).withTrimmedBottom (8); };
    dials (inside (0), { "*turn", "*open", "*height", "*size", "*distance", "*level", "*delay" });
    dials (inside (1), { "centre", "around", "above", "wides", "soft", "late", "lowest" });
    dials (inside (2), { "foldcentre", "foldaround", "foldabove", "foldbass" });
    dials (inside (3), { "room", "output" });
    auto row = cards[0].reduced (10, 6).withHeight (26);
    all.setBounds (row.removeFromRight (96));
    row.removeFromRight (6);
    reset.setBounds (row.removeFromRight (92));
    control ("even").setBounds (cards[3].reduced (8, 6).withHeight (24).removeFromRight (96));
    return true;
}

juce::String SpaceEditor::words() const
{
    const int needs = processor.outputs(), has = processor.tracks();
    if (needs > has) return "This needs " + juce::String (needs) + " channels, the track has " + juce::String (has);
    const char* const ways[] { "for loudspeakers", "on headphones", "folded to stereo", "folded to mono", "folded to 5.1" };
    return juce::String (openwork::space::name (processor.inFormat())) + " to " + openwork::space::name (processor.target()) + ", " + ways[processor.heard()];
}

void SpaceEditor::paint (juce::Graphics& g)
{
    Frame::paint (g);
    card (g, top.toFloat());
    const auto name = [&g] (const juce::String& words, Rectangle<int> r, juce::Colour c = Skin::muted)
    {
        g.setColour (c);
        g.setFont (Skin::font (13, Skin::bold));
        g.drawText (words, r.reduced (13, 0).withTrimmedTop (9).withHeight (20), juce::Justification::centredLeft);
    };
    const auto before = [&g] (const juce::String& words, const juce::Component& c, int wide)
    {
        g.setColour (Skin::muted);
        g.setFont (Skin::font (13, Skin::bold));
        g.drawText (words, c.getX() - wide - 8, c.getY(), wide, c.getHeight(), juce::Justification::centredRight);
    };
    before ("In", control ("input"), 24);
    before ("Loudspeakers", control ("target"), 92);
    before ("Hear", hear, 40);
    const bool lacks = processor.outputs() > processor.tracks();
    g.setColour (lacks ? Skin::glass (0) : Skin::muted);
    g.setFont (Skin::font (13));
    g.drawFittedText (shown, top.withLeft (hear.getRight() + 12).reduced (0, 6).withTrimmedRight (12), juce::Justification::centredRight, 2);
    for (const auto& c : cards) card (g, c.toFloat());
    name (juce::String (openwork::space::kindName (room.chosen)) + (processor.inFormat() == mono && room.chosen == fronts ? " (mono)" : ""), cards[0], Dots::colour (room.chosen));
    name ("Added from the recording", cards[1]);
    name ("Folding down", cards[2]);
    name ("Out", cards[3]);
}

void SpaceEditor::follow()
{
    for (auto* id : { "input", "target", "*turn", "*open", "*height", "*size", "*distance", "*level", "*delay", "centre", "around", "above", "wides", "soft", "late", "lowest", "foldcentre", "foldaround", "foldabove", "foldbass", "room", "output", "even" }) show (id, true);
    const auto &in = layout (processor.inFormat()), &out = layout (processor.target());
    const auto has = [&in] (int k) { return std::any_of (in.begin(), in.end(), [k] (const Place& p) { return kind (p) == k; }); };
    if (! has (room.chosen)) { select (kind (in.front())); return; }
    const auto adds = [&] (Row r) { return holds (out, r) && ! holds (in, r); };
    const bool any = adds (sides) || adds (rear) || adds (tops) || adds (wide), folds = processor.heard() >= asStereo;
    enable ("*open", in.size() > 1 && room.chosen != centres);
    enable ("centre", adds (centre) && in.size() > 1);
    for (auto* id : { "around", "soft", "late" }) enable (id, any);
    enable ("above", adds (tops));
    enable ("wides", adds (wide));
    enable ("lowest", holds (out, lfe));
    const auto lost = [&] (Row r) { return (holds (in, r) && ! holds (out, r)) || (folds && holds (out, r)); };
    enable ("foldcentre", lost (centre));
    enable ("foldaround", lost (sides) || lost (rear));
    enable ("foldabove", lost (tops));
    enable ("foldbass", lost (lfe));
    enable ("room", processor.heard() == phones);
    enable ("even", processor.heard() != aloud);
    hear.follow (processor.heard());
    if (const auto now = words(); std::exchange (shown, now) != now) repaint();
}
