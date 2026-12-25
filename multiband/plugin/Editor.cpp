#include "Editor.h"
#include "Numbers.h"

using namespace openwork;
using P = MultibandProcessor;

namespace
{
const std::array<P::Field, 5> inRow { P::low, P::high, P::level, P::sideLow, P::sideHigh };
}

// Transfer curve

juce::Point<float> Transfer::knee() const
{
    if (index < 0) return { -50, -50 };
    const auto b = processor.band (index);
    return { toX (b.threshold), juce::jlimit (6.0f, (float) getHeight() - 6, toY (b.threshold + b.level + multiband::change (b, b.threshold))) };
}

void Transfer::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    juce::Path frame;
    frame.addRoundedRectangle (area.reduced (0.5f), 8);
    g.setColour (Skin::night);
    g.fillPath (frame);
    {
        const juce::Graphics::ScopedSaveState keep (g);
        g.reduceClipRegion (frame);
        g.setColour (Skin::rim.withAlpha (0.45f));
        for (int db = -(int) multiband::deepest + 18; db < 0; db += 18)
        {
            g.fillRect (toX (db), 0.0f, 1.0f, area.getHeight());
            g.fillRect (0.0f, toY (db), area.getWidth(), 1.0f);
        }
        if (index >= 0)
        {
            const auto b = processor.band (index);
            const auto tint = Skin::glass (index);
            const float gaps[] { 3, 4 };
            g.setColour (Skin::muted.withAlpha (0.5f));
            g.drawLine (0, area.getHeight(), area.getWidth(), 0, 1);
            g.setColour (tint.withAlpha (0.5f));
            g.drawDashedLine ({ toX (b.threshold), 0, toX (b.threshold), area.getHeight() }, gaps, 2);
            const auto after = [&] (double db) { return db + b.level + multiband::change (b, db); };
            juce::Path curve;
            for (int db = -(int) multiband::deepest; db <= 0; ++db)
                if (db == -(int) multiband::deepest) curve.startNewSubPath (toX (db), toY (after (db)));
                else curve.lineTo (toX (db), toY (after (db)));
            g.setColour (Skin::ivory);
            g.strokePath (curve, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved));
            if (const float loud = processor.loud[(size_t) index]; loud > -60 && b.active())
            {
                g.setColour (Skin::glass (6));
                g.fillEllipse (juce::Rectangle<float> (9, 9).withCentre ({ toX (loud), toY (loud + b.level + processor.moved[(size_t) index]) }));
            }
            const auto grip = Skin::lozenge (knee(), 9);
            g.setColour (tint);
            g.fillPath (grip);
            g.setColour (Skin::ivory);
            g.strokePath (grip, juce::PathStrokeType (1.6f));
        }
    }
    g.setColour (Skin::rim);
    g.strokePath (frame, juce::PathStrokeType (1));
}

void Transfer::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (index < 0 ? juce::MouseCursor::NormalCursor : knee().getDistanceFrom (e.position) < 15 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::UpDownResizeCursor);
}

void Transfer::mouseDown (const juce::MouseEvent& e)
{
    if (index < 0) return;
    held = knee().getDistanceFrom (e.position) < 15 ? 1 : 2;
    auto& p = processor.parameter (index, held == 1 ? P::threshold : P::ratio);
    from = p.getValue();
    processor.undo.beginNewTransaction();
    p.beginChangeGesture();
}

void Transfer::mouseDrag (const juce::MouseEvent& e)
{
    if (held == 0 || index < 0) return;
    const auto moved = e.getOffsetFromDragStart().toFloat() * (e.mods.isShiftDown() ? 0.2f : 1.0f);
    processor.parameter (index, held == 1 ? P::threshold : P::ratio).setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, from + (held == 1 ? moved.x / (float) getWidth() : moved.y / 260)));
}

void Transfer::mouseUp (const juce::MouseEvent&)
{
    if (held != 0 && index >= 0) processor.parameter (index, held == 1 ? P::threshold : P::ratio).endChangeGesture();
    held = 0;
}

void Ring::paint (juce::Graphics& g)
{
    constexpr float deep = (float) multiband::deepest;
    if (level <= 0.5f - deep) return;
    const float from = -0.75f * juce::MathConstants<float>::pi, sweep = 1.5f * juce::MathConstants<float>::pi;
    const auto c = getLocalBounds().toFloat().getCentre().translated (0, 2);
    const float u = (float) juce::jmin (getWidth(), getHeight()) / 100;
    juce::Path p;
    p.addCentredArc (c.x, c.y, 37.5f * u, 37.5f * u, 0, from, from + sweep * juce::jlimit (0.0f, 1.0f, level / deep + 1), true);
    g.setColour (Skin::glass (6));
    g.strokePath (p, juce::PathStrokeType (2.4f * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// Editor

MultibandEditor::MultibandEditor (MultibandProcessor& p)
    : Frame (p, "Compress or expand up to six bands, only where the sound needs it", { "Bands" },
             { { "*threshold", "Threshold", "Where the band starts to react. The blue ring shows the sound", 0, 0 },
               { "*range", "Range", "The most the band may move, down below zero, up above zero", 0, 0 }, { "*ratio", "Ratio", "How strongly the band moves once past the threshold", 0, 0 }, { "*knee", "Knee", "How gradually it starts around the threshold", 0, 0 },
               { "*attack", "Attack", "About the time to get 90 % of the way when the sound gets louder", 0, 0 }, { "*release", "Release", "About the time to recover 90 % when the sound gets quieter", 0, 0 }, { "*look", "Lookahead", "React before the sound arrives. Adds up to 20 ms of delay, only as much as needed: 1, 5 or 20 ms", 0, 0 }, { "*link", "Link", "At 100 % left and right, or mid and sides, move together", 0, 0 }, { "*only", "Only that", "How far the rest is left alone. At 0 % middle and sides turn down together", 0, 0 }, { "*balance", "Balance", "Turns down one side of the band: left or right, or the middle or the sides when they are handled apart", 0, 0 },
               { "*external", "External", "Listen to the sidechain input instead of this track", 6, 0 }, { "*ranged", "Free range", "Listen to a range of its own, set above, instead of the band itself", 6, 0 }, { "*hear", "Listen", "Hear what the band listens to", 6, 0 }, { "*place", "Works on", "The whole stereo sound, only what both sides share, or only what differs. Mid and sides handles both, each with its own movement when the link is low", 6, 0 },
               { "*solo", "Solo", "Hear only this band", 0, 0 }, { "*mute", "Mute", "Take this band out of the sound", 2, 0 }, { "*on", "On", "Switch the band on or off. Off, it leaves the sound untouched", 4, 0 },
               { "input", "Input", "Level coming in, before the bands", 7, 0 }, { "mix", "Mix", "Scales everything the bands do, from nothing to double", 7, 0 }, { "output", "Output", "Level of everything", 7, 0 },
               { "inputbalance", "In L R", "Turns down the left or right side on the way in", 7, 0 }, { "inputsides", "In M S", "Turns down the middle or the sides on the way in. Left: less of the sides. Right: less of the middle", 7, 0 },
               { "outputbalance", "Out L R", "Turns down the left or right side on the way out", 7, 0 }, { "outputsides", "Out M S", "Turns down the middle or the sides on the way out. Left: less of the sides. Right: less of the middle", 7, 0 }, { "phase", "Phase", "Dynamic: no delay, and the phase turns only where a band is at work. Minimum: no delay, touching bands add up exactly. Linear: no phase change, adds 59 ms", 7, 0 }, { "ahead", "Lookahead", "Switches the lookahead of every band on or off, to work without delay", 7, 0 } }, true, false),
      graph (p), transfer (p), suggest (p, skin), processor (p), values { Value (p), Value (p), Value (p), Value (p), Value (p) }
{
    bind (P::prefix (0));
    add (graph);
    addAndMakeVisible (suggest.door);
    addChildComponent (suggest);
    suggest.changed = [this] { follow(); };
    levels.setVisible (false);
    for (auto* page : pages) page->setVisible (false);
    slim.setTitle ("Output level");
    for (const char* id : { "input", "mix", "output" }) static_cast<juce::Slider&> (control (id)).setColour (juce::Slider::rotarySliderFillColourId, Skin::ivory);
    graph.changed = [this] { follow(); };
    split.onClick = [this] { graph.split (graph.chosen()); };
    split.setTooltip ("Cut this band in two at its middle");
    remove.onClick = [this] { graph.removeGroup(); };
    lowSlope.onClick = [this] { graph.slopes (lowSlope, P::lowSlope); };
    lowSlope.setTooltip ("How steeply the band ends at its lower edge, in dB per octave");
    highSlope.onClick = [this] { graph.slopes (highSlope, P::highSlope); };
    highSlope.setTooltip ("How steeply the band ends at its upper edge, in dB per octave");
    for (auto* t : { &compress, &expand })
    {
        t->setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
        t->onClick = [this, v = t == &expand] { if (graph.chosen() < 0) return; graph.apply (P::mode, v ? 1.0f : 0.0f); follow(); };
    }
    compress.setTooltip ("Even out the sound. With a range below zero, loud sound goes down. Above zero, quiet sound comes up");
    expand.setTooltip ("Widen the difference. With a range below zero, quiet sound goes down. Above zero, loud sound comes up");
    const char* words[] { "", "From", "To", "Level", "Hears", "to", "Slopes" };
    for (size_t i = 0; i < names.size(); ++i)
    {
        names[i].setText (words[i], juce::dontSendNotification);
        names[i].setFont (Skin::font (13.5f));
        names[i].setColour (juce::Label::textColourId, Skin::muted);
        names[i].setMinimumHorizontalScale (1);
        addAndMakeVisible (names[i]);
    }
    hint.setFont (Skin::font (15));
    hint.setColour (juce::Label::textColourId, Skin::muted);
    hint.setJustificationType (juce::Justification::centred);
    addChildComponent (hint);
    for (auto& v : values) addAndMakeVisible (v);
    for (auto* c : std::initializer_list<juce::Component*> { &transfer, &slim, &split, &remove, &compress, &expand, &lean, &lowSlope, &highSlope, &ring }) addAndMakeVisible (*c);
    lean.setTooltip ("Balance of left and right, and of middle and sides, going in and coming out");
    lean.onClick = [this] { base.show ("lean", 1 - base.view ("lean", 0)); follow(); };
    for (const char* id : { "*solo", "*mute", "*on", "*hear" })
    {
        auto& b = static_cast<juce::Button&> (control (id));
        b.setTriggeredOnMouseDown (true);
        b.addMouseListener (&brief, false);
        b.setTooltip (b.getTooltip() + ". Hold it to do so only for a moment");
    }
    trade ("input", "output");
    begin (1260, 740, 1260, 600);
    ring.toFront (false);
    follow();
}

void MultibandEditor::Brief::mouseUp (const juce::MouseEvent& e)
{
    if ((e.eventTime - e.mouseDownTime).inMilliseconds() < 400) return;
    if (auto* b = dynamic_cast<juce::Button*> (e.eventComponent)) b->setToggleState (! b->getToggleState(), juce::sendNotificationSync);
}

void MultibandEditor::header (juce::Rectangle<int>& bar)
{
    suggest.door.setBounds (bar.removeFromRight (76));
    bar.removeFromRight (12);
}

bool MultibandEditor::arrange (juce::Rectangle<int> area)
{
    dock = area.removeFromBottom (202);
    strip = area.removeFromBottom (46);
    graph.setBounds (area);
    suggest.setBounds (area);
    auto row = strip.reduced (18, 8);
    const auto left = [&] (juce::Component& c, int wide, int gap) { c.setBounds (row.removeFromLeft (wide)); row.removeFromLeft (gap); };
    left (names[0], 58, 6);
    left (names[1], 42, 0);
    left (values[0], 76, 4);
    left (names[2], 26, 0);
    left (values[1], 76, 4);
    left (names[6], 52, 2);
    left (lowSlope, 46, 4);
    left (highSlope, 46, 12);
    left (names[3], 44, 0);
    left (values[2], 68, 6);
    left (names[4], 48, 0);
    left (values[3], 74, 0);
    left (names[5], 24, 0);
    left (values[4], 74, 0);
    const auto right = [&] (juce::Component& c, int wide, int gap) { c.setBounds (row.removeFromRight (wide)); row.removeFromRight (gap); };
    right (remove, 108, 6);
    right (split, 92, 12);
    const auto place = [&] (const char* id, int wide) { set (id, row.removeFromRight (wide)); row.removeFromRight (6); };
    place ("*on", 42);
    place ("*mute", 58);
    place ("*solo", 54);

    const int top = dock.getY() + 14;
    const float room = (float) (getWidth() - 1260);
    const auto spread = [room] (int at, float share) { return at + juce::roundToInt (room * share); };
    dividers.clear();
    hint.setBounds (dock.withTrimmedRight (240));
    transfer.setBounds (18, top + 4, 168, 168);
    set ("*threshold", { spread (200, 0.1f), top - 4, 136, 178 });
    const auto dial = skin.getSliderLayout (static_cast<juce::Slider&> (control ("*threshold"))).sliderBounds;
    ring.setBounds (dial + control ("*threshold").getPosition());
    dividers.push_back (spread (346, 0.2f));
    const int move = spread (352, 0.25f), time = spread (610, 0.45f), out = spread (988, 0.85f);
    const auto knob = [&] (const char* id, int at) { set (id, { at, top, 78, 116 }); };
    int k = 0;
    for (const char* id : { "*range", "*ratio", "*knee" }) knob (id, move + 82 * k++);
    compress.setBounds (move + 26, top + 134, 98, 32);
    expand.setBounds (move + 130, top + 134, 92, 32);
    dividers.push_back (spread (602, 0.35f));
    k = 0;
    for (const char* id : { "*attack", "*release", "*look", "*link", "*balance" }) knob (id, time + 73 * k++);
    set ("*only", { time + 73 * 3, top, 78, 116 });
    set ("*external", { time, top + 134, 80, 32 });
    set ("*ranged", { time + 86, top + 134, 92, 32 });
    set ("*hear", { time + 184, top + 134, 66, 32 });
    set ("*place", { time + 256, top + 134, 112, 32 });
    dividers.push_back (spread (982, 0.75f));
    knob ("input", out);
    knob ("mix", out + 73);
    knob ("output", out + 146);
    k = 0;
    for (const char* id : { "inputbalance", "inputsides", "outputbalance", "outputsides" }) set (id, { out - 4 + 56 * k++, top + 6, 60, 104 });
    set ("phase", { out - 6, top + 134, 86, 32 });
    set ("ahead", { out + 84, top + 134, 72, 32 });
    lean.setBounds (out + 160, top + 134, 62, 32);
    slim.setBounds (getWidth() - 12 - Slim::wide, top - 6, Slim::wide, 176);
    return true;
}

void MultibandEditor::follow()
{
    if (following) return;
    const juce::ScopedValueSetter<bool> once (following, true);
    graph.follow();
    graph.setVisible (! suggest.open());
    const int i = graph.chosen();
    const bool any = i >= 0;
    transfer.show (i);
    const bool leaning = base.view ("lean", 0) != 0, stereo = base.getMainBusNumOutputChannels() > 1;
    lean.setToggleState (leaning, juce::dontSendNotification);
    lean.setEnabled (stereo);
    for (const char* id : { "input", "mix", "output" }) show (id, ! leaning || ! stereo);
    for (const char* id : { "inputbalance", "inputsides", "outputbalance", "outputsides" }) show (id, leaning && stereo);
    if (any && i != shown)
    {
        shown = i;
        bind (P::prefix (i));
        for (const char* id : { "*threshold", "*range", "*ratio", "*knee", "*attack", "*release", "*look", "*link", "*only", "*balance" })
        {
            auto& s = static_cast<juce::Slider&> (control (id));
            s.setColour (juce::Slider::rotarySliderFillColourId, Skin::glass (i));
            s.repaint();
        }
    }
    for (const char* id : { "*threshold", "*range", "*ratio", "*knee", "*attack", "*release", "*look", "*link", "*only", "*balance", "*external", "*ranged", "*hear", "*place", "*solo", "*mute", "*on" }) show (id, any);
    const bool own = any && processor.is (i, P::ranged);
    for (size_t n = 0; n < names.size(); ++n) names[n].setVisible (any && (own || (n != 4 && n != 5)));
    for (size_t n = 0; n < values.size(); ++n) values[n].setVisible (any && (own || n < 3));
    for (auto* c : std::initializer_list<juce::Component*> { &split, &remove, &compress, &expand, &lowSlope, &highSlope, &transfer, &ring }) c->setVisible (any);
    hint.setVisible (! any);
    bool some = false;
    for (int n = 0; n < P::bands; ++n) some = some || processor.is (n, P::used);
    hint.setText (some ? "Click a band to change it. Drag across several, or Ctrl-click, to change them together." : "Click the graph to add a band, or pick a preset to start from.", juce::dontSendNotification);
    if (! any) return;
    const bool single = (int) processor.value (i, P::place) % 3 != 0;
    show ("*only", single);
    show ("*link", ! single);
    enable ("*link", ! alone());
    enable ("*balance", (int) processor.value (i, P::place) % 3 == 0);
    split.setEnabled (graph.room());
    remove.setButtonText (graph.picked() > 1 ? "Remove bands" : "Remove band");
    compress.setToggleState (! processor.is (i, P::mode), juce::dontSendNotification);
    expand.setToggleState (processor.is (i, P::mode), juce::dontSendNotification);
    lowSlope.setButtonText (processor.parameter (i, P::lowSlope).getCurrentValueAsText().upToFirstOccurrenceOf (" ", false, false));
    highSlope.setButtonText (processor.parameter (i, P::highSlope).getCurrentValueAsText().upToFirstOccurrenceOf (" ", false, false));
    lowSlope.setEnabled (! processor.band (i).fromBottom());
    highSlope.setEnabled (! processor.band (i).toTop());
    enable ("*look", base.on ("ahead"));
    names[0].setText (graph.picked() > 1 ? juce::String (graph.picked()) + " bands" : "Band " + juce::String (i + 1), juce::dontSendNotification);
    names[0].setColour (juce::Label::textColourId, Skin::glass (i));
    const auto b = processor.band (i);
    for (size_t n = 0; n < values.size(); ++n)
    {
        values[n].bind (P::id (i, inRow[n]));
        const bool lowest = n == 0 && b.fromBottom(), highest = n == 1 && b.toTop();
        if (! values[n].isBeingEdited()) values[n].setText (lowest ? "Lowest" : highest ? "Highest" : processor.parameter (i, inRow[n]).getCurrentValueAsText(), juce::dontSendNotification);
    }
}

void MultibandEditor::moved (double passed)
{
    suggest.advance();
    slim.feed (base, passed);
    if (graph.chosen() < 0) return;
    ring.feed (processor.loud[(size_t) graph.chosen()]);
    transfer.repaint();
}

void MultibandEditor::paint (juce::Graphics& g)
{
    Frame::paint (g);
    g.setColour (Skin::night);
    g.fillRect (strip);
    g.setColour (Skin::rim.withAlpha (0.8f));
    if (hint.isVisible()) return;
    for (int x : dividers) g.fillRect (x, dock.getY() + 20, 1, dock.getHeight() - 40);
}
