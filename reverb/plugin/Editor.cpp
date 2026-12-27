#include "Editor.h"
#include "Numbers.h"
#include <juce_audio_formats/juce_audio_formats.h>

using namespace openwork;

ReverbEditor::ReverbEditor (ReverbProcessor& p)
    : Frame (p, "A dense, smooth reverb whose decay you can draw", { "Reverb", "More" },
             { { "decay", "Decay", "How long the reverb lasts. The curve in the graph shows it for every frequency", 0, 0 },
               { "rate", "Decay rate", "Makes the reverb longer or shorter than Decay, without changing how it builds up", 0, 1 },
               { "distance", "Distance", "Close: more of the first reflections. Far: the sound builds up slowly and sits further back", 2, 0 }, { "build", "Build-up", "Left: the reverb is there at once. Right: it swells slowly. Its length stays the same", 2, 0 }, { "predelay", "Predelay", "Time before the reverb starts", 2, 0 }, { "sync", "Sync to tempo", "Set the predelay as a note length at the tempo of the song", 2, 0 }, { "beat", "Predelay note", "Predelay as a note length. D is dotted, T is a triplet", 2, 0 }, { "beatscale", "Note length", "Makes the note shorter or longer: 150 % is dotted, 67 % a triplet", 2, 0 },
               { "brightness", "Brightness", "Brighter and longer at the top, or darker", 1, 0 }, { "body", "Body", "Up: quiet parts of the reverb are lifted and warmed. Down: they fall away", 5, 0 }, { "movement", "Movement", "Slow changes inside the reverb that keep the tail alive. At zero it stands still", 4, 0 }, { "width", "Width", "0 % is mono. At 100 % each side only answers its own side", 6, 0 },
               { "freeze", "Freeze", "Hold the tail for as long as this is on. New sound is kept out. Keep the mouse down to hold it only for that time", 6, 0 },
               { "ducking", "Ducking", "Turns the reverb down while the sound plays, so it opens up in the gaps", 3, 0 }, { "focus", "Focus", "Where Ducking works. At 0 % it turns the whole reverb down, at 100 % only the frequencies of the original sound", 3, 1 }, { "gate", "Auto gate", "Cuts the reverb off a set time after the sound stops", 3, 0 }, { "mix", "Mix", "Balance of the original sound and the reverb", 7, 0 },
               { "hold", "Gate time", "How long the reverb rings after the sound stops, before the gate cuts it off", 3, 1 }, { "gatesync", "Gate to tempo", "Set the gate time as a note length at the tempo of the song", 3, 1 }, { "gatebeat", "Gate note", "Gate time as a note length. D is dotted, T is a triplet", 3, 1 },
               { "centre", "Mono below", "Below this the reverb is the same on both sides, for a firm bass", 6, 1 }, { "input", "Input", "Level going into the reverb. The original sound stays as it is", 1, 1 }, { "inputbalance", "Balance", "Which side feeds the reverb", 1, 1 },
               { "level", "Reverb level", "Level of the reverb only", 1, 1 }, { "output", "Output", "Level of everything", 1, 1 }, { "outputbalance", "Balance", "Left or right side of the output quieter", 1, 1 } }, false, false),
      curves (p), suggest (p, skin), acoustics (p, skin), hall (p), processor (p), hertz (p), amount (p), q (p)
{
    add (curves);
    using P = ReverbProcessor;
    speakers()->offer ({ [this] { return curves.chosen() < 0 ? juce::String ("In view") : (curves.graph() == 0 ? "Decay point " : "Tone point ") + juce::String (curves.chosen() + 1) + " works on"; },
                         [this] { return curves.chosen() >= 0; },
                         [this] { return curves.chosen() < 0 ? processor.view ("focus", 0) : processor.group (curves.graph(), curves.chosen()); },
                         [this] { return curves.chosen() < 0 || curves.graph() == 0 ? 0 : (int) processor.value (1, curves.chosen(), P::place); },
                         [this] { return curves.graph() == 1; },
                         [this] (int g) { if (curves.chosen() < 0) processor.show ("focus", g); else curves.putAll (P::reach, (float) g); },
                         [this] (int part) { curves.putAll (P::place, (float) part); },
                         [this] (int by)
                         {
                             int i = curves.chosen();
                             for (int k = 0; k < P::bands; ++k)
                             {
                                 i = (i + by + P::bands) % P::bands;
                                 if (processor.value (curves.graph(), i, P::on) > 0.5f) return curves.choose (i);
                             }
                         },
                         "Click a speaker or a group. The graph shows the speakers chosen here. A point rests when the layout does not have its speakers, and keeps the choice for later." });
    speakers()->add ({ &hall, "Room", "Points", [this] (int pair) { return hall.mark (pair); }, [this] (Speakers::Row r) { return hall.row() == r; }, [this] (Speakers::Row r) { hall.choose (r); } });
    levels.setVisible (false);
    slim.setTitle ("Output level");
    for (auto* page : pages) page->setVisible (false);
    static_cast<juce::Slider&> (control ("mix")).setColour (juce::Slider::rotarySliderFillColourId, Skin::ivory);
    decay.setColour (juce::TextButton::buttonOnColourId, Skin::glass (0));
    tone.setColour (juce::TextButton::buttonOnColourId, Skin::glass (1));
    for (auto* t : { &tail, &keys, &clean, &vintage, &plate, &levelPage, &lock }) t->setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
    decay.setTooltip ("Draw how long the reverb lasts at each frequency");
    tone.setTooltip ("Draw the tone of the reverb. The loudness is kept the same");
    keys.setTooltip ("Shows piano keys, and points snap to notes while you drag. Hold Shift to move freely. Right-click the keys for tuning");
    keys.onClick = [this] { base.show ("keys", 1 - base.view ("keys", 0)); follow(); };
    tail.setTooltip ("What the graph shows behind the curves");
    levelPage.setTooltip ("Decay rate, focus of the ducking, gate time, bass and levels");
    lock.setTooltip ("Keep Mix as it is when another preset is loaded");
    decay.onClick = [this] { base.show ("graph", 0); follow(); };
    tone.onClick = [this] { base.show ("graph", 1); follow(); };
    tail.onClick = [this] 
    {
        juce::PopupMenu m;
        m.setLookAndFeel (&skin);
        for (const auto& [v, name] : { std::pair { 1, "The reverb as it fades" }, std::pair { 2, "The reverb and the output" }, std::pair { 3, "Before and after" }, std::pair { 0, "Nothing" } })
            m.addItem (name, true, base.view ("tail", 1) == v, [this, v = v] { base.show ("tail", v); follow(); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (tail));
    };
    remove.onClick = [this] { curves.removeGroup(); };
    curves.changed = [this] { follow(); };
    curves.asked = [this] { askToMatch(); };
    fit.setTooltip ("Pick the recording of a room, a hall or a device (an impulse response), and get settings that sound like it. You can also drop the file on the window");
    fit.onClick = [this] { askToMatch(); };
    curves.typed = [this] { hertz.showEditor(); };
    hertz.next = [this] (bool back) { (back || ! amount.isVisible() ? q : amount).showEditor(); };
    amount.next = [this] (bool back) { (back ? hertz : q).showEditor(); };
    q.next = [this] (bool back) { (back && amount.isVisible() ? amount : hertz).showEditor(); };
    static_cast<juce::Button&> (control ("freeze")).setTriggeredOnMouseDown (true);
    control ("freeze").addMouseListener (&holder, false);
    shape.onClick = [this] { curves.options (ReverbProcessor::shape, shape); };
    slope.onClick = [this] { curves.options (ReverbProcessor::slope, slope); };
    where.onClick = [this] { curves.options (ReverbProcessor::place, where); };
    where.setTooltip ("Which part of the reverb this point changes");
    levelPage.onClick = [this] { turnTo (1 - base.view ("page", 0)); };
    if (base.view ("lockmix", -1) < 0 && library.settings.get ("lockmix") == "1") base.show ("lockmix", 1);
    lock.onClick = [this]
    {
        const int on = 1 - base.view ("lockmix", 0);
        base.show ("lockmix", on);
        library.settings.set ("lockmix", on != 0 ? "1" : "");
        follow();
    };
    clean.setTooltip ("Dense and even");
    vintage.setTooltip ("Grainy, warm and always drifting");
    for (auto* t : { &clean, &vintage, &plate }) t->onClick = [this, v = t == &clean ? 0 : t == &vintage ? 1 : 2] { base.undo.beginNewTransaction(); base.put ("style", (float) v); follow(); };
    plate.setTooltip ("Bright and dense at once, with high notes arriving first, like a sheet of steel");
    const char* words[] { "", "Frequency", "Decay", "Q" };
    for (size_t i = 0; i < names.size(); ++i)
    {
        names[i].setText (words[i], juce::dontSendNotification);
        names[i].setFont (Skin::font (13.5f));
        names[i].setColour (juce::Label::textColourId, Skin::muted);
        names[i].setMinimumHorizontalScale (1);
        addAndMakeVisible (names[i]);
    }
    for (auto* c : std::initializer_list<juce::Component*> { &decay, &tone, &remove, &tail, &keys, &shape, &slope, &where, &clean, &vintage, &plate, &levelPage, &lock, &fit, &hertz, &amount, &q, &slim }) addAndMakeVisible (*c);
    addAndMakeVisible (suggest.door);
    addChildComponent (suggest);
    addChildComponent (acoustics);
    addAndMakeVisible (room);
    room.setColour (juce::TextButton::buttonOnColourId, Skin::glass (3));
    room.setTooltip ("Reads the reverb as a real room would be read, and compares it with good halls and churches");
    room.onClick = [this] { base.show ("room", 1 - base.view ("room", 0)); resized(); follow(); };
    suggest.changed = suggest.music.changed = acoustics.music.changed = [this] { follow(); };
    trade ("input", "output");
    begin (1280, 740, 1200, 600);
}

bool ReverbEditor::arrange (juce::Rectangle<int> area)
{
    dock = area.removeFromBottom (202);
    strip = area.removeFromBottom (46);
    suggest.setBounds (area);
    if (acoustics.open()) acoustics.setBounds (area.removeFromRight (Acoustics::wide));
    curves.setBounds (area);
    auto row = strip.reduced (18, 8);
    const auto left = [&] (juce::Component& c, int wide, int gap) { c.setBounds (row.removeFromLeft (wide)); row.removeFromLeft (gap); };
    left (decay, 76, 6);
    left (tone, 70, 16);
    left (names[0], 58, 4);
    left (shape, 92, 8);
    left (names[1], getWidth() < 1275 ? 0 : 74, 0);
    left (hertz, 84, 8);
    const auto fourth = row;
    left (names[2], 52, 0);
    left (amount, 124, 8);
    left (names[3], 24, 0);
    left (q, 56, 0);
    row.removeFromLeft (8);
    left (where, 84, 0);
    slope.setBounds (juce::Rectangle<int> (fourth).withWidth (100));
    suggest.door.setBounds (row.removeFromRight (76));
    row.removeFromRight (6);
    room.setBounds (row.removeFromRight (62));
    row.removeFromRight (6);
    tail.setBounds (row.removeFromRight (84));
    row.removeFromRight (6);
    keys.setBounds (row.removeFromRight (60));
    row.removeFromRight (8);
    remove.setBounds (row.removeFromRight (74));

    const int top = dock.getY() + 14;
    int x = 18;
    for (auto* t : { &clean, &vintage, &plate }) { t->setBounds (x, top + 6 + 39 * (int) (t == &clean ? 0 : t == &vintage ? 1 : 2), 170, 32); }
    notes.setBounds (x - 4, top + 126, 182, 44);
    const float room = (float) (getWidth() - 1258);
    const auto spread = [room] (int at, float share) { return at + juce::roundToInt (room * share); };
    dividers.clear();
    const auto divide = [&] (int at) { dividers.push_back (at); };
    const auto knob = [&] (const char* id, int at) { set (id, { at, top, 80, 116 }); };
    set ("decay", { spread (206, 0.1f), top - 4, 136, 178 });
    divide (spread (354, 0.2f));
    const int near = spread (366, 0.25f), sound = spread (616, 0.45f), duck = spread (964, 0.75f), blend = spread (1104, 0.9f);
    knob ("distance", near);
    knob ("build", near + 78);
    knob ("predelay", near + 156);
    knob ("beatscale", near + 156);
    set ("beat", { near + 146, top + 133, 88, 34 });
    set ("sync", { near + 8, top + 134, 130, 32 });
    divide (spread (608, 0.4f));
    const int step = 84 + juce::roundToInt (room * 0.03f);
    int k = 0;
    for (const char* id : { "brightness", "body", "movement", "width" }) knob (id, sound + step * k++);
    control ("freeze").setBounds (sound + step * 2 - 108, top + 134, 100, 32);
    levelPage.setBounds (sound + step * 2 + 4, top + 134, 100, 32);
    divide (spread (956, 0.68f));
    knob ("ducking", duck + 24);
    set ("gate", { duck + 10, top + 134, 108, 32 });
    divide (spread (1096, 0.85f));
    knob ("mix", blend + 4);
    lock.setBounds (blend - 2, top + 134, 92, 32);
    slim.setBounds (getWidth() - 12 - Slim::wide, top - 6, Slim::wide, 176);

    knob ("hold", near + 4);
    knob ("rate", near + 80);
    knob ("focus", duck + 24);
    set ("gatebeat", { near + 6, top + 42, 76, 34 });
    set ("gatesync", { near, top + 134, 136, 32 });
    fit.setBounds (near + 144, top + 134, 88, 32);
    knob ("centre", near + 156);
    const int close = 68 + juce::roundToInt (room * 0.03f);
    k = 0;
    for (const char* id : { "input", "inputbalance", "level", "output", "outputbalance" }) set (id, { sound - 4 + close * k++, top, 72, 116 });
    return true;
}

void ReverbEditor::follow()
{
    using P = ReverbProcessor;
    if (following) return;
    const juce::ScopedValueSetter<bool> once (following, true);
    processor.watch (curves.chosen() >= 0 ? processor.group (curves.graph(), curves.chosen()) : processor.view ("focus", 0));
    curves.follow();
    hall.follow();
    curves.setVisible (! suggest.open());
    acoustics.setVisible (acoustics.open() && ! suggest.open());
    acoustics.follow();
    suggest.music.follow();
    suggest.repaint();
    room.setToggleState (acoustics.open(), juce::dontSendNotification);
    clean.setToggleState (base.pick ("style") == 0, juce::dontSendNotification);
    vintage.setToggleState (base.pick ("style") == 1, juce::dontSendNotification);
    plate.setToggleState (base.pick ("style") == 2, juce::dontSendNotification);
    const int g = curves.graph(), i = curves.chosen(), page = base.view ("page", 0);
    decay.setToggleState (g == 0, juce::dontSendNotification);
    tone.setToggleState (g == 1, juce::dontSendNotification);
    keys.setToggleState (base.view ("keys", 0) != 0, juce::dontSendNotification);
    tail.setToggleState (base.view ("tail", 1) != 0, juce::dontSendNotification);
    levelPage.setToggleState (page == 1, juce::dontSendNotification);
    lock.setToggleState (base.view ("lockmix", 0) != 0, juce::dontSendNotification);
    library.locked = base.view ("lockmix", 0) != 0 ? juce::StringArray { "mix" } : juce::StringArray();
    const bool any = i >= 0;
    const auto form = any ? processor.band (g, i).shape : eq::Shape::bell;
    const bool cut = form == eq::Shape::lowCut || form == eq::Shape::highCut;
    for (auto* c : std::initializer_list<juce::Component*> { &names[0], &names[1], &shape, &hertz, &remove }) c->setVisible (any);
    for (auto* c : std::initializer_list<juce::Component*> { &names[2], &amount }) c->setVisible (any && ! cut && form != eq::Shape::notch);
    for (auto* c : std::initializer_list<juce::Component*> { &names[3], &q }) c->setVisible (any && ! cut);
    slope.setVisible (any && cut);
    where.setVisible (any && g == 1);
    if (any)
    {
        const auto text = [&] (P::Field f) { return base.tree.getParameter (P::id (g, i, f))->getCurrentValueAsText(); };
        names[0].setText ("Point " + juce::String (i + 1), juce::dontSendNotification);
        names[0].setColour (juce::Label::textColourId, Skin::glass (i));
        names[2].setText (g == 0 ? "Decay" : "Gain", juce::dontSendNotification);
        shape.setButtonText (text (P::shape));
        if (g == 1)
        {
            slope.setButtonText (text (P::slope));
            where.setButtonText (text (P::place));
        }
        reverb::Shape made;
        made.set (processor.settings(), base.getSampleRate() > 0 ? base.getSampleRate() : 48000);
        const auto put = [] (Value& v, const juce::String& id, const juce::String& t) { v.bind (id); if (! v.isBeingEdited()) v.setText (t, juce::dontSendNotification); };
        put (hertz, P::id (g, i, P::frequency), text (P::frequency));
        put (amount, P::id (g, i, P::amount), text (P::amount) + (g == 0 ? juce::String::fromUTF8 (" \xc2\xb7 ") + fixed (made.seconds (processor.value (g, i, P::frequency)), 2) + " s" : juce::String()));
        put (q, P::id (g, i, P::q), text (P::q));
    }
    const bool first = page == 0;
    notes.setVisible (true);
    fit.setVisible (! first);
    fit.setEnabled (! working);
    if (working && ready) collect();
    if (message.isNotEmpty() && juce::Time::getMillisecondCounter() - told_ > 15000) message = {};
    show ("predelay", first && ! base.on ("sync"));
    show ("beat", first && base.on ("sync"));
    show ("beatscale", first && base.on ("sync"));
    show ("hold", ! first && ! base.on ("gatesync"));
    show ("gatebeat", ! first && base.on ("gatesync"));
    for (const char* id : { "decay", "mix", "gate", "freeze" }) show (id, true);
}

bool ReverbEditor::isInterestedInFileDrag (const juce::StringArray& files) { return files.size() == 1 && ! working && juce::File (files[0]).hasFileExtension ("wav;aif;aiff;flac;ogg"); }
void ReverbEditor::filesDropped (const juce::StringArray& files, int, int) { match (juce::File (files[0])); }

void ReverbEditor::askToMatch()
{
    if (working) return;
    chooser = std::make_unique<juce::FileChooser> ("Impulse response", juce::File (library.settings.get ("matchFolder")), "*.wav;*.aif;*.aiff;*.flac;*.ogg");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& c)
    {
        const auto file = c.getResult();
        if (! file.existsAsFile()) return;
        library.settings.set ("matchFolder", file.getParentDirectory().getFullPathName());
        match (file);
    });
}

void ReverbEditor::match (const juce::File& file)
{
    if (working) return;
    working = true;
    ready = false;
    percent = 0;
    matched = file.getFileNameWithoutExtension();
    pool.addJob ([this, file, now = processor.settings()]
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        found = {};
        if (const std::unique_ptr<juce::AudioFormatReader> in (formats.createReaderFor (file)); in != nullptr && in->numChannels > 0 && in->sampleRate > 8000)
        {
            const int n = (int) std::min<double> ((double) in->lengthInSamples, 30 * in->sampleRate);
            juce::AudioBuffer<float> b (2, juce::jmax (1, n));
            b.clear();
            in->read (&b, 0, n, 0, true, in->numChannels > 1);
            if (in->numChannels == 1) b.copyFrom (1, 0, b, 0, 0, n);
            double rate = in->sampleRate;
            std::array<std::vector<double>, 2> x;
            for (size_t c = 0; c < 2; ++c) x[c].assign (b.getReadPointer ((int) c), b.getReadPointer ((int) c) + n);
            for (; rate > 100000; rate /= 2)
                for (auto& c : x)
                {
                    for (size_t i = 0; 2 * i + 1 < c.size(); ++i) c[i] = (c[2 * i] + c[2 * i + 1]) / 2;
                    c.resize (c.size() / 2);
                }
            found = reverb::match (x[0], x[1], rate, now, &quit, &percent);
        }
        ready = true;
    });
    follow();
}

void ReverbEditor::collect()
{
    using V = reverb::Matched::Verdict;
    working = false;
    told_ = juce::Time::getMillisecondCounter();
    message = matched + (found.verdict == V::good ? ": matched" : found.verdict == V::unsure ? ": only a rough match" : ": this is not an impulse response");
    if (found.verdict != V::unusable) processor.take (found.settings);
}

void ReverbEditor::hold (bool down)
{
    if (down)
    {
        pressed = juce::Time::getMillisecondCounter();
        wasFrozen = ! base.on ("freeze");
        return;
    }
    if (! wasFrozen && juce::Time::getMillisecondCounter() - pressed > 400) base.put ("freeze", 0);
}

void ReverbEditor::paint (juce::Graphics& g)
{
    Frame::paint (g);
    g.setColour (Skin::night);
    g.fillRect (strip);
    g.setColour (Skin::rim.withAlpha (0.8f));
    for (int x : dividers) g.fillRect (x, dock.getY() + 20, 1, dock.getHeight() - 40);
}
