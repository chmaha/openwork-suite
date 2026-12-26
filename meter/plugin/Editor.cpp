#include "Editor.h"
#include <juce_audio_formats/juce_audio_formats.h>

using openwork::Listen;

// Recordings

Shelf::Shelf (MeterProcessor& p) : processor (p)
{
    for (const auto& line : juce::StringArray::fromLines (processor.tree.state.getProperty ("view_shelf").toString()))
    {
        const auto fields = juce::StringArray::fromTokens (line, "|", "");
        const auto numbers = juce::StringArray::fromTokens (fields[2], ",", "");
        if (fields.size() < 4 || numbers.size() != Listen::points) continue;
        Record r { fields[3], fields[0].getFloatValue(), fields[1].getFloatValue(), {} };
        for (int i = 0; i < Listen::points; ++i) r.curve[(size_t) i] = juce::jlimit (-300.0f, 100.0f, numbers[i].getFloatValue());
        if (records.size() < 8) records.push_back (r);
    }
    if (records.empty() && processor.tree.state.getProperty ("view_recordings").toString().isNotEmpty()) message = "Dynamics is measured in a new way. Please add your recordings again.";
}

Shelf::~Shelf()
{
    quit = true;
    pool.removeAllJobs (true, 10000);
}

void Shelf::add (const juce::StringArray& files)
{
    message = {};
    for (const auto& f : files)
        if (readable (f)) read (juce::File (f));
}

void Shelf::read (const juce::File& file)
{
    ++pending;
    pool.addJob ([this, file]
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        Record r { file.getFileNameWithoutExtension(), -100, -1, {} };
        bool good = false;
        if (const std::unique_ptr<juce::AudioFormatReader> in (formats.createReaderFor (file)); in != nullptr && in->numChannels > 0)
        {
            const auto meter = std::make_unique<openwork::Dynamics>();
            Listen ear;
            meter->prepare (in->sampleRate);
            ear.begin (in->sampleRate);
            constexpr int block = 16384;
            juce::AudioBuffer<float> b (2, block);
            juce::AudioBuffer<double> d (2, block);
            for (juce::int64 from = 0; from < in->lengthInSamples && ! quit; from += block)
            {
                const int n = (int) std::min<juce::int64> (block, in->lengthInSamples - from);
                in->read (&b, 0, n, from, true, true);
                if (in->numChannels == 1) b.copyFrom (1, 0, b, 0, 0, n);
                for (int i = 0; i < n; ++i)
                {
                    const float x = b.getSample (0, i), y = b.getSample (1, i);
                    d.setSample (0, i, x);
                    d.setSample (1, i, y);
                    b.setSample (0, i, (x + y) / 2);
                    b.setSample (1, i, (x - y) / 2);
                }
                meter->process (d.getArrayOfReadPointers(), 2, n);
                ear.add (b.getReadPointer (0), b.getReadPointer (1), n);
            }
            r.loudness = meter->loud.whole;
            r.dynamics = meter->overall();
            good = ear.ready() && r.dynamics > 0 && r.loudness > -70;
            if (good) r.curve = ear.curve();
        }
        const std::lock_guard lock (desk);
        finished.push_back ({ r, good });
    });
}

bool Shelf::collect()
{
    std::vector<std::pair<Record, bool>> all;
    {
        const std::lock_guard lock (desk);
        all.swap (finished);
    }
    for (const auto& [r, good] : all)
    {
        --pending;
        if (! good) { message = "Could not use " + r.name + "."; continue; }
        if (records.size() == 8) records.erase (records.begin());
        records.push_back (r);
        processor.show ("goal", MeterProcessor::mine);
        processor.show ("target", -1);
        store();
    }
    return ! all.empty();
}

void Shelf::remove (int i)
{
    if (i < 0 || i >= (int) records.size()) return;
    records.erase (records.begin() + i);
    if (records.empty())
    {
        if (processor.view ("goal", MeterProcessor::usual) == MeterProcessor::mine) processor.show ("goal", MeterProcessor::usual);
        if (processor.view ("target", 0) == -1) processor.show ("target", 0);
    }
    store();
}

void Shelf::store()
{
    juce::StringArray all;
    for (const auto& r : records)
    {
        juce::StringArray curve;
        for (float v : r.curve) curve.add (juce::String (v, 2));
        all.add (juce::String (r.loudness, 2) + "|" + juce::String (r.dynamics, 2) + "|" + curve.joinIntoString (",") + "|" + r.name.removeCharacters ("|\r\n"));
    }
    processor.tree.state.setProperty ("view_shelf", all.joinIntoString ("\n"), nullptr);
}

// Goals

Zone zone (MeterProcessor& p, const Shelf& shelf)
{
    Zone z;
    const int g = p.view ("goal", MeterProcessor::usual), t = p.view ("target", 0);
    const auto& records = shelf.records;
    z.alike = t < 0 && ! records.empty();
    if (z.alike)
    {
        const auto [a, b] = std::minmax_element (records.begin(), records.end(), [] (const auto& l, const auto& r) { return l.dynamics < r.dynamics; });
        z.least = a->dynamics - 1;
        z.most = b->dynamics + 1;
    }
    else
    {
        const auto& s = openwork::meter::spans[(size_t) openwork::meter::broad (t)];
        z.least = s.least;
        z.most = s.most;
    }
    if ((g == MeterProcessor::mine || (g == MeterProcessor::usual && z.alike)) && ! records.empty())
    {
        const auto [a, b] = std::minmax_element (records.begin(), records.end(), [] (const auto& l, const auto& r) { return l.loudness < r.loudness; });
        z.any = z.mine = true;
        z.low = a->loudness - 1;
        z.high = b->loudness + 1;
        z.middle = (z.low + z.high) / 2;
        return z;
    }
    if (g == MeterProcessor::usual)
    {
        const auto& s = openwork::meter::spans[(size_t) openwork::meter::broad (t)];
        z.any = z.usual = true;
        z.low = s.low;
        z.high = s.high;
        z.middle = (z.low + z.high) / 2;
        z.peak = -1;
        return z;
    }
    if (g <= 0 || g > MeterProcessor::own) return z;
    const bool own = g == MeterProcessor::own;
    const float slack = own ? 1 : goals[(size_t) g].slack;
    z.any = true;
    z.middle = own ? (float) p.view ("own", -140) / 10 : goals[(size_t) g].loudness;
    z.low = z.middle - slack;
    z.high = z.middle + slack;
    z.peak = own ? -1 : goals[(size_t) g].peak;
    return z;
}

// Editor

MeterEditor::MeterEditor (MeterProcessor& p)
    : Frame (p, "Loudness, dynamics and balance at a glance. It never changes the sound, apart from the test sound you can switch on", { "Loudness", "Balance", "As heard" }, {}, false, false),
      shelf (p), map (p, shelf), numbers (p, shelf), tone (p, shelf), sones (p), processor (p)
{
    levels.setVisible (false);
    for (auto* c : std::initializer_list<juce::Component*> { &map, &numbers, &tone, &restart, &pause, &history, &goal, &aim, &ways[0], &ways[1], &ways[2], &mono }) addAndMakeVisible (c);
    for (auto* t : { &pause, &history, &ways[0], &ways[1], &ways[2], &mono }) t->setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
    restart.setTooltip ("Forget what was heard and start again");
    pause.setTooltip ("Keep the numbers as they are while the music goes on");
    history.setTooltip ("Show how loudness moved since the last restart");
    goal.setTooltip ("How loud it should be. You can also drop recordings on the window");
    aim.setTooltip ("The type of music you are making. It sets the usual loudness, dynamics and balance to compare with. Choose another Goal to set the loudness yourself");
    mono.setTooltip ("Shows what is lost when both sides play through one speaker");
    speakers()->offer ({ [] { return juce::String ("Balance shows"); }, [] { return true; }, [&p] { return p.view ("focus", 0); }, [] { return 0; }, nullptr, [&p] (int g) { p.show ("focus", g); }, [] (int) {}, [] (int) {},
                         "Loudness counts all speakers. Those at the sides count 1.5 dB more, and the LFE does not count, as in ITU-R BS.1770. Balance, width and mono show all speakers mixed to stereo, without the LFE, or only the group chosen here. A new choice starts the balance again.",
                         false, true, true });
    addAndMakeVisible (paper);
    paper.setTooltip ("Make a report as PDF, web page or plain text, of what was played or of whole files");
    paper.onClick = [this] { reportMenu(); };
    press.tell = [this] (const juce::String& s) { shelf.shown = 0; shelf.message = s; };
    restart.onClick = [&p] { p.restartMeters(); };
    pause.onClick = [&p] { p.pause (! p.paused()); };
    history.onClick = [&p] { p.show ("history", 1 - p.view ("history", 0)); };
    recent.setTooltip ("Shows the balance of about the last ten seconds, so you hear and see what a change does. Off shows everything since Restart");
    recent.setColour (juce::TextButton::buttonOnColourId, Skin::glass (3));
    recent.onClick = [&p] { p.show ("lately", 1 - p.view ("lately", 0)); };
    addAndMakeVisible (recent);
    for (auto* c : std::initializer_list<juce::Component*> { &sones, &spans[0], &spans[1], &noise, &seat }) addAndMakeVisible (c);
    for (int i = 0; i < 2; ++i)
    {
        spans[i].setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
        spans[i].onClick = [&p, i] { p.show ("sones", i); };
    }
    spans[0].setTooltip ("Which frequencies make up the loudness right now");
    spans[1].setTooltip ("How the loudness moved in the last minute");
    noise.setColour (juce::TextButton::buttonOnColourId, Skin::glass (2));
    noise.setTooltip ("Plays a soft noise at -20 dB in place of the music, from the first two speakers. Click again to stop. It stops by itself after a minute and a half, and is never part of an export");
    noise.onClick = [&p] { p.hissing = ! p.hissing; };
    seat.setTooltip ("Type what a sound level meter shows at your seat while the test sound plays. Do it again when you change the volume of your speakers");
    seat.onClick = [this] { askSeat(); };
    mono.onClick = [&p] { p.show ("mono", 1 - p.view ("mono", 1)); };
    goal.onClick = [this] { goalMenu(); };
    aim.onClick = [this] { targetMenu(); };
    for (int i = 0; i < 3; ++i) ways[i].onClick = [&p, i] { p.show ("way", i); };
    map.setTooltip ("Left to right is how lively the music is, bottom to top how loud. The ring is everything so far, each dot is a moment of three seconds from the last three minutes, and the bars show how often each value occurred");
    bare = true;
    slim = { 400, 560 };
    begin (1220, 720, 960, 600);
    startTimerHz (40);
}

bool MeterEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (Shelf::readable (f)) return true;
    return false;
}

void MeterEditor::moved (double passed)
{
    if (map.isVisible()) map.refresh();
    if (numbers.isVisible()) numbers.refresh (passed);
    if (tone.isVisible()) tone.refresh();
    if (sones.isVisible()) sones.refresh (passed);
}

void MeterEditor::follow()
{
    processor.watch (processor.view ("focus", 0));
    if (shelf.collect()) { shelf.shown = 0; repaint(); }
    if (shelf.message.isNotEmpty() && ++shelf.shown > 160) { shelf.message = {}; tone.repaint(); }
    press.follow (paper);
    const int g = processor.view ("goal", MeterProcessor::usual);
    const auto z = zone (processor, shelf);
    if (z.usual) goal.setButtonText ("Goal: usual, " + juce::String (z.low, z.low == std::round (z.low) ? 0 : 1) + " to " + juce::String (z.high, z.high == std::round (z.high) ? 0 : 1) + " LUFS");
    else goal.setButtonText (z.mine && ! shelf.records.empty() ? "Goal: my recordings (" + juce::String (shelf.records.size()) + ")" : ! z.any ? juce::String ("Goal: none") : "Goal: " + juce::String (g == MeterProcessor::own ? "own" : goals[(size_t) g].name) + ", " + juce::String (z.middle, z.middle == std::round (z.middle) ? 0 : 1) + " LUFS");
    const int music = processor.view ("target", 0);
    aim.setButtonText ("Music: " + (balances() || (music < 0 && ! shelf.records.empty()) ? tone.targetName() : juce::String (openwork::meter::spans[(size_t) openwork::meter::broad (music)].name)));
    pause.setToggleState (processor.paused(), juce::dontSendNotification);
    history.setToggleState (processor.view ("history", 0) != 0, juce::dontSendNotification);
    recent.setToggleState (processor.latest = processor.view ("lately", 0) != 0, juce::dontSendNotification);
    mono.setToggleState (processor.view ("mono", 1) != 0, juce::dontSendNotification);
    for (int i = 0; i < 3; ++i) ways[i].setToggleState (processor.view ("way", 0) == i, juce::dontSendNotification);
    processor.refer();
    if (! hears()) processor.hissing = false;
    noise.setToggleState (processor.hissing, juce::dontSendNotification);
    for (int i = 0; i < 2; ++i) spans[i].setToggleState (processor.view ("sones", 0) == i, juce::dontSendNotification);
    seat.setButtonText (processor.seat > 0 ? "Level: " + juce::String (processor.seat.load(), 1) + " dB" : "Level...");
    if (tone.isVisible() != balances() || sones.isVisible() != hears()) resized();
}

bool MeterEditor::arrange (juce::Rectangle<int> area)
{
    const bool small = compact(), second = balances(), third = hears();
    dock = area.removeFromBottom (54);
    strip = {};
    notes.setVisible (false);
    map.setVisible (! small && ! second && ! third);
    numbers.setVisible (! second && ! third);
    sones.setVisible (third);
    for (auto* t : { &spans[0], &spans[1], &noise, &seat }) t->setVisible (third);
    tone.setVisible (second);
    for (auto* p : pages) p->setVisible (! small);
    history.setVisible (! small && ! second && ! third);
    goal.setVisible (! second && ! third);
    aim.setVisible (! small && ! third);
    mono.setVisible (second);
    recent.setVisible (second);
    for (auto& w : ways) w.setVisible (second);
    auto row = dock.reduced (16, 11);
    const auto left = [&] (juce::Component& c, int wide) { c.setBounds (row.removeFromLeft (wide)); row.removeFromLeft (6); };
    if (! small)
    {
        for (auto* p : pages) left (*p, 84);
        row.removeFromLeft (10);
    }
    left (restart, 76);
    left (pause, 68);
    paper.setVisible (! small && ! third);
    if (! small && ! third) left (paper, 70);
    if (! small && ! second && ! third) left (history, 72);
    if (second)
    {
        row.removeFromLeft (14);
        for (auto& w : ways) left (w, 78);
        left (mono, 92);
        left (recent, 92);
    }
    sones.setBounds (area);
    if (third)
    {
        row.removeFromLeft (14);
        left (spans[0], 78);
        left (spans[1], 92);
        seat.setBounds (row.removeFromRight (130));
        row.removeFromRight (6);
        noise.setBounds (row.removeFromRight (100));
        return true;
    }
    if (! small) aim.setBounds (row.removeFromRight (juce::jmin (second ? row.getWidth() : row.getWidth() * 44 / 100, 220)));
    if (! small) row.removeFromRight (6);
    if (! second) goal.setBounds (small ? row : row.removeFromRight (juce::jmin (row.getWidth(), 270)));
    tone.setBounds (area);
    numbers.setBounds (small ? area : area.removeFromRight (400));
    map.setBounds (area);
    return true;
}

void MeterEditor::filesMenu (juce::PopupMenu& m)
{
    m.addSeparator();
    m.addItem ("Add recordings...", [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Add recordings", juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems, [this] (const juce::FileChooser& c)
        {
            juce::StringArray all;
            for (const auto& f : c.getResults()) all.add (f.getFullPathName());
            shelf.add (all);
        });
    });
    if (shelf.records.empty()) return;
    juce::PopupMenu gone;
    gone.setLookAndFeel (&skin);
    for (int i = 0; i < (int) shelf.records.size(); ++i) gone.addItem (juce::String (i + 1) + "  " + shelf.records[(size_t) i].name.substring (0, 50), [this, i] { shelf.remove (i); });
    m.addSubMenu ("Remove a recording", gone);
}

void MeterEditor::goalMenu()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&skin);
    const int now = processor.view ("goal", MeterProcessor::usual);
    m.addItem ("Usual for the music", true, now == MeterProcessor::usual, [this] { processor.show ("goal", MeterProcessor::usual); });
    for (int i = 0; i < (int) goals.size(); ++i)
        m.addItem (juce::String (goals[(size_t) i].name) + (i > 0 ? ", " + juce::String (juce::roundToInt (goals[(size_t) i].loudness)) + " LUFS" : ""), true, now == i, [this, i] { processor.show ("goal", i); });
    m.addItem ("Own...", true, now == MeterProcessor::own, [this] { ask(); });
    m.addItem ("My recordings", ! shelf.records.empty(), now == MeterProcessor::mine, [this] { processor.show ("goal", MeterProcessor::mine); });
    filesMenu (m);
    m.addSeparator();
    m.addItem ("Restart when playback starts", true, processor.restartsWithPlayback(), [this] { processor.restartWithPlayback (! processor.restartsWithPlayback()); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (goal));
}

juce::PopupMenu MeterEditor::musicMenu()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&skin);
    const int now = processor.view ("target", 0);
    const bool fine = balances();
    juce::String group;
    if (! fine)
        for (int i = 0; i < (int) openwork::meter::spans.size(); ++i)
            m.addItem (openwork::meter::spans[(size_t) i].name, true, now >= 0 && openwork::meter::broad (now) == i, [this, i] { processor.show ("target", openwork::meter::styleOf (i)); });
    for (int i = 0; fine && i < (int) openwork::eq::styles.size(); ++i)
    {
        const auto& s = openwork::eq::styles[(size_t) i];
        if (std::exchange (group, s.group) != s.group) m.addSectionHeader (s.group);
        m.addItem (s.name, true, now == i, [this, i] { processor.show ("target", i); });
    }
    m.addSectionHeader ("Yours");
    m.addItem ("My recordings", ! shelf.records.empty(), now == -1, [this] { processor.show ("target", -1); });
    filesMenu (m);
    return m;
}

void MeterEditor::targetMenu() { musicMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (aim)); }

void MeterEditor::askSeat()
{
    box = std::make_unique<juce::AlertWindow> ("Level at your seat", "What the sound level meter shows while the test sound plays, from 30 to 110 dB. Without one, a phone app gives a rough reading.", juce::MessageBoxIconType::NoIcon, this);
    box->addTextEditor ("spl", processor.seat > 0 ? juce::String (processor.seat.load(), 1) : juce::String());
    box->addButton ("Set", 1, juce::KeyPress (juce::KeyPress::returnKey));
    box->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    box->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<MeterEditor> (this)] (int chosen)
    {
        if (safe == nullptr || safe->box == nullptr) return;
        if (const float v = safe->box->getTextEditorContents ("spl").replaceCharacter (',', '.').getFloatValue(); chosen == 1 && v > 0)
        {
            safe->processor.hissing = false;
            safe->processor.sitAt (v);
        }
        safe->box->setVisible (false);
    }));
}

void MeterEditor::ask()
{
    box = std::make_unique<juce::AlertWindow> ("Loudness goal", "In LUFS, from -40 to -5", juce::MessageBoxIconType::NoIcon, this);
    box->addTextEditor ("lufs", juce::String ((float) processor.view ("own", -140) / 10, 1));
    box->addButton ("Set", 1, juce::KeyPress (juce::KeyPress::returnKey));
    box->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    box->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<MeterEditor> (this)] (int chosen)
    {
        if (safe == nullptr || safe->box == nullptr) return;
        if (const float v = safe->box->getTextEditorContents ("lufs").getFloatValue(); chosen == 1 && v < 0)
        {
            safe->processor.show ("own", juce::roundToInt (juce::jlimit (-40.0f, -5.0f, v) * 10));
            safe->processor.show ("goal", MeterProcessor::own);
        }
        safe->box->setVisible (false);
    }));
}

// Report

Paperwork MeterEditor::report (std::vector<Piece> pieces, const juce::String& title)
{
    Paperwork r;
    r.title = title;
    r.pieces = std::move (pieces);
    r.zone = zone (processor, shelf);
    r.target = tone.target();
    const int music = processor.view ("target", 0);
    const auto plain = [] (const juce::String& name) { return name == "R&B" ? name : name.toLowerCase(); };
    r.music = plain (openwork::meter::spans[(size_t) openwork::meter::broad (music)].name);
    r.tone = plain (openwork::eq::styles[(size_t) juce::jlimit (0, (int) openwork::eq::styles.size() - 1, music)].name);
    r.compares = processor.view ("compares", 1) != 0;
    return r;
}

void MeterEditor::reportMenu()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&skin);
    press.offer (m);
    m.addSeparator();
    m.addItem ("Compare with other music", true, processor.view ("compares", 1) != 0, [this] { processor.show ("compares", 1 - processor.view ("compares", 1)); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (paper));
}
