#include "Editor.h"

using namespace openwork::eq;
using juce::Colour;
using P = EqProcessor;

static const char* const others[] { "restthreshold", "restratio", "restrange", "restattack", "restrelease" };
static const char* const dials[] { "*freq", "*gain", "*q", "*range", "*threshold", "*attack", "*release", "*density" };

EqEditor::EqEditor (EqProcessor& p)
    : Frame (p, "A dynamic and spectral equaliser", { "Bands" },
             { { "*freq", "Frequency", "", 0, 0 }, { "*gain", "Gain", "", 0, 0 }, { "*q", "Q", "", 0, 0 }, { "*range", "Range", "", 0, 0 }, { "*threshold", "Threshold", "", 0, 0 }, { "*attack", "Attack", "", 0, 0 }, { "*release", "Release", "", 0, 0 },
               { "*density", "Density", "How narrow the spectral cuts are", 0, 0 },
               { "*shape", "Shape", "", 0, 0 }, { "*slope", "Slope", "Click for steps, drag for any slope in between", 0, 0, Item::steps }, { "*linked", "Linked gain and Q", "The more gain, the narrower the bell, as on many analogue desks", 0, 0 }, { "*place", "Placement", "", 0, 0 },
               { "*active", "Band on or off", "Band on or off", 0, 0 },
               { "*moving", "Dynamics", "Turns the band's movement off without losing its range", 0, 0 },
               { "*spectral", "Spectral", "Moves only the frequencies that pass the threshold, not the whole band. Adds latency", 0, 0 },
               { "*sloped", "Tilt", "Lowers the spectral threshold by 3 dB per octave, so highs react as readily as lows", 0, 0 },
               { "rest", "Everything else", "One more dot, at the right edge, for all that no other dynamic band covers. Bands with a range keep their own settings, and the rest is held together", 3, 0 },
               { "restkind", "Works", "Turn down holds loud parts back. Turn up lifts quiet parts. Expand turns quiet parts further down", 3, 0 },
               { "restthreshold", "Threshold", "Turn down acts above this level, Turn up and Expand below it. It counts only what the other dynamic bands leave", 3, 0 },
               { "restratio", "Ratio", "How strongly", 3, 0 }, { "restrange", "Range", "The most it may change", 3, 0 },
               { "restattack", "Attack", "Time to reach 90 % when the sound gets louder", 3, 0 }, { "restrelease", "Release", "Time to reach 90 % when the sound gets quieter", 3, 0 },
               { "scale", "Gain scale", "Strengthens or softens every band at once", 0, 0 }, { "output", "Output", "", 0, 0 }, { "pan", "Pan", "Turns one side down", 0, 0 }, { "panside", "M/S", "Pans between mid and side instead of left and right", 5, 0 },
               { "character", "Character", "Subtle rounds off peaks above full scale. Warm adds second harmonics, most in the bass", 0, 0 },
               { "auto", "Auto gain", "Balances the output level against the drawn curve", 3, 0 }, { "invert", "Invert phase", "Invert phase", 2, 0 },
               { "lowmono", "Low mono", "Below this frequency the sides fade out, so the bass sits in the middle. The middle keeps in step with the sides, and nothing is delayed", 0, 0, Item::steps },
               { "mode", "Phase", "", 0, 0 }, { "resolution", "Resolution", "For linear phase and spectral bands. Higher settings are more exact in the bass and add more latency", 0, 0 } }, false, false),
      graph (p), helper (p, graph, skin), processor (p)
{
    add (graph);
    levels.setVisible (false);
    notes.setVisible (false);
    bind ("b1_");
    for (const char* id : { "scale", "output", "pan" }) static_cast<juce::Slider&> (control (id)).setColour (juce::Slider::rotarySliderFillColourId, Skin::ivory);
    static_cast<Tool&> (control ("*active")).icon = Skin::Icon::power;
    static_cast<Tool&> (control ("*linked")).icon = Skin::Icon::link;
    auto& slope = static_cast<Stepper&> (control ("*slope"));
    auto& low = static_cast<Stepper&> (control ("lowmono"));
    low.steps = { 19, 60, 80, 100, 120, 150, 200, 300 };
    low.words = [&low] { return low.getValue() < 20 ? juce::String ("Low mono off") : "Low mono " + low.getTextFromValue (low.getValue()); };
    slope.steps.assign (slopes.begin(), slopes.end());
    slope.fits = [this] (double v) { return graph.chosen() >= 0 && slopeFits (processor.band (graph.chosen()).shape, (float) v); };
    slope.words = [this] { return graph.chosen() < 0 ? juce::String() : P::slopeText (processor.band (graph.chosen()).order * 6); };
    static_cast<juce::Slider&> (control ("pan")).textFromValueFunction = [this] (double v)
    {
        const int part = juce::roundToInt (std::abs (v));
        const bool sides = (processor.value ("panside") > 0.5f);
        return part == 0 ? juce::String ("Centre") : juce::String (part) + (v < 0 ? (sides ? " % mid" : " % left") : (sides ? " % side" : " % right"));
    };
    static_cast<juce::Slider&> (control ("pan")).updateText();
    static_cast<Tool&> (control ("invert")).setButtonText (juce::String::fromUTF8 ("\xc3\x98"));
    for (auto* b : { &external, &listen, &remove, &earlier, &later }) addChildComponent (*b);
    for (auto* b : { &analyser, &height, &sketch, &keys, &smart }) addAndMakeVisible (*b);
    for (auto* b : { &listen, &remove, &earlier, &later }) b->setTooltip (b->getName());
    listen.setClickingTogglesState (true);
    external.setTooltip ("What the band listens to");
    height.setTooltip ("Height of the graph");
    external.onClick = [this] { sideMenu(); };
    remove.onClick = [this] { graph.removeGroup(); };
    speakers()->offer ({ [this] { return graph.chosen() < 0 ? juce::String ("In view") : "Band " + juce::String (graph.chosen() + 1) + " works on"; },
                         [this] { return graph.chosen() >= 0; },
                         [this] { return graph.chosen() < 0 ? processor.view ("focus", 0) : processor.group (graph.chosen()); },
                         [this] { return graph.chosen() < 0 ? 0 : (int) processor.value (graph.chosen(), P::place); }, nullptr,
                         [this] (int g) { if (graph.chosen() < 0) processor.show ("focus", g); else graph.apply (P::reach, (float) g); },
                         [this] (int part) { graph.apply (P::place, (float) part); },
                         [this] (int by) { graph.step (by); },
                         "Click a speaker or a group. The graph and its analyser show the speakers chosen here. A band rests when the layout does not have its speakers, and keeps the choice for later." });
    earlier.onClick = [this] { graph.step (-1); };
    later.onClick = [this] { graph.step (1); };
    analyser.onClick = [this] { analyserMenu(); };
    sketch.setTooltip ("Draw a curve in one stroke, and it becomes ordinary bands. Go back while drawing to erase");
    keys.setTooltip ("Shows piano keys, and bands snap to notes while you drag. Hold Shift to move freely. Right-click the scale for tuning");
    sketch.onClick = [this] { graph.sketching = ! graph.sketching; follow(); };
    keys.onClick = [this] { processor.show ("keys", processor.view ("keys", 0) == 0); follow(); };
    height.onClick = [this] { heightMenu(); };
    smart.setTooltip ("Listens to your sound and suggests bands: match a target, find resonances, trim the ends");
    smart.onClick = [this] { help (! helper.isVisible()); };
    listen.onClick = [this] { processor.listen = listen.getToggleState() ? graph.chosen() : -1; };
    for (auto* t : { &sketch, &keys, &smart }) t->setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
    hint.setText ("Click the line and drag to shape the sound, or double-click anywhere", juce::dontSendNotification);
    hint.setFont (Skin::font (17, Skin::light));
    hint.setColour (juce::Label::textColourId, Skin::muted);
    hint.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (hint);
    covers.setFont (Skin::font (13.5f));
    covers.setColour (juce::Label::textColourId, Skin::muted);
    covers.setJustificationType (juce::Justification::topLeft);
    covers.setMinimumHorizontalScale (1);
    addChildComponent (covers);
    static_cast<juce::Button&> (control ("rest")).onClick = [this] { graph.chooseRest (processor.Base::on ("rest")); follow(); };
    addAndMakeVisible (slim);
    addChildComponent (helper);
    graph.changed = [this] { follow(); };
    if (auto* narrow = dynamic_cast<juce::Button*> (&control ("*spectral")))
        narrow->onClick = [this, narrow] { if (narrow->getToggleState() && narrow->isMouseOver() && shown >= 0 && graph.chosen() == shown) processor.parameter (graph.chosen(), P::sloped).setValueNotifyingHost (1); };
    trade ("*gain", "*range");
    begin (1180, 740, 1040, 580);
}

EqEditor::~EqEditor()
{
    end();
    processor.listen = -1;
    processor.hear = -1;
}

void EqEditor::analyserMenu()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&skin);
    auto& p = processor;
    m.addItem ("Show before EQ", true, p.view ("before", 1) != 0, [&p] { p.show ("before", p.view ("before", 1) == 0); });
    m.addItem ("Show after EQ", true, p.view ("after", 1) != 0, [&p] { p.show ("after", p.view ("after", 1) == 0); });
    m.addItem ("Show sidechain", true, p.view ("outside", 0) != 0, [&p] { p.show ("outside", p.view ("outside", 0) == 0); });
    m.addItem ("Grab peaks", true, p.view ("grab", 1) != 0, [&p] { p.show ("grab", p.view ("grab", 1) == 0); });
    m.addItem ("Freeze, keeping the highest", true, graph.frozen, [this] { graph.frozen = ! graph.frozen; });
    m.addSeparator();
    const auto choices = [&] (const char* title, const char* key, int normal, std::initializer_list<std::pair<const char*, int>> items)
    {
        juce::PopupMenu sub;
        for (const auto& [text, v] : items) sub.addItem (text, true, p.view (key, normal) == v, [&p, key, v = v] { p.show (key, v); });
        m.addSubMenu (title, sub);
    };
    choices ("Speed", "speed", 1, { { "Slow", 0 }, { "Medium", 1 }, { "Fast", 2 } });
    choices ("Resolution", "bins", 13, { { "Low", 11 }, { "Medium", 12 }, { "High", 13 }, { "Highest", 14 } });
    choices ("Range", "range", 90, { { "60 dB", 60 }, { "90 dB", 90 }, { "120 dB", 120 } });
    choices ("Tilt", "tilt", 45, { { "None", 0 }, { "3 dB/oct", 30 }, { "4.5 dB/oct", 45 }, { "6 dB/oct", 60 } });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (analyser));
}

void EqEditor::heightMenu()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&skin);
    for (int v : { 0, 3, 6, 12, 30 }) m.addItem (v == 0 ? juce::String ("Automatic") : juce::String (v) + " dB", true, processor.view ("span", 0) == v, [this, v] { processor.show ("span", v); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (height));
}

void EqEditor::sideMenu()
{
    const int b = graph.chosen();
    if (b < 0) return;
    juce::PopupMenu m;
    m.setLookAndFeel (&skin);
    const auto toggle = [this] (P::Field f, float v) { graph.apply (f, v); };
    const bool outside = processor.value (b, P::external) > 0.5f, free = processor.value (b, P::ranged) > 0.5f, heard = processor.hear == b;
    m.addItem ("Listen to the main signal", true, ! outside, [toggle] { toggle (P::external, 0); });
    m.addItem ("Listen to the sidechain input", true, outside, [toggle] { toggle (P::external, 1); });
    m.addSeparator();
    if (const auto place = (Place) (int) processor.value (b, P::place); place != Place::stereo && ! processor.mono())
    {
        static const char* const parts[] { "", "left side", "right side", "middle", "sides" };
        const auto band = processor.band (b);
        Band other = band;
        other.crossed = true;
        const bool across = band.crossed;
        m.addItem ("Listen to the " + juce::String (parts[(size_t) place]) + ", like the band", true, ! across, [toggle] { toggle (P::crossed, 0); });
        m.addItem ("Listen to the " + juce::String (parts[(size_t) heardPlace (other)]) + " instead", true, across, [toggle] { toggle (P::crossed, 1); });
        m.addSeparator();
    }
    m.addItem ("Only around the band", true, ! free, [toggle] { toggle (P::ranged, 0); });
    m.addItem ("Choose the range on the graph", true, free, [toggle] { toggle (P::ranged, 1); });
    m.addSeparator();
    m.addItem ("Hear what the band hears", true, heard, [this, b, heard] { processor.hear = heard ? -1 : b; });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (external));
}

void EqEditor::moved (double passed)
{
    slim.feed (base, passed);
    helper.advance();
}

void EqEditor::help (bool on)
{
    if (on) helper.open();
    else helper.leave();
    helper.toFront (false);
    follow();
}

bool EqEditor::isInterestedInFileDrag (const juce::StringArray& files) { return std::any_of (files.begin(), files.end(), [] (const juce::String& f) { return Helper::readable (f); }); }

void EqEditor::filesDropped (const juce::StringArray& files, int, int)
{
    help (true);
    helper.drop (files);
}

void EqEditor::follow()
{
    const int b = graph.chosen();
    const bool any = b >= 0;
    processor.watch (any ? processor.group (b) : processor.view ("focus", 0));
    graph.follow();
    if (any) bind ("b" + juce::String (b + 1) + "_");
    const auto kind = any ? processor.band (b).shape : Shape::bell;
    if (b != shown || kind != shownKind)
    {
        const auto tint = Skin::glass (b);
        for (const char* id : dials) static_cast<juce::Slider&> (control (id)).setColour (juce::Slider::rotarySliderFillColourId, tint);
        for (const char* id : { "*active", "*moving", "*spectral", "*sloped", "*linked" }) control (id).setColour (juce::TextButton::buttonOnColourId, tint);
        for (auto* t : { &external, &listen, &remove, &earlier, &later }) t->setColour (juce::TextButton::buttonOnColourId, tint);
        if (b != shown)
        {
            if (processor.listen >= 0) processor.listen = b;
            processor.hear = -1;
        }
        shown = b;
        shownKind = kind;
        repaint (dock);
    }
    listen.setToggleState (any && processor.listen == b, juce::dontSendNotification);
    if (processor.listen >= 0 && graph.quiet()) processor.setSoloLevel (processor.soloLevel());
    for (const char* id : dials) show (id, any);
    for (const char* id : { "*shape", "*slope", "*active", "*moving", "*spectral", "*sloped", "*linked" }) show (id, any);
    const bool mono = processor.mono(), sides = (processor.value ("panside") > 0.5f);
    show ("*place", any && ! mono);
    enable ("pan", ! mono);
    enable ("panside", ! mono);
    enable ("lowmono", ! mono);
    if (sides != pannedSides)
    {
        pannedSides = sides;
        static_cast<juce::Slider&> (control ("pan")).updateText();
    }
    for (auto* t : { &external, &listen, &remove, &earlier, &later }) t->setVisible (any);
    const bool rest = ! any && graph.restChosen();
    for (const char* id : others) show (id, rest);
    show ("restkind", rest);
    covers.setVisible (rest);
    if (rest) covers.setText (graph.restCovers(), juce::dontSendNotification);
    hint.setVisible (! any && ! rest);
    sketch.setToggleState (graph.sketching, juce::dontSendNotification);
    smart.setToggleState (helper.isVisible(), juce::dontSendNotification);
    keys.setToggleState (processor.view ("keys", 0) != 0, juce::dontSendNotification);
    analyser.setButtonText (graph.frozen ? "Frozen" : "Analyser");
    const int tall = processor.view ("span", 0);
    height.setButtonText (tall == 0 ? juce::String ("Auto") : juce::String (tall) + " dB");
    enable ("resolution", processor.linearPhase() || processor.usesSpectra());
    auto& fine = static_cast<juce::ComboBox&> (control ("resolution"));
    fine.setItemEnabled (5, processor.linearPhase());
    if (! processor.linearPhase() && fine.getSelectedId() > 4) fine.setText (fine.getItemText (3), juce::dontSendNotification);
    if (! any) return;

    const bool moves = hasGain (kind), narrow = moves && processor.value (b, P::spectral) > 0.5f;
    for (const char* id : { "*gain", "*range", "*threshold", "*attack", "*release", "*spectral" }) enable (id, moves);
    for (const char* id : { "*sloped", "*density" }) enable (id, narrow);
    enable ("*moving", moves && std::abs (processor.value (b, P::range)) > 0.01f);
    external.setEnabled (moves);
    external.setToggleState (processor.value (b, P::external) > 0.5f || processor.value (b, P::ranged) > 0.5f || processor.band (b).crossed || processor.hear == b, juce::dontSendNotification);
    enable ("*slope", hasSlope (kind));
    control ("*slope").repaint();
    enable ("*linked", kind == Shape::bell);
    const bool runs = moves && std::abs (processor.band (b).range) > 0.01;
    ring ("*threshold", runs && ! narrow ? (float) processor.heardLevel (b) : -120.0f);
    ring ("*range", runs ? (float) (narrow ? processor.spectralGain (processor.value (b, P::frequency)) : processor.liveGain (b)) : 0.0f, "now");
}

void EqEditor::paint (juce::Graphics& g)
{
    Frame::paint (g);
    const int b = graph.chosen();
    g.setColour (Skin::rim);
    for (int x : dividers)
        if (x > 0 && (b >= 0 || x == dividers[1])) g.fillRect (x, dock.getY() + 22, 1, dock.getHeight() - 44);
    if (b < 0) return;
    const auto c = badge.toFloat().getCentre();
    const auto tint = Skin::glass (b);
    g.setGradientFill (juce::ColourGradient (tint.withAlpha (0.35f), c.x, c.y, tint.withAlpha (0.0f), c.x + 30, c.y, true));
    g.fillEllipse (juce::Rectangle<float> (60, 60).withCentre (c));
    g.setGradientFill (juce::ColourGradient (tint.brighter (0.45f), c.x, c.y - 17, tint.darker (0.12f), c.x, c.y + 17, false));
    g.fillPath (Skin::lozenge (c, 17));
    g.setColour (Skin::night);
    g.setFont (Skin::font (15, Skin::bold));
    g.drawText (juce::String (b + 1), badge, juce::Justification::centred);
}

void EqEditor::header (juce::Rectangle<int>& bar)
{
    const auto right = [&] (const char* id, int wide, int gap) { set (id, bar.removeFromRight (wide)); bar.removeFromRight (gap); };
    right ("invert", 30, 10);
    right ("resolution", 96, 6);
    right ("mode", 124, 12);
}

bool EqEditor::arrange (juce::Rectangle<int> area)
{
    dock = area.removeFromBottom (164);
    strip = area.removeFromBottom (38).reduced (18, 5);
    graph.setBounds (area);
    auto row = strip;
    for (auto [b, wide] : { std::pair { &analyser, 84 }, std::pair { &sketch, 72 }, std::pair { &keys, 60 }, std::pair { &smart, 66 } }) { b->setBounds (row.removeFromLeft (wide)); row.removeFromLeft (6); }
    height.setBounds (row.removeFromRight (60));
    set ("lowmono", row.removeFromLeft (148));
    row.removeFromLeft (6);
    set ("rest", row.removeFromLeft (120));
    helper.setBounds (dock);
    auto d = dock.reduced (18, 16);
    auto end = d.removeFromRight (252);
    slim.setBounds (end.removeFromRight (Slim::wide).expanded (0, 6).translated (8, 0));
    end.removeFromRight (2);
    auto low = end.removeFromBottom (28);
    set ("auto", low.removeFromRight (72));
    low.removeFromRight (4);
    set ("panside", low.removeFromRight (40));
    low.removeFromRight (4);
    set ("character", low);
    end.removeFromBottom (2);
    const int third = end.getWidth() / 3;
    set ("scale", end.removeFromLeft (third));
    set ("output", end.removeFromLeft (third));
    set ("pan", end);
    dividers[1] = d.getRight() - 8;
    d.removeFromRight (22);
    hint.setBounds (d);

    {
        auto one = d.withSizeKeepingCentre (juce::jmin (d.getWidth(), 760), d.getHeight());
        auto words = one.removeFromLeft (230);
        set ("restkind", words.removeFromTop (38).withTrimmedBottom (6));
        words.removeFromTop (6);
        covers.setBounds (words);
        one.removeFromLeft (20);
        const int wide = one.getWidth() / 5;
        for (const char* id : others) set (id, one.removeFromLeft (wide).reduced (0, 6));
    }

    auto left = d.removeFromLeft (190);
    auto head = left.removeFromTop (38);
    earlier.setBounds (head.removeFromLeft (17).withSizeKeepingCentre (17, 30));
    badge = head.removeFromLeft (40);
    later.setBounds (head.removeFromLeft (17).withSizeKeepingCentre (17, 30));
    const auto small = [&] { auto r = head.removeFromRight (33).withSizeKeepingCentre (33, 30); head.removeFromRight (4); return r; };
    remove.setBounds (small());
    listen.setBounds (small());
    set ("*active", small());
    left.removeFromTop (8);
    set ("*shape", left.removeFromTop (32));
    left.removeFromTop (8);
    set ("*slope", left.removeFromLeft (100).withHeight (32));
    left.removeFromLeft (6);
    set ("*place", left.withHeight (32));
    d.removeFromLeft (14);
    auto flags = d.removeFromRight (90).withSizeKeepingCentre (90, 132);
    for (const char* id : { "*moving", "*spectral", "*sloped" }) { set (id, flags.removeFromTop (30)); flags.removeFromTop (4); }
    external.setBounds (flags.removeFromTop (30));
    d.removeFromRight (10);
    const int each = (d.getWidth() - 20) / 8;
    for (int i = 0; i < 8; ++i)
    {
        if (i == 3) { dividers[0] = d.getX() + 10; d.removeFromLeft (20); }
        if (i == 2) set ("*linked", { d.getX() - 11, d.getY() + 5, 22, 18 });
        set (dials[i], d.removeFromLeft (each).reduced (0, 6));
    }
    return true;
}
