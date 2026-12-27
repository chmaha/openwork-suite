#include "Editor.h"
#include "Numbers.h"

using namespace openwork::monitor;
using juce::Colour;
using juce::Rectangle;

static constexpr float gap = 8;

static void card (juce::Graphics& g, Rectangle<float> r, bool lit = true)
{
    g.setColour (lit ? Skin::panel : Skin::panel.withAlpha (0.6f));
    g.fillRoundedRectangle (r, 10);
    g.setColour (Skin::rim.withAlpha (0.7f));
    g.drawRoundedRectangle (r.reduced (0.5f), 10, 1);
}

// Segments

Segments::Segments (Base& b, juce::String parameter, juce::StringArray w, int t) : base (b), id (std::move (parameter)), words (std::move (w)), tint (t)
{
    getProperties().set ("parameter", id);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void Segments::follow() { if (std::exchange (shown, base.pick (id)) != base.pick (id)) repaint(); }

void Segments::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    const float alpha = isEnabled() ? 1.0f : 0.4f, wide = r.getWidth() / (float) words.size();
    g.setColour (Skin::night.withAlpha (alpha));
    g.fillRoundedRectangle (r, 8);
    g.setColour (Skin::rim.withAlpha (alpha));
    g.drawRoundedRectangle (r.reduced (0.5f), 8, 1);
    for (int i = 0; i < words.size(); ++i)
    {
        const auto part = Rectangle<float> (r.getX() + wide * (float) i, r.getY(), wide, r.getHeight()).reduced (3);
        const bool on = i == base.pick (id);
        if (on) { g.setColour (Skin::glass (tint).withAlpha (0.9f * alpha)); g.fillRoundedRectangle (part, 6); }
        g.setColour ((on ? Skin::night : Skin::muted).withMultipliedAlpha (alpha));
        g.setFont (Skin::font (13.5f, on ? Skin::bold : Skin::medium));
        g.drawFittedText (words[i], part.toNearestInt(), juce::Justification::centred, 1);
    }
}

void Segments::mouseDown (const juce::MouseEvent& e)
{
    if (! isEnabled()) return;
    base.undo.beginNewTransaction();
    base.put (id, (float) juce::jlimit (0, words.size() - 1, e.x * words.size() / juce::jmax (1, getWidth())));
    follow();
}

// Chain

std::array<Chain::Stop, 5> Chain::stops() const
{
    const auto& p = processor;
    const int kind = p.pick ("codec"), system = p.pick ("system");
    const auto c = MonitorProcessor::codec (kind, p.pick (kind == 1 ? "mp3" : kind == 2 ? "aac" : "opus"));
    const bool phones = p.phones(), fits = phones || system > crossfeed;
    const juce::String codec = kind == 0 ? juce::String ("None") : juce::StringArray { "", "MP3", "AAC", "Opus" }[kind] + ", " + juce::String (c.rate) + " kbit/s";
    const auto name = p.profileName();
    return { {
        { "In", p.on ("reference") ? (p.songName().isEmpty() ? juce::String ("Reference") : p.songName()) : juce::String ("Your mix"), nullptr, true, true },
        { "Codec", codec, "codecon", kind != 0, p.on ("codecon") },
        { Kit::isRoom (system) || system == crossfeed ? "Room" : Kit::isSpeaker (system) ? "Everyday speaker" : "Check", fits ? MonitorProcessor::systems()[system] : juce::String ("Headphones only"), "systemon", fits, p.on ("systemon") },
        { "Headphone correction", ! phones ? juce::String ("Not used") : name.isEmpty() ? juce::String ("No profile") : name, "correct", phones && name.isNotEmpty(), p.on ("correct") },
        { "Out", phones ? "Headphones" : "Speakers", nullptr, true, true } } };
}

Rectangle<float> Chain::box (int i) const
{
    const float between = 22, end = 128, wide = ((float) getWidth() - 4 * between - 2 * end) / 3;
    const float x = i == 0 ? 0 : i == 4 ? (float) getWidth() - end : end + between + (float) (i - 1) * (wide + between);
    return { x, 0, i == 0 || i == 4 ? end : wide, (float) getHeight() };
}

void Chain::follow()
{
    juce::String all;
    for (const auto& s : stops()) all << s.name << s.what << (int) s.works << (int) s.on;
    if (all != shown) { shown = all; repaint(); }
}

void Chain::paint (juce::Graphics& g)
{
    const auto all = stops();
    for (int i = 0; i < 5; ++i)
    {
        const auto& s = all[(size_t) i];
        const bool lit = s.works && s.on;
        auto r = box (i);
        g.setColour (Colour (0xff0c0e18));
        g.fillRoundedRectangle (r, 8);
        g.setColour (lit ? Skin::rim.brighter (0.2f) : Skin::rim.withAlpha (0.6f));
        g.drawRoundedRectangle (r.reduced (0.5f), 8, 1);
        if (i < 4)
        {
            juce::Path p;
            const float x = r.getRight() + 9, y = r.getCentreY();
            p.startNewSubPath (x, y - 5);
            p.lineTo (x + 5, y);
            p.lineTo (x, y + 5);
            g.setColour (Skin::faint);
            g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        r.reduce (12, 0);
        if (s.light != nullptr)
        {
            const auto dot = r.removeFromLeft (15).withSizeKeepingCentre (14, 14);
            r.removeFromLeft (10);
            g.setColour (lit ? Skin::glass (3) : Skin::faint.withAlpha (s.works ? 1.0f : 0.4f));
            if (lit) g.fillEllipse (dot); else g.drawEllipse (dot.reduced (1), 2);
        }
        r = r.withSizeKeepingCentre (r.getWidth(), 34);
        g.setColour (lit ? Skin::muted : Skin::faint);
        g.setFont (Skin::font (12, Skin::bold));
        g.drawText (s.name, r.removeFromTop (15), juce::Justification::centredLeft);
        g.setColour (lit ? Skin::ivory : Skin::faint);
        g.setFont (Skin::font (14.5f));
        g.drawText (s.what, r, juce::Justification::centredLeft);
    }
}

void Chain::mouseDown (const juce::MouseEvent& e)
{
    const auto all = stops();
    for (int i = 0; i < 5; ++i)
        if (const auto& s = all[(size_t) i]; s.light != nullptr && s.works && box (i).contains (e.position))
        {
            processor.undo.beginNewTransaction();
            processor.put (s.light, s.on ? 0 : 1);
            follow();
        }
}

juce::String Chain::getTooltip()
{
    static const char* const help[] { "The sound that goes in: your mix, or the reference song", "Encodes and decodes the sound while it plays. Click to switch it off and on", "The room, speaker or check. Click to switch it off and on", "Makes your headphones neutral with a profile. Click to switch it off and on", "What you listen on" };
    for (int i = 0; i < 5; ++i) if (box (i).contains (getMouseXYRelative().toFloat())) return help[i];
    return {};
}

// Shelf

static const char* beside (int system)
{
    static const char* const all[] { "Berlin", "Cologne", "Cologne", "Cologne", "No room", "", "Mono", "", "", "Mono", "", "Mono bass", "", "", "", "", "" };
    return all[system];
}

Rectangle<float> Shelf::spot (int system) const
{
    const float line = juce::jmin (27.0f, ((float) getHeight() - 16) / ((float) systems + 3 * 0.95f)), title = line * 0.95f;
    const int group = system > club ? 2 : system > crossfeed ? 1 : 0;
    return { 8, 6 + (float) system * line + (float) (group + 1) * title, (float) getWidth() - 16, line - 1 };
}

int Shelf::at (juce::Point<float> p) const
{
    for (int i = 0; i < systems; ++i) if (spot (i).contains (p)) return i;
    return -1;
}

bool Shelf::useful (int system) const { return processor.phones() || system > crossfeed; }

void Shelf::paint (juce::Graphics& g)
{
    card (g, getLocalBounds().toFloat());
    for (const auto& [first, name] : { std::pair { studio, "Rooms" }, std::pair { cube, "Everyday speakers" }, std::pair { mono, "Checks" } })
    {
        const auto r = spot (first);
        g.setColour (Skin::faint);
        g.setFont (Skin::font (12, Skin::bold));
        g.drawText (name, r.translated (8, -r.getHeight()), juce::Justification::centredLeft);
    }
    for (int i = 0; i < systems; ++i)
    {
        auto r = spot (i);
        const bool chosen = processor.pick ("system") == i, works = useful (i), lit = chosen && processor.on ("systemon") && works;
        if (chosen)
        {
            g.setColour (Skin::glass (4).withAlpha (lit ? 0.32f : 0.1f));
            g.fillRoundedRectangle (r, 7);
            g.setColour (Skin::glass (4).withAlpha (lit ? 1.0f : 0.4f));
            g.drawRoundedRectangle (r.reduced (0.5f), 7, 1);
        }
        else if (over == i && works) { g.setColour (Skin::raised); g.fillRoundedRectangle (r, 7); }
        r.reduce (9, 0);
        g.setFont (Skin::font (14));
        g.setColour (works ? Skin::ivory : Skin::faint.withAlpha (0.6f));
        g.drawText (MonitorProcessor::systems()[i], r, juce::Justification::centredLeft);
        g.setFont (Skin::font (12));
        g.setColour (Skin::faint.withAlpha (works ? 1.0f : 0.6f));
        g.drawText (beside (i), r, juce::Justification::centredRight);
    }
}

void Shelf::mouseMove (const juce::MouseEvent& e)
{
    if (const int o = at (e.position); std::exchange (over, o) != o) repaint();
    setMouseCursor (over >= 0 && useful (over) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void Shelf::mouseDown (const juce::MouseEvent& e)
{
    const int i = at (e.position);
    if (i < 0 || ! useful (i)) return;
    processor.undo.beginNewTransaction();
    if (processor.pick ("system") == i) processor.put ("systemon", processor.on ("systemon") ? 0 : 1);
    else { processor.put ("system", (float) i); processor.put ("systemon", 1); }
    repaint();
}

void Shelf::step (int by)
{
    int i = processor.pick ("system");
    do i = (i + by + systems) % systems; while (! useful (i));
    processor.undo.beginNewTransaction();
    processor.put ("system", (float) i);
    processor.put ("systemon", 1);
    repaint();
}

juce::String Shelf::getTooltip()
{
    const int i = at (getMouseXYRelative().toFloat());
    if (i < 0) return {};
    return useful (i) ? juce::String (Scene::words (i)) + ". Click again to switch it off and on" : juce::String ("Only for headphones: on speakers you already sit in a room");
}

// Window

MonitorEditor::MonitorEditor (MonitorProcessor& p)
    : Frame (p, "Hear your mix in other rooms, on everyday speakers and through codecs. It never changes the export", {},
             { { "room", "Amount", "How much of the room you hear. At 0 only the direct sound of the speakers is left", 1, 0 },
               { "cutoff", "Cutoff", "Below this frequency each ear also hears the other side", 4, 0 },
               { "feed", "Amount", "How far the crossed sound stays below the direct one. A smaller number is stronger", 6, 0 },
               { "delay", "Delay", "How much later the crossed sound arrives at the other ear", 0, 0 },
               { "loudness", "Loudness", "How far the speaker is turned up. Small ones give up when they are loud. What you hear stays equally loud", 5, 0 },
               { "faults", "Faults", "Distortion and uneven tone of the speaker. At 0 it only has its usual curve", 2, 0 },
               { "amount", "Amount", "How much of the headphone profile is used", 3, 0 },
               { "level", "Level", "Turns everything down that you hear", 3, 0 },
               { "codec", "Codec", "Really encodes and decodes the sound while it plays. This adds some delay", 0, 0 },
               { "lost", "Hear only what gets lost", "Plays the difference between the sound before and after the codec", 0, 0 },
               { "even", "Same loudness", "Keeps every choice equally loud, so louder never wins", 3, 0 },
               { "clean", "Off while exporting", "While the host exports, the sound passes through untouched. If your host does not tell plug-ins that it exports, switch monitoring off before you export", 3, 0 } },
             false, false),
      chain (p), shelf (p), crest (p), scene (p), processor (p),
      source (p, "reference", { "Your mix", "Reference" }, 4), listen (p, "listen", { "Headphones", "Speakers" }, 4), mp3 (p, "mp3", MonitorProcessor::rates (1), 0), aac (p, "aac", MonitorProcessor::rates (2), 0), opus (p, "opus", MonitorProcessor::rates (3), 0), seat (p, "seat", { "Front", "Back" }, 1)
{
    levels.setVisible (false);
    notes.setVisible (false);
    add (scene);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &chain, &shelf, &source, &listen, &mp3, &aac, &opus, &seat, &song, &all, &open, &hint, &crest }) addAndMakeVisible (c);
    source.setTooltip ("Compare with a finished song. It is played as loud as your mix");
    listen.setTooltip ("Rooms and headphone correction only make sense on headphones");
    seat.setTooltip ("The places where the recording was made");
    for (auto* s : { &mp3, &aac, &opus }) s->setTooltip ("Kilobits per second");
    song.setTooltip ("Choose the reference song. You can also drop a file on the window");
    song.onClick = [this] { songMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (song)); };
    open.setTooltip ("A text file with one filter in each line, as made by AutoEq and Equalizer APO. You can also drop it on the window");
    open.onClick = [this] { profileMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (open)); };
    all.setColour (juce::TextButton::buttonOnColourId, Skin::glass (3));
    all.setTooltip ("Off: the plug-in passes the sound through untouched");
    all.onClick = [&p] { p.undo.beginNewTransaction(); p.put ("bypass", p.on ("bypass") ? 0 : 1); };
    hint.setFont (Skin::font (12.5f));
    hint.setColour (juce::Label::textColourId, Skin::muted);
    hint.setJustificationType (juce::Justification::centredLeft);
    hint.setMinimumHorizontalScale (1);
    bare = true;
    begin (1240, 780, 1060, 740);
}

void MonitorEditor::header (Rectangle<int>& bar)
{
    const auto right = [&] (juce::Component& c, int wide, int space) { c.setBounds (bar.removeFromRight (wide)); bar.removeFromRight (space); };
    right (all, 118, 6);
    right (control ("clean"), 142, 6);
    const int end = bar.getRight() - 48, start = title.getRight() + 16, wide = juce::jmin (196, (end - start) / 2);
    auto row = Rectangle<int> (start, bar.getY(), end - start, bar.getHeight()).withSizeKeepingCentre (juce::jmin (end - start, wide + 6 + 116 + 6 + 122), bar.getHeight());
    source.setBounds (row.removeFromLeft (row.getWidth() - 250));
    row.removeFromLeft (6);
    song.setBounds (row.removeFromLeft (116));
    row.removeFromLeft (6);
    control ("even").setBounds (row);
}

void Crest::follow()
{
    const float before = processor.peakBefore(), after = processor.peakAfter();
    juce::String one, two;
    bool over = false;
    if (processor.codec().kind == openwork::monitor::Kind::none) one = "Choose a codec to see its peaks";
    else if (after <= -99) one = "Play the loudest part";
    else
    {
        one = "Peak " + fixed (before, 1) + ", after the codec " + fixed (after, 1) + " dBTP";
        over = after > 0;
        two = over ? "Lower the master by about " + fixed (std::ceil (10 * (after + 0.2)) / 10, 1) + " dB" : juce::String ("It does not clip");
    }
    if (one == first && two == second && over == clips) return;
    first = one;
    second = two;
    clips = over;
    repaint();
}

void Crest::paint (juce::Graphics& g)
{
    auto r = getLocalBounds();
    g.setFont (Skin::font (13));
    g.setColour (Skin::muted);
    g.drawText (first, r.removeFromTop (17), juce::Justification::centredLeft);
    g.setColour (clips ? Skin::glass (0) : Skin::glass (3));
    g.drawText (second, r.removeFromTop (17), juce::Justification::centredLeft);
}

bool MonitorEditor::arrange (Rectangle<int> area)
{
    dock = strip = {};
    const int space = (int) gap;
    area.reduce (space, space);
    chain.setBounds (area.removeFromTop (50));
    area.removeFromTop (space);
    shelf.setBounds (area.removeFromLeft (222));
    area.removeFromLeft (space);
    auto side = area.removeFromRight (268);
    area.removeFromRight (space);
    scene.setBounds (area);

    const int system = processor.pick ("system");
    const bool room = Kit::isRoom (system), cross = system == crossfeed, speaker = Kit::isSpeaker (system);
    const auto take = [&] (int tall) { auto r = side.removeFromTop (tall); side.removeFromTop (space); return r; };
    const auto inside = [] (Rectangle<int> r) { return r.reduced (12, 0).withTrimmedTop (30).withTrimmedBottom (10); };
    cards[0] = take (76);
    listen.setBounds (inside (cards[0]).withHeight (34));
    const int dial = juce::jlimit (80, 118, (side.getHeight() - 3 * space - 40 - 188 - 76 - 24) / 2);
    cards[1] = take (dial + 40);
    auto r = inside (cards[1]);
    const auto lay = [&] (Rectangle<int> row, std::initializer_list<const char*> ids)
    {
        const int each = row.getWidth() / (int) ids.size();
        for (const char* id : ids) set (id, row.removeFromLeft (each).withSizeKeepingCentre (juce::jmin (each, 96), row.getHeight()));
    };
    if (room && processor.rooms()->places (system) > 1)
    {
        auto left = r.removeFromLeft (r.getWidth() / 2);
        lay (left, { "room" });
        seat.setBounds (r.withSizeKeepingCentre (r.getWidth() - 4, 34));
    }
    else if (room) lay (r, { "room" });
    else if (cross) lay (r, { "cutoff", "feed", "delay" });
    else if (speaker) lay (r, { "loudness", "faults" });
    cards[2] = take (188);
    r = inside (cards[2]);
    control ("codec").setBounds (r.removeFromTop (30));
    r.removeFromTop (6);
    for (auto* s : { &mp3, &aac, &opus }) s->setBounds (r.withHeight (32));
    r.removeFromTop (38);
    control ("lost").setBounds (r.removeFromTop (30));
    r.removeFromTop (5);
    crest.setBounds (r);
    cards[3] = take (dial + 40 + 36);
    r = inside (cards[3]);
    open.setBounds (r.removeFromTop (30));
    r.removeFromTop (6);
    lay (r, { "amount", "level" });
    hint.setBounds (side.withTrimmedTop (-6).withTrimmedBottom (0).withTrimmedRight (14));
    return true;
}

void MonitorEditor::paint (juce::Graphics& g)
{
    Frame::paint (g);
    const int system = processor.pick ("system");
    const char* const names[] { "You listen on", Kit::isRoom (system) ? "Room" : system == crossfeed ? "Crossfeed" : Kit::isSpeaker (system) ? "Speaker" : "Check", "Codec", "Headphone correction" };
    for (size_t i = 0; i < cards.size(); ++i)
    {
        card (g, cards[i].toFloat());
        g.setColour (Skin::muted);
        g.setFont (Skin::font (13, Skin::bold));
        g.drawText (names[i], cards[i].reduced (13, 0).withTrimmedTop (6).withHeight (20), juce::Justification::centredLeft);
    }
    if (Kit::isCheck (system))
    {
        g.setColour (Skin::faint);
        g.setFont (Skin::font (13.5f));
        g.drawFittedText ("Checks have no settings", cards[1].reduced (12, 0), juce::Justification::centred, 2);
    }
}

juce::String MonitorEditor::remark() const
{
    if (juce::Time::getMillisecondCounter() < until) return message;
    if (processor.exports()) return "Exporting: the sound passes untouched";
    if (processor.on ("bypass")) return "Monitoring is off";
    if (processor.reading()) return "Reading the reference song...";
    if (processor.failed()) return "The reference song cannot be read";
    if (processor.on ("reference") && processor.songName().isEmpty()) return "Choose a reference song first";
    if (const float down = processor.guarded(); down < 0.97f) return "Turned down by " + fixed (-juce::Decibels::gainToDecibels (down), 1) + " dB, so it does not clip";
    if (! processor.on ("clean")) return "Exports will contain what you hear now";
    if (const int late = processor.getLatencySamples(); late > 0) return "Delay of the codec: " + juce::String (juce::roundToInt (1000.0 * late / processor.rate())) + " ms";
    return {};
}

void MonitorEditor::follow()
{
    const int system = processor.pick ("system"), codec = processor.pick ("codec");
    const bool phones = processor.phones(), room = Kit::isRoom (system), cross = system == crossfeed, speaker = Kit::isSpeaker (system), two = room && processor.rooms()->places (system) > 1;
    const int look = system + 100 * codec + 1000 * phones + 2000 * processor.on ("systemon") + 4000 * processor.on ("bypass");
    for (auto* id : { "codec", "lost", "even", "clean", "amount", "level" }) show (id, true);
    show ("room", room);
    for (auto* id : { "cutoff", "feed", "delay" }) show (id, cross);
    for (auto* id : { "loudness", "faults" }) show (id, speaker);
    seat.setVisible (two);
    mp3.setVisible (codec == 1);
    aac.setVisible (codec == 2);
    opus.setVisible (codec == 3);
    for (auto* id : { "room", "cutoff", "feed", "delay" }) enable (id, phones);
    seat.setEnabled (phones);
    enable ("lost", codec != 0);
    const auto name = processor.profileName();
    enable ("amount", phones && name.isNotEmpty());
    open.setEnabled (phones);
    if (const auto text = name.isEmpty() ? juce::String ("Open a profile...") : name; open.getButtonText() != text) open.setButtonText (text);
    if (const auto text = processor.songName().isEmpty() ? juce::String ("Choose...") : processor.songName(); song.getButtonText() != text) song.setButtonText (text);
    const bool off = processor.on ("bypass");
    all.setToggleState (! off, juce::dontSendNotification);
    if (const juce::String text (off ? "Monitoring off" : "Monitoring on"); all.getButtonText() != text) all.setButtonText (text);
    for (auto* s : { &source, &listen, &mp3, &aac, &opus, &seat }) s->follow();
    chain.follow();
    crest.follow();
    hint.setText (remark(), juce::dontSendNotification);
    if (std::exchange (state, look) != look && ! getBounds().isEmpty())
    {
        resized();
        repaint();
        shelf.repaint();
    }
}

void MonitorEditor::choose (const juce::String& words, const juce::String& kinds, std::function<void (juce::File)> then)
{
    chooser = std::make_unique<juce::FileChooser> (words, juce::File (processor.library.settings.get ("folder")), kinds);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe = SafePointer<MonitorEditor> (this), then] (const juce::FileChooser& c)
    {
        const auto f = c.getResult();
        if (safe == nullptr || f == juce::File()) return;
        safe->processor.library.settings.set ("folder", f.getParentDirectory().getFullPathName());
        then (f);
    });
}

void MonitorEditor::take (const juce::File& f)
{
    if (f.hasFileExtension ("txt"))
    {
        if (processor.profile (f)) processor.put ("correct", 1);
        else say ("No filters were found in this file");
        return;
    }
    processor.refer (f);
}

void MonitorEditor::filesDropped (const juce::StringArray& files, int, int) { if (! files.isEmpty()) take (juce::File (files[0])); }

juce::PopupMenu MonitorEditor::songMenu()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&skin);
    m.addItem ("Choose a song...", [this] { choose ("Choose a reference song", "*.wav;*.flac;*.mp3;*.aif;*.aiff;*.ogg", [this] (juce::File f) { take (f); }); });
    m.addItem ("From the start", processor.songName().isNotEmpty(), false, [this] { processor.rewind(); });
    m.addItem ("Remove it", processor.songName().isNotEmpty(), false, [this] { processor.refer ({}); });
    return m;
}

juce::PopupMenu MonitorEditor::profileMenu()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&skin);
    m.addItem ("Open a profile...", [this] { choose ("Open a headphone profile", "*.txt", [this] (juce::File f) { take (f); }); });
    m.addItem ("Paste a profile", Profile::read (juce::SystemClipboard::getTextFromClipboard().toStdString()).any(), false, [this] { processor.profile ("Pasted profile", juce::SystemClipboard::getTextFromClipboard()); });
    m.addItem ("Remove it", processor.profileName().isNotEmpty(), false, [this] { processor.profile ({}, {}); });
    return m;
}

bool MonitorEditor::keyPressed (const juce::KeyPress& k)
{
    if (k.getTextCharacter() == '[') shelf.step (-1);
    else if (k.getTextCharacter() == ']') shelf.step (1);
    else return Frame::keyPressed (k);
    return true;
}
