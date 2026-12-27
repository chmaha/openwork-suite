#include "Editor.h"

using juce::Rectangle;

static constexpr int gap = 8;

StereoEditor::StereoEditor (StereoProcessor& p)
    : Frame (p, "Sets how wide each frequency is, and puts left and right in order", {},
             { { "gainl", "Gain L", "Level of the left side as it comes in", 1, 0 },
               { "panl", "Pan L", "Where the left side goes", 1, 0 },
               { "panr", "Pan R", "Where the right side goes", 2, 0 },
               { "gainr", "Gain R", "Level of the right side as it comes in", 2, 0 },
               { "flipl", "Rev L", "Reverses the left side", 1, 0 },
               { "flipr", "Rev R", "Reverses the right side", 2, 0 },
               { "mutel", "Mute L", "Switches the left side off", 1, 0 },
               { "muter", "Mute R", "Switches the right side off", 2, 0 },
               { "swap", "Swap left and right", "Exchanges the two sides as they come in", 4, 0 },
               { "middle", "Middle", "Level of what both sides have in common", 0, 0 },
               { "middlepan", "Pan", "Moves the middle to one side", 0, 0 },
               { "sidesbalance", "Balance", "Leans the sides to the left or right", 6, 0 },
               { "sides", "Sides", "Level of the difference between left and right", 6, 0 },
               { "mutemiddle", "Mute middle", "Leaves only the sides", 0, 0 },
               { "mutesides", "Mute sides", "Leaves only the middle", 6, 0 },
               { "convert", "Convert", "To M/S: the left output is the middle and the right output the sides. From M/S: the other way round, for a pair of middle and side microphones", 4, 0 },
               { "width", "Width", "Moves the whole curve. 0 % is mono, 100 % leaves the sound as it is", 4, 0 },
               { "spread", "Spread", "Makes a mono sound wide. Its mono version stays exactly the same. The curve and Mono below shape it too", 4, 0 },
               { "rotate", "Rotate", "Turns the whole picture to the left or right without changing the level", 4, 0 },
               { "delay", "Delay", "Holds one side back. Below zero it is the left side", 4, 0 },
               { "output", "Output", "Level at the end", 3, 0 },
               { "shares", "On", "Turns what both sides share, and the rest, up or down. It adds delay while it is on", 3, 0 },
               { "centre", "Centre", "Level of what both sides share", 0, 0 },
               { "around", "Surroundings", "Level of everything else, such as the room", 6, 0 } },
             false, false),
      graph (p), scope (p), helper (p, skin), processor (p)
{
    levels.setVisible (false);
    notes.setVisible (false);
    add (graph);
    add (scope);
    for (auto* t : { &flat, &hold, &mono, &apart, &tasks[0], &tasks[1], &tasks[2] }) addAndMakeVisible (t);
    addChildComponent (helper);
    const char* const about[] { "Makes this track as wide as a recording you like", "Looks for what would get lost in mono and offers a gentler curve", "Finds a late or reversed side and corrects it once" };
    for (int i = 0; i < 3; ++i)
    {
        auto& t = tasks[(size_t) i];
        t.setTooltip (about[i]);
        t.setColour (juce::TextButton::buttonOnColourId, Skin::glass (3));
        t.onClick = [this, i] { helper.turnTo (helper.task() == (Helper::Task) i ? Helper::nothing : (Helper::Task) i); };
    }
    helper.changed = [this] { for (int i = 0; i < 3; ++i) tasks[(size_t) i].setToggleState (helper.task() == (Helper::Task) i, juce::dontSendNotification); };
    flat.setTooltip ("Removes all points and Mono below");
    flat.onClick = [this] { graph.reset(); };
    hold.setTooltip ("Holds the picture still");
    hold.setClickingTogglesState (true);
    hold.onClick = [this] { scope.frozen = hold.getToggleState(); };
    mono.setTooltip ("Hear both sides added together. Switch it off before you export");
    apart.setTooltip ("Hear only the difference between left and right. Switch it off before you export");
    for (auto* t : { &mono, &apart }) t->setColour (juce::TextButton::buttonOnColourId, Skin::glass (0));
    mono.onClick = [&p] { p.put ("hear", p.pick ("hear") == 1 ? 0 : 1); };
    apart.onClick = [&p] { p.put ("hear", p.pick ("hear") == 2 ? 0 : 2); };
    begin (1240, 760, 1060, 640);
}

bool StereoEditor::arrange (Rectangle<int> area)
{
    dock = strip = {};
    area.reduce (gap, gap);
    auto below = area.removeFromBottom (214);
    area.removeFromBottom (gap);
    scopeCard = area.removeFromRight (300);
    area.removeFromRight (gap);
    graph.setBounds (area);
    auto tools = area.reduced (10).withHeight (30);
    for (auto [t, wide] : { std::pair { &tasks[0], 74 }, std::pair { &tasks[1], 102 }, std::pair { &tasks[2], 80 }, std::pair { &flat, 102 } })
    {
        t->setBounds (tools.removeFromLeft (wide));
        tools.removeFromLeft (6);
    }
    helper.setBounds (area.getX() + 10, area.getY() + 48, 400, 186);
    auto r = scopeCard.reduced (10);
    hold.setBounds (r.removeFromTop (26).removeFromRight (72));
    r.removeFromTop (4);
    auto row = r.removeFromBottom (30);
    mono.setBounds (row.removeFromLeft (row.getWidth() / 2 - 3));
    apart.setBounds (row.withTrimmedLeft (6));
    r.removeFromBottom (6);
    scope.setBounds (r);

    const int spare = below.getWidth() - 3 * gap, first = spare * 276 / 1200, second_ = spare * 286 / 1200, fourth = spare * 236 / 1200;
    const int wides[] { first, second_, spare - first - second_ - fourth, fourth };
    for (size_t i = 0; i < 4; ++i) { cards[i] = below.removeFromLeft (wides[i]); below.removeFromLeft (gap); }
    const auto inside = [&] (size_t i) { return cards[i].reduced (10, 0).withTrimmedTop (34).withTrimmedBottom (10); };
    const auto dials = [&] (Rectangle<int> at, std::initializer_list<const char*> ids, int most)
    {
        const int each = at.getWidth() / (int) ids.size();
        for (const char* id : ids) set (id, at.removeFromLeft (each).withSizeKeepingCentre (juce::jmin (each, most), at.getHeight()));
    };
    const auto buttons = [&] (Rectangle<int> at, std::initializer_list<const char*> ids)
    {
        const int n = (int) ids.size(), each = (at.getWidth() - 5 * (n - 1)) / n;
        for (const char* id : ids) { control (id).setBounds (at.removeFromLeft (each)); at.removeFromLeft (5); }
    };
    auto c = inside (0);
    buttons (c.removeFromBottom (28), { "swap" });
    c.removeFromBottom (6);
    buttons (c.removeFromBottom (28), { "flipl", "flipr", "mutel", "muter" });
    dials (c.withTrimmedBottom (4), { "gainl", "panl", "panr", "gainr" }, 84);
    c = inside (1);
    buttons (c.removeFromBottom (28), { "convert" });
    c.removeFromBottom (6);
    buttons (c.removeFromBottom (28), { "mutemiddle", "mutesides" });
    dials (c.withTrimmedBottom (4), { "middle", "middlepan", "sidesbalance", "sides" }, 84);
    dials (inside (2).withTrimmedTop (8).withTrimmedBottom (14), { "width", "spread", "rotate", "delay", "output" }, 108);
    dials (inside (3).withTrimmedTop (8).withTrimmedBottom (14), { "centre", "around" }, 108);
    control ("shares").setBounds (cards[3].reduced (10, 7).withHeight (24).removeFromRight (46));
    return true;
}

void StereoEditor::paint (juce::Graphics& g)
{
    Frame::paint (g);
    card (g, scopeCard.toFloat());
    const auto name = [&g] (const char* words, Rectangle<int> r)
    {
        g.setColour (Skin::muted);
        g.setFont (Skin::font (13, Skin::bold));
        g.drawText (words, r.reduced (13, 0).withTrimmedTop (9).withHeight (20), juce::Justification::centredLeft);
    };
    name ("Scope", scopeCard);
    const char* const names[] { "Left and right", "Middle and sides", "Image", "Centre and surroundings" };
    for (size_t i = 0; i < cards.size(); ++i)
    {
        card (g, cards[i].toFloat());
        name (names[i], cards[i]);
    }
}

void StereoEditor::follow()
{
    for (auto* id : { "gainl", "panl", "panr", "gainr", "flipl", "flipr", "mutel", "muter", "swap", "middle", "middlepan", "sidesbalance", "sides", "mutemiddle", "mutesides", "convert", "width", "spread", "rotate", "delay", "output", "shares", "centre", "around" }) show (id, true);
    for (auto* id : { "centre", "around" }) enable (id, processor.on ("shares"));
    mono.setToggleState (processor.pick ("hear") == 1, juce::dontSendNotification);
    apart.setToggleState (processor.pick ("hear") == 2, juce::dontSendNotification);
}

void StereoEditor::filesDropped (const juce::StringArray& files, int, int) { if (! files.isEmpty()) helper.open (juce::File (files[0])); }
