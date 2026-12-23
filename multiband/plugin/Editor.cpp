#include "Editor.h"
#include "Numbers.h"

using namespace openwork;
using P = MultibandProcessor;

// Presets

namespace
{
struct Start { int band; float low, high; std::vector<std::pair<P::Field, float>> more; };

Preset preset (const char* name, std::vector<Start> starts, std::vector<std::pair<juce::String, float>> rest = {})
{
    Preset p { name, std::move (rest) };
    for (const auto& s : starts)
    {
        const auto put = [&] (P::Field f, float v) { p.values.push_back ({ P::id (s.band, f), v }); };
        put (P::used, 1);
        put (P::low, s.low);
        put (P::high, s.high);
        if (std::none_of (s.more.begin(), s.more.end(), [] (const auto& m) { return m.first == P::ranged; }))
        {
            put (P::sideLow, s.low);
            put (P::sideHigh, s.high);
        }
        for (const auto& [f, v] : s.more) put (f, v);
    }
    return p;
}

std::vector<Preset> factory()
{
    using F = P;
    return {
        { "Default", {} },
        preset ("Gentle glue, three bands", { { 0, 20, 150, { { F::threshold, -24 }, { F::ratio, 2 }, { F::range, -4 }, { F::attack, 40 }, { F::release, 200 } } }, { 1, 150, 4000, { { F::threshold, -26 }, { F::ratio, 1.6f }, { F::range, -3 }, { F::attack, 25 }, { F::release, 160 } } }, { 2, 4000, 20000, { { F::threshold, -34 }, { F::ratio, 1.6f }, { F::range, -3 }, { F::attack, 10 }, { F::release, 100 } } } }),
        preset ("Master, four bands, linear", { { 0, 20, 100, { { F::threshold, -22 }, { F::ratio, 2 }, { F::range, -3 }, { F::attack, 60 }, { F::release, 300 } } }, { 1, 100, 600, { { F::threshold, -26 }, { F::ratio, 1.5f }, { F::range, -2.5f }, { F::attack, 40 }, { F::release, 220 } } }, { 2, 600, 5000, { { F::threshold, -28 }, { F::ratio, 1.5f }, { F::range, -2.5f }, { F::attack, 25 }, { F::release, 160 } } }, { 3, 5000, 20000, { { F::threshold, -36 }, { F::ratio, 1.5f }, { F::range, -2.5f }, { F::attack, 12 }, { F::release, 110 } } } }, { { "phase", 2 } }),
        preset ("Steady bass", { { 0, 20, 220, { { F::threshold, -26 }, { F::ratio, 4 }, { F::range, -9 }, { F::attack, 20 }, { F::release, 180 } } } }),
        preset ("Tame a boomy room", { { 0, 80, 280, { { F::threshold, -28 }, { F::ratio, 4 }, { F::range, -8 }, { F::attack, 12 }, { F::release, 220 } } } }),
        preset ("Voice, less mud and harshness", { { 0, 160, 420, { { F::threshold, -28 }, { F::ratio, 3 }, { F::range, -5 }, { F::attack, 15 }, { F::release, 160 } } }, { 1, 2200, 5200, { { F::threshold, -34 }, { F::ratio, 3 }, { F::range, -5 }, { F::attack, 4 }, { F::release, 90 } } } }),
        preset ("Voice, close microphone", { { 0, 20, 260, { { F::threshold, -28 }, { F::ratio, 5 }, { F::range, -10 }, { F::attack, 15 }, { F::release, 200 } } } }),
        preset ("Soften harsh cymbals", { { 0, 3500, 9000, { { F::threshold, -36 }, { F::ratio, 4 }, { F::range, -7 }, { F::attack, 2 }, { F::release, 80 } } } }),
        preset ("Strings, less bite", { { 0, 1800, 4500, { { F::threshold, -34 }, { F::ratio, 2.5f }, { F::range, -5 }, { F::attack, 20 }, { F::release, 180 } } } }),
        preset ("More snap on drums", { { 0, 1500, 9000, { { F::mode, 1 }, { F::threshold, -30 }, { F::ratio, 1.45f }, { F::range, 5 }, { F::attack, 0.5f }, { F::release, 60 } } } }),
        preset ("More kick, only on hits", { { 0, 35, 120, { { F::mode, 1 }, { F::threshold, -20 }, { F::ratio, 1.5f }, { F::range, 5 }, { F::attack, 2 }, { F::release, 90 } } } }),
        preset ("Lift quiet air", { { 0, 7000, 20000, { { F::threshold, -44 }, { F::ratio, 2 }, { F::range, 5 }, { F::attack, 10 }, { F::release, 250 } } } }),
        preset ("Quieter hum between notes", { { 0, 20, 180, { { F::mode, 1 }, { F::threshold, -42 }, { F::ratio, 2 }, { F::range, -14 }, { F::attack, 5 }, { F::release, 250 } } } }),
        preset ("Make room for a voice (sidechain)", { { 0, 900, 4500, { { F::external, 1 }, { F::threshold, -36 }, { F::ratio, 3 }, { F::range, -5 }, { F::attack, 15 }, { F::release, 250 } } } }),
        preset ("Bass makes way for the kick (sidechain)", { { 0, 20, 160, { { F::external, 1 }, { F::threshold, -30 }, { F::ratio, 6 }, { F::range, -9 }, { F::attack, 2 }, { F::release, 110 } } } }) };
}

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
        for (int db = -48; db < 0; db += 12)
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
            for (int db = -60; db <= 0; ++db)
                if (db == -60) curve.startNewSubPath (toX (db), toY (after (db)));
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
    if (level <= -59.5f) return;
    const float from = -0.75f * juce::MathConstants<float>::pi, sweep = 1.5f * juce::MathConstants<float>::pi;
    const auto c = getLocalBounds().toFloat().getCentre().translated (0, 2);
    const float u = (float) juce::jmin (getWidth(), getHeight()) / 100;
    juce::Path p;
    p.addCentredArc (c.x, c.y, 37.5f * u, 37.5f * u, 0, from, from + sweep * juce::jlimit (0.0f, 1.0f, (level + 60) / 60), true);
    g.setColour (Skin::glass (6));
    g.strokePath (p, juce::PathStrokeType (2.4f * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// Editor

MultibandEditor::MultibandEditor (MultibandProcessor& p)
    : Frame (p, "Compress or expand up to six bands, only where the sound needs it", factory(), { "Bands" },
             { { "*threshold", "Threshold", "Where the band starts to react. The blue ring shows the sound", 0, 0 },
               { "*range", "Range", "The most the band may move, down below zero, up above zero", 0, 0 }, { "*ratio", "Ratio", "How strongly the band moves once past the threshold", 0, 0 }, { "*knee", "Knee", "How gradually it starts around the threshold", 0, 0 },
               { "*attack", "Attack", "About the time to get 90 % of the way when the sound gets louder", 0, 0 }, { "*release", "Release", "About the time to recover 90 % when the sound gets quieter", 0, 0 }, { "*look", "Lookahead", "React before the sound arrives. Adds up to 20 ms of delay, only as much as needed: 1, 5 or 20 ms", 0, 0 }, { "*link", "Link", "At 100 % left and right move together", 0, 0 },
               { "*external", "External", "Listen to the sidechain input instead of this track", 6, 0 }, { "*ranged", "Free range", "Listen to a range of its own, set above, instead of the band itself", 6, 0 }, { "*hear", "Listen", "Hear what the band listens to", 6, 0 }, { "*place", "Works on", "The whole stereo sound, only what both sides share, or only what differs", 6, 0 },
               { "*solo", "Solo", "Hear only this band", 0, 0 }, { "*mute", "Mute", "Take this band out of the sound", 2, 0 }, { "*on", "On", "Switch the band on or off. Off, it leaves the sound untouched", 4, 0 },
               { "mix", "Mix", "Scales everything the bands do, from nothing to double", 7, 0 }, { "output", "Output", "Level of everything", 7, 0 }, { "phase", "Phase", "Dynamic: no delay, and the phase turns only where a band is at work. Minimum: no delay, touching bands add up exactly. Linear: no phase change, adds 59 ms", 7, 0 } }, true, false),
      graph (p), transfer (p), processor (p), values { Value (p), Value (p), Value (p), Value (p), Value (p) }
{
    bind (P::prefix (0));
    add (graph);
    levels.setVisible (false);
    for (auto* page : pages) page->setVisible (false);
    slim.setTitle ("Output level");
    for (const char* id : { "mix", "output" }) static_cast<juce::Slider&> (control (id)).setColour (juce::Slider::rotarySliderFillColourId, Skin::ivory);
    graph.changed = [this] { follow(); };
    split.onClick = [this] { graph.split (graph.chosen()); };
    split.setTooltip ("Cut this band in two at its middle");
    remove.onClick = [this] { graph.remove (graph.chosen()); };
    slope.onClick = [this] { graph.slopes (slope); };
    slope.setTooltip ("How steeply the band ends at both sides");
    for (auto* t : { &compress, &expand })
    {
        t->setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
        t->onClick = [this, v = t == &expand] { if (graph.chosen() < 0) return; base.undo.beginNewTransaction(); processor.put (graph.chosen(), P::mode, v ? 1 : 0); follow(); };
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
    hint.setText ("Double-click the graph to add a band, or pick a preset to start from.", juce::dontSendNotification);
    hint.setFont (Skin::font (15));
    hint.setColour (juce::Label::textColourId, Skin::muted);
    hint.setJustificationType (juce::Justification::centred);
    addChildComponent (hint);
    for (auto& v : values) addAndMakeVisible (v);
    for (auto* c : std::initializer_list<juce::Component*> { &transfer, &slim, &split, &remove, &compress, &expand, &slope, &ring }) addAndMakeVisible (*c);
    begin (1260, 740, 1200, 600);
    ring.toFront (false);
    follow();
}

bool MultibandEditor::arrange (juce::Rectangle<int> area)
{
    dock = area.removeFromBottom (202);
    strip = area.removeFromBottom (46);
    graph.setBounds (area);
    auto row = strip.reduced (18, 8);
    const auto left = [&] (juce::Component& c, int wide, int gap) { c.setBounds (row.removeFromLeft (wide)); row.removeFromLeft (gap); };
    left (names[0], 58, 6);
    left (names[1], 42, 0);
    left (values[0], 76, 4);
    left (names[2], 26, 0);
    left (values[1], 76, 4);
    left (names[6], 52, 2);
    left (slope, 92, 12);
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
    const float room = (float) (getWidth() - 1200);
    const auto spread = [room] (int at, float share) { return at + juce::roundToInt (room * share); };
    dividers.clear();
    hint.setBounds (dock.withTrimmedRight (240));
    transfer.setBounds (18, top + 4, 168, 168);
    set ("*threshold", { spread (200, 0.1f), top - 4, 136, 178 });
    const auto dial = skin.getSliderLayout (static_cast<juce::Slider&> (control ("*threshold"))).sliderBounds;
    ring.setBounds (dial + control ("*threshold").getPosition());
    dividers.push_back (spread (346, 0.2f));
    const int move = spread (352, 0.25f), time = spread (614, 0.45f), out = spread (984, 0.85f);
    const auto knob = [&] (const char* id, int at) { set (id, { at, top, 84, 116 }); };
    int k = 0;
    for (const char* id : { "*range", "*ratio", "*knee" }) knob (id, move + 84 * k++);
    compress.setBounds (move + 26, top + 134, 98, 32);
    expand.setBounds (move + 130, top + 134, 92, 32);
    dividers.push_back (spread (608, 0.35f));
    k = 0;
    for (const char* id : { "*attack", "*release", "*look", "*link" }) knob (id, time + 88 * k++);
    set ("*external", { time, top + 134, 80, 32 });
    set ("*ranged", { time + 86, top + 134, 92, 32 });
    set ("*hear", { time + 184, top + 134, 66, 32 });
    set ("*place", { time + 256, top + 134, 102, 32 });
    dividers.push_back (spread (978, 0.75f));
    knob ("mix", out);
    knob ("output", out + 84);
    set ("phase", { out + 8, top + 134, 154, 32 });
    slim.setBounds (getWidth() - 36, top + 6, 17, 160);
    return true;
}

void MultibandEditor::follow()
{
    if (following) return;
    const juce::ScopedValueSetter<bool> once (following, true);
    graph.follow();
    const int i = graph.chosen();
    const bool any = i >= 0;
    transfer.show (i);
    if (any && i != shown)
    {
        shown = i;
        bind (P::prefix (i));
        for (const char* id : { "*threshold", "*range", "*ratio", "*knee", "*attack", "*release", "*look", "*link" })
        {
            auto& s = static_cast<juce::Slider&> (control (id));
            s.setColour (juce::Slider::rotarySliderFillColourId, Skin::glass (i));
            s.repaint();
        }
    }
    for (const char* id : { "*threshold", "*range", "*ratio", "*knee", "*attack", "*release", "*look", "*link", "*external", "*ranged", "*hear", "*place", "*solo", "*mute", "*on" }) show (id, any);
    const bool own = any && processor.is (i, P::ranged);
    for (size_t n = 0; n < names.size(); ++n) names[n].setVisible (any && (own || (n != 4 && n != 5)));
    for (size_t n = 0; n < values.size(); ++n) values[n].setVisible (any && (own || n < 3));
    for (auto* c : std::initializer_list<juce::Component*> { &split, &remove, &compress, &expand, &slope, &transfer, &ring }) c->setVisible (any);
    hint.setVisible (! any);
    if (! any) return;
    split.setEnabled (graph.room());
    compress.setToggleState (! processor.is (i, P::mode), juce::dontSendNotification);
    expand.setToggleState (processor.is (i, P::mode), juce::dontSendNotification);
    slope.setButtonText (processor.parameter (i, P::slope).getCurrentValueAsText());
    names[0].setText ("Band " + juce::String (i + 1), juce::dontSendNotification);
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
    for (int x : dividers) g.fillRect (x, dock.getY() + 20, 1, dock.getHeight() - 40);
}
