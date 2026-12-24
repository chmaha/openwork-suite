#include "Editor.h"
#include <juce_audio_formats/juce_audio_formats.h>

using openwork::Listen;

// Recordings

Shelf::Shelf (MeterProcessor& p) : processor (p)
{
    for (const auto& line : juce::StringArray::fromLines (processor.tree.state.getProperty ("view_recordings").toString()))
    {
        const auto fields = juce::StringArray::fromTokens (line, "|", "");
        const auto numbers = juce::StringArray::fromTokens (fields[2], ",", "");
        if (fields.size() < 4 || numbers.size() != Listen::points) continue;
        Record r { fields[3], fields[0].getFloatValue(), fields[1].getFloatValue(), {} };
        for (int i = 0; i < Listen::points; ++i) r.curve[(size_t) i] = juce::jlimit (-300.0f, 100.0f, numbers[i].getFloatValue());
        if (records.size() < 8) records.push_back (r);
    }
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
            r.dynamics = meter->middle;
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
        if (processor.view ("goal", 1) == MeterProcessor::mine) processor.show ("goal", 1);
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
    processor.tree.state.setProperty ("view_recordings", all.joinIntoString ("\n"), nullptr);
}

// Goals

Zone zone (MeterProcessor& p, const Shelf& shelf)
{
    Zone z;
    const int g = p.view ("goal", 1);
    if (g == MeterProcessor::mine && ! shelf.records.empty())
    {
        z = { 100, -100, 100, -100, 0, 0, true, true };
        for (const auto& r : shelf.records)
        {
            z.low = juce::jmin (z.low, r.loudness - 1);
            z.high = juce::jmax (z.high, r.loudness + 1);
            z.least = juce::jmin (z.least, r.dynamics - 1);
            z.most = juce::jmax (z.most, r.dynamics + 1);
        }
        z.middle = (z.low + z.high) / 2;
        return z;
    }
    if (g <= 0 || g > MeterProcessor::own) return z;
    const float at = g == MeterProcessor::own ? (float) p.view ("own", -140) / 10 : goals[(size_t) g].loudness, slack = g == MeterProcessor::own ? 1 : goals[(size_t) g].slack;
    return { at - slack, at + slack, 8, 22, g == MeterProcessor::own ? -1 : goals[(size_t) g].peak, at, true, false };
}

// Editor

MeterEditor::MeterEditor (MeterProcessor& p)
    : Frame (p, "Loudness, dynamics and balance at a glance. It never changes the sound", { "Loudness", "Balance" }, {}, false, false),
      shelf (p), map (p, shelf), numbers (p, shelf), tone (p, shelf), processor (p)
{
    levels.setVisible (false);
    for (auto* c : std::initializer_list<juce::Component*> { &map, &numbers, &tone, &restart, &pause, &history, &goal, &aim, &ways[0], &ways[1], &ways[2], &mono }) addAndMakeVisible (c);
    for (auto* t : { &pause, &history, &ways[0], &ways[1], &ways[2], &mono }) t->setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
    restart.setTooltip ("Forget what was heard and start again");
    pause.setTooltip ("Keep the numbers as they are while the music goes on");
    history.setTooltip ("Show how loudness moved since the last restart");
    goal.setTooltip ("What you are aiming for. You can also drop recordings on the window");
    aim.setTooltip ("The kind of music to compare with");
    mono.setTooltip ("Shows what is lost when both sides play through one speaker");
    restart.onClick = [&p] { p.restartMeters(); };
    pause.onClick = [&p] { p.pause (! p.paused()); };
    history.onClick = [&p] { p.show ("history", 1 - p.view ("history", 0)); };
    mono.onClick = [&p] { p.show ("mono", 1 - p.view ("mono", 1)); };
    goal.onClick = [this] { goalMenu(); };
    aim.onClick = [this] { targetMenu(); };
    for (int i = 0; i < 3; ++i) ways[i].onClick = [&p, i] { p.show ("way", i); };
    map.setTooltip ("Left to right is how lively the music is, bottom to top how loud. The ring is everything so far, the dots are the last minutes");
    bare = true;
    slim = { 400, 560 };
    begin (1220, 720, 960, 600);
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
}

void MeterEditor::follow()
{
    if (shelf.collect()) { shelf.shown = 0; repaint(); }
    if (shelf.message.isNotEmpty() && ++shelf.shown > 160) { shelf.message = {}; tone.repaint(); }
    const int g = processor.view ("goal", 1);
    const auto z = zone (processor, shelf);
    goal.setButtonText (g == MeterProcessor::mine && ! shelf.records.empty() ? "Goal: my recordings (" + juce::String (shelf.records.size()) + ")" : ! z.any ? juce::String ("Goal: none") : "Goal: " + juce::String (g == MeterProcessor::own ? "own" : goals[(size_t) g].name) + ", " + juce::String (z.middle, z.middle == std::round (z.middle) ? 0 : 1) + " LUFS");
    aim.setButtonText ("Target: " + tone.targetName());
    pause.setToggleState (processor.paused(), juce::dontSendNotification);
    history.setToggleState (processor.view ("history", 0) != 0, juce::dontSendNotification);
    mono.setToggleState (processor.view ("mono", 1) != 0, juce::dontSendNotification);
    for (int i = 0; i < 3; ++i) ways[i].setToggleState (processor.view ("way", 0) == i, juce::dontSendNotification);
    if (tone.isVisible() != balances()) resized();
}

bool MeterEditor::arrange (juce::Rectangle<int> area)
{
    const bool small = compact(), second = balances();
    dock = area.removeFromBottom (54);
    strip = {};
    notes.setVisible (false);
    map.setVisible (! small && ! second);
    numbers.setVisible (! second);
    tone.setVisible (second);
    for (auto* p : pages) p->setVisible (! small);
    history.setVisible (! small && ! second);
    goal.setVisible (! second);
    aim.setVisible (second);
    mono.setVisible (second);
    for (auto& w : ways) w.setVisible (second);
    auto row = dock.reduced (16, 11);
    const auto left = [&] (juce::Component& c, int wide) { c.setBounds (row.removeFromLeft (wide)); row.removeFromLeft (6); };
    if (! small)
    {
        for (auto* p : pages) left (*p, 92);
        row.removeFromLeft (14);
    }
    left (restart, 76);
    left (pause, 68);
    if (! small && ! second) left (history, 78);
    if (second)
    {
        row.removeFromLeft (14);
        for (auto& w : ways) left (w, 78);
        left (mono, 92);
        aim.setBounds (row.removeFromRight (juce::jmin (row.getWidth(), 300)));
    }
    else goal.setBounds (small ? row : row.removeFromRight (juce::jmin (row.getWidth(), 300)));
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
    const int now = processor.view ("goal", 1);
    for (int i = 0; i < (int) goals.size(); ++i)
        m.addItem (juce::String (goals[(size_t) i].name) + (i > 0 ? ", " + juce::String (juce::roundToInt (goals[(size_t) i].loudness)) + " LUFS" : ""), true, now == i, [this, i] { processor.show ("goal", i); });
    m.addItem ("Own...", true, now == MeterProcessor::own, [this] { ask(); });
    m.addItem ("My recordings", ! shelf.records.empty(), now == MeterProcessor::mine, [this] { processor.show ("goal", MeterProcessor::mine); });
    filesMenu (m);
    m.addSeparator();
    m.addItem ("Restart when playback starts", true, processor.restartsWithPlayback(), [this] { processor.restartWithPlayback (! processor.restartsWithPlayback()); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (goal));
}

void MeterEditor::targetMenu()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&skin);
    const int now = processor.view ("target", 0);
    juce::String group;
    for (int i = 0; i < (int) openwork::eq::styles.size(); ++i)
    {
        const auto& s = openwork::eq::styles[(size_t) i];
        if (std::exchange (group, s.group) != s.group) m.addSectionHeader (s.group);
        m.addItem (s.name, true, now == i, [this, i] { processor.show ("target", i); });
    }
    m.addSectionHeader ("Yours");
    m.addItem ("My recordings", ! shelf.records.empty(), now == -1, [this] { processor.show ("target", -1); });
    filesMenu (m);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (aim));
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
