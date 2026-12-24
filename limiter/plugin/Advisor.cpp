#include "Advisor.h"
#include "Dynamics.h"
#include <juce_audio_formats/juce_audio_formats.h>

using namespace openwork::limiter;

static constexpr double goalValues[] { 14, 11, 8.5, 6.5 };

Advisor::Advisor (LimiterProcessor& p, Skin& skin) : processor (p)
{
    setLookAndFeel (&skin);
    setTitle ("Smart gain");
    const char* help[] { "Keeps nearly all of the peaks: classical, jazz, acoustic", "Livelier than most releases", "As dense as much modern music", "Very dense. Expect to hear the limiter", "As lively as the recordings you add" };
    for (int i = 0; i < 5; ++i)
    {
        addAndMakeVisible (goals[i]);
        goals[i].setTooltip (help[i]);
        goals[i].setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
        goals[i].onClick = [this, i] { i == own && records.empty() ? menu() : choose (i); };
    }
    for (auto* t : { &ear, &more, &apply, &close }) addAndMakeVisible (t);
    ear.setTooltip ("Play the loudest part while this is on. A minute is plenty");
    more.setTooltip ("Add or remove recordings to compare with. You can also drop files on the window");
    apply.setTooltip ("Sets Gain to the marked value. Undo takes it back");
    ear.onClick = [this] { listen (! processor.caught.listening()); };
    more.onClick = [this] { menu(); };
    apply.onClick = [this] { keep(); };
    recall();
    choose (goal);
}

Advisor::~Advisor()
{
    quit = true;
    ++turn;
    processor.caught.listen (false);
    pool.removeAllJobs (true, 10000);
    setLookAndFeel (nullptr);
}

// Listening

void Advisor::listen (bool on)
{
    message = {};
    processor.caught.listen (on);
    if (on)
    {
        ++turn;
        waiting = 0;
        curve.clear();
        sound = nullptr;
        repaint();
        return;
    }
    auto taken = std::make_shared<std::vector<float>> (processor.caught.take());
    float top = 0;
    for (float v : *taken) top = juce::jmax (top, std::abs (v));
    rate = processor.rate();
    if ((double) taken->size() / 2 < 5 * rate) message = "Listen for at least five seconds.";
    else if (top < 1e-4f) message = "Nothing but silence came in.";
    else sound = std::move (taken);
    begin();
}

void Advisor::begin()
{
    ++turn;
    waiting = 0;
    curve.clear();
    moved = false;
    if (sound == nullptr) return;
    const auto s = processor.settings();
    const int mine = turn;
    waiting = steps;
    curve.assign (steps, {});
    for (int i = 0; i < steps; ++i)
        pool.addJob ([this, i, s, mine, from = sound, hz = rate]
        {
            if (turn != mine) return;
            const auto o = forecast (*from, hz, s, i * apart, quit);
            const std::lock_guard lock (desk);
            if (turn == mine) arrived.push_back ({ i, o });
        });
    repaint();
}

void Advisor::advance()
{
    if (processor.caught.listening())
    {
        ear.setButtonText ("Stop, " + juce::String ((int) processor.caught.seconds()) + " s");
        if (processor.caught.seconds() >= Catch::longest) listen (false);
        repaint();
    }
    else ear.setButtonText (sound != nullptr ? "Listen again" : "Listen");
    ear.setToggleState (processor.caught.listening(), juce::dontSendNotification);
    collect();
    auto s = processor.settings();
    juce::String stages;
    for (const char* id : { "order", "limit", "comp", "high", "clip" }) stages << "/" << processor.pick (id);
    if (s.limit && (s.share > 0 || s.apart)) for (const char* id : { "limitbands", "limitfocus", "limitsides", "limitedge1", "limitedge2", "limitedge3", "limitedge4" }) stages << "/" << juce::String (processor.value (id), 1);
    if (s.body.on) for (const char* id : { "compway", "compdrive", "compat", "compratio", "compattack", "comprelease", "compmix", "compsides" }) stages << "/" << juce::String (processor.value (id), 2);
    if (s.highs.on) for (const char* id : { "highway", "highat", "highrange", "highhertz", "highmix", "highsides" }) stages << "/" << juce::String (processor.value (id), 2);
    if (s.clip) for (const char* id : { "clipway", "clipat", "clipsoft", "clipedge", "clipdrive", "clipmix", "clipsides" }) stages << "/" << juce::String (processor.value (id), 2);
    const auto now = juce::String (s.ceiling, 3) + juce::String (s.look, 3) + "/" + juce::String (s.attack, 2) + "/" + juce::String (s.release, 2) + "/" + juce::String (s.linkFast, 3) + juce::String (s.linkSlow, 3) + (s.steady ? "s" : "") + (s.truePeak ? "t" : "") + juce::String (processor.pick ("style")) + stages;
    if (now != shape) { shape = now; quiet = 10; }
    else if (quiet > 0 && --quiet == 0 && sound != nullptr) begin();
    apply.setEnabled (sound != nullptr && waiting == 0 && ! curve.empty());
    goals[own].setButtonText (records.empty() ? "My recordings" : "My recordings (" + juce::String (records.size()) + ")");
}

void Advisor::collect()
{
    std::vector<std::pair<int, Outcome>> some;
    std::vector<std::pair<Record, bool>> files;
    {
        const std::lock_guard lock (desk);
        some.swap (arrived);
        files.swap (finished);
    }
    for (const auto& [i, o] : some)
    {
        if (i >= (int) curve.size() || waiting == 0) continue;
        curve[(size_t) i] = o;
        if (--waiting == 0) aim();
    }
    for (const auto& [r, good] : files)
    {
        --pending;
        if (! good) { message = "Could not use " + r.name + "."; continue; }
        if (records.size() == 8) records.erase (records.begin());
        records.push_back (r);
        store();
        choose (own);
    }
    if (! some.empty() || ! files.empty()) repaint();
}

// Goals

double Advisor::wanted() const
{
    if (goal < own) return goalValues[goal];
    double sum = 0;
    for (const auto& r : records) sum += r.dynamics;
    return records.empty() ? goalValues[1] : sum / (double) records.size();
}

void Advisor::choose (int g)
{
    goal = g;
    processor.show ("goal", g);
    for (int i = 0; i < 5; ++i) goals[i].setToggleState (i == g, juce::dontSendNotification);
    moved = false;
    aim();
}

void Advisor::aim()
{
    if (waiting == 0 && ! moved && ! curve.empty()) pick = std::round (gainFor (curve, wanted()) * 10) / 10;
    repaint();
}

void Advisor::mouseDown (const juce::MouseEvent& e)
{
    const auto area = graph();
    if (curve.empty() || waiting > 0 || ! area.expanded (12, 0).contains (e.position)) return;
    pick = juce::jlimit (0.0, (steps - 1) * apart, std::round ((e.position.x - area.getX()) / area.getWidth() * (steps - 1) * apart * 10) / 10);
    moved = true;
    repaint();
}

void Advisor::keep()
{
    if (curve.empty() || waiting > 0) return;
    auto* gain = processor.tree.getParameter ("gain");
    processor.tree.copyState();
    processor.undo.beginNewTransaction();
    gain->beginChangeGesture();
    gain->setValueNotifyingHost (gain->convertTo0to1 ((float) pick));
    gain->endChangeGesture();
    processor.tree.copyState();
    processor.restartMeters();
}

// Recordings

void Advisor::add (const juce::StringArray& files)
{
    message = {};
    for (const auto& f : files)
        if (readable (f)) read (juce::File (f));
    repaint();
}

void Advisor::read (const juce::File& file)
{
    ++pending;
    pool.addJob ([this, file]
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        Record r { file.getFileNameWithoutExtension() };
        if (const std::unique_ptr<juce::AudioFormatReader> in (formats.createReaderFor (file)); in != nullptr && in->numChannels > 0)
        {
            const auto meter = std::make_unique<openwork::Dynamics>();
            meter->prepare (in->sampleRate);
            constexpr int block = 16384;
            juce::AudioBuffer<float> b (2, block);
            juce::AudioBuffer<double> d (2, block);
            for (juce::int64 from = 0; from < in->lengthInSamples && ! quit; from += block)
            {
                const int n = (int) std::min<juce::int64> (block, in->lengthInSamples - from);
                in->read (&b, 0, n, from, true, true);
                if (in->numChannels == 1) b.copyFrom (1, 0, b, 0, 0, n);
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < n; ++i) d.setSample (c, i, b.getSample (c, i));
                meter->process (d.getArrayOfReadPointers(), 2, n);
            }
            r.loudness = meter->loud.whole;
            r.dynamics = meter->middle;
        }
        const std::lock_guard lock (desk);
        finished.push_back ({ r, r.dynamics > 0 });
    });
}

void Advisor::store()
{
    juce::StringArray all;
    for (const auto& r : records) all.add (juce::String (r.loudness, 2) + "|" + juce::String (r.dynamics, 2) + "|" + r.name.removeCharacters ("\n"));
    processor.tree.state.setProperty ("view_recordings", all.joinIntoString ("\n"), nullptr);
}

void Advisor::recall()
{
    for (const auto& line : juce::StringArray::fromLines (processor.tree.state.getProperty ("view_recordings").toString()))
        if (const auto name = line.fromFirstOccurrenceOf ("|", false, false).fromFirstOccurrenceOf ("|", false, false); name.isNotEmpty())
            records.push_back ({ name, line.getFloatValue(), line.fromFirstOccurrenceOf ("|", false, false).getFloatValue() });
    goal = juce::jlimit (0, records.empty() ? own - 1 : own, processor.view ("goal", 1));
}

void Advisor::menu()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&getLookAndFeel());
    m.addItem ("Add recordings...", [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Add recordings", juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems, [this] (const juce::FileChooser& c)
        {
            juce::StringArray all;
            for (const auto& f : c.getResults()) all.add (f.getFullPathName());
            add (all);
        });
    });
    if (! records.empty()) m.addSectionHeader ("Click one to remove it");
    for (size_t i = 0; i < records.size(); ++i)
        m.addItem (records[i].name.substring (0, 40) + "   " + juce::String (records[i].dynamics, 1) + " dB, " + juce::String (records[i].loudness, 1) + " LUFS", [this, i]
        {
            if (i < records.size()) records.erase (records.begin() + (std::ptrdiff_t) i);
            store();
            choose (records.empty() ? 1 : goal);
        });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (more));
}

// Drawing

void Advisor::resized()
{
    auto side = getLocalBounds().removeFromRight (270).reduced (16, 14);
    auto top = side.removeFromTop (30);
    close.setBounds (top.removeFromRight (62));
    side.removeFromTop (8);
    ear.setBounds (side.removeFromTop (32));
    side.removeFromTop (30);
    for (int row = 0; row < 2; ++row)
    {
        auto line = side.removeFromTop (30);
        side.removeFromTop (6);
        const int half = (line.getWidth() - 6) / 2;
        goals[2 * row].setBounds (line.removeFromLeft (half));
        goals[2 * row + 1].setBounds (line.removeFromRight (half));
    }
    auto line = side.removeFromTop (30);
    more.setBounds (line.removeFromRight (64));
    line.removeFromRight (6);
    goals[own].setBounds (line);
    apply.setBounds (getLocalBounds().removeFromRight (270).reduced (16, 14).removeFromBottom (32));
}

void Advisor::paint (juce::Graphics& g)
{
    g.fillAll (Skin::night);
    auto panel = getLocalBounds().removeFromRight (270);
    g.setColour (Skin::panel);
    g.fillRect (panel);
    g.setColour (Skin::rim);
    g.fillRect (panel.withWidth (1));
    auto side = panel.reduced (16, 14);
    g.setColour (Skin::ivory);
    g.setFont (Skin::font (15, Skin::bold));
    g.drawText ("Smart gain", side.removeFromTop (30), juce::Justification::centredLeft);
    side.removeFromTop (44);
    g.setColour (Skin::muted);
    g.setFont (Skin::font (12.5f));
    g.drawText ("How much life should remain", side.removeFromTop (22), juce::Justification::centredLeft);
    side.removeFromTop (110);

    const auto area = graph();
    const double widest = (steps - 1) * apart;
    const auto x = [&] (double gain) { return area.getX() + (float) (gain / widest) * area.getWidth(); };
    const auto alive = [&] (double d) { return juce::jmap ((float) juce::jlimit (4.0, 20.0, d), 4.0f, 20.0f, area.getBottom(), area.getY()); };
    const auto loud = [&] (double l) { return juce::jmap ((float) juce::jlimit (-36.0, -4.0, l), -36.0f, -4.0f, area.getBottom(), area.getY()); };
    const auto mint = Skin::glass (3), amber = Skin::glass (0);
    g.setFont (Skin::font (12));
    for (int i = 0; i <= 8; ++i)
    {
        const float y = area.getBottom() - area.getHeight() * (float) i / 8;
        g.setColour (Skin::rim.withAlpha (0.5f));
        g.fillRect (area.getX(), y, area.getWidth(), 1.0f);
        g.setColour (mint);
        g.drawText (juce::String (4 + 2 * i), juce::Rectangle<float> (area.getX() - 40, y - 8, 32, 16), juce::Justification::centredRight);
        g.setColour (amber);
        g.drawText (juce::String (-36 + 4 * i), juce::Rectangle<float> (area.getRight() + 8, y - 8, 36, 16), juce::Justification::centredLeft);
    }
    for (int i = 0; i <= (int) widest; i += 2)
    {
        g.setColour (Skin::rim.withAlpha (0.5f));
        g.fillRect (x (i), area.getY(), 1.0f, area.getHeight());
        g.setColour (Skin::faint);
        g.drawText (juce::String (i), juce::Rectangle<float> (x (i) - 16, area.getBottom() + 6, 32, 16), juce::Justification::centred);
    }
    g.setColour (Skin::muted);
    g.drawText ("Gain, dB", juce::Rectangle<float> (area.getX(), area.getBottom() + 22, area.getWidth(), 16), juce::Justification::centred);
    g.setColour (mint);
    g.drawText ("Dynamics, dB", juce::Rectangle<float> (area.getX() - 40, area.getY() - 32, 140, 16), juce::Justification::left);
    g.setColour (amber);
    g.drawText ("Loudness, LUFS", juce::Rectangle<float> (area.getRight() - 100, area.getY() - 32, 144, 16), juce::Justification::right);
    g.setColour (mint.withAlpha (0.12f));
    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (area.getX(), alive (wanted() + 0.5), area.getRight(), alive (wanted() - 0.5)));

    const bool ready = ! curve.empty() && waiting == 0;
    juce::String text = message;
    if (text.isEmpty() && ! ready) text = processor.caught.listening() ? "Listening. Play the loudest part." : waiting > 0 ? "Trying every Gain: " + juce::String ((int) curve.size() - waiting) + " of " + juce::String (curve.size()) : pending > 0 ? "Reading your recordings" : "Press Listen, then play the loudest part.";
    if (ready)
    {
        juce::Path a, b;
        for (size_t i = 0; i < curve.size(); ++i)
        {
            const float px = x (curve[i].gain), da = alive (curve[i].dynamics), lb = loud (curve[i].loudness);
            i == 0 ? a.startNewSubPath (px, da) : a.lineTo (px, da);
            i == 0 ? b.startNewSubPath (px, lb) : b.lineTo (px, lb);
        }
        g.setColour (amber);
        g.strokePath (b, juce::PathStrokeType (2, juce::PathStrokeType::curved));
        g.setColour (mint);
        g.strokePath (a, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved));
        const auto o = outcome();
        g.setColour (Skin::ivory);
        const float dashes[] { 5, 5 };
        g.drawDashedLine ({ x (pick), area.getY(), x (pick), area.getBottom() }, dashes, 2, 1.4f);
        for (const auto& [y, tint] : { std::pair { alive (o.dynamics), mint }, std::pair { loud (o.loudness), amber } })
        {
            g.setColour (tint);
            g.fillEllipse (juce::Rectangle<float> (12, 12).withCentre ({ x (pick), y }));
        }
        const auto line = [&] (const juce::String& name, const juce::String& value, const char* unit, float size)
        {
            auto r = side.removeFromTop (juce::roundToInt (size) + 9);
            g.setColour (Skin::muted);
            g.setFont (Skin::font (13));
            g.drawText (name, r, juce::Justification::centredLeft);
            g.setColour (Skin::faint);
            g.setFont (Skin::font (12));
            g.drawText (unit, r.removeFromRight (36), juce::Justification::centredRight);
            g.setColour (Skin::ivory);
            g.setFont (Skin::font (size, size > 24 ? Skin::medium : Skin::light));
            g.drawText (value, r, juce::Justification::centredRight);
        };
        side.removeFromTop (6);
        line ("Gain", "+" + juce::String (pick, 1), "dB", 27);
        line ("Loudness will be", juce::String (o.loudness, 1), "LUFS", 20);
        line ("Dynamics will be", juce::String (o.dynamics, 1), "dB", 20);
        line ("Most reduction", juce::String (o.reduction > 0.05 ? -o.reduction : 0.0, 1), "dB", 20);
        const double start = curve.front().dynamics;
        text = ! moved && start - 0.3 < wanted() ? "Your music is already denser than this goal. This is as loud as it gets without losing more." : ! moved && pick >= widest ? "Still livelier than the goal at the highest Gain shown." : o.loudness > -13 ? "Louder than most streaming services play it. They will turn it down." : juce::String();
        g.setColour (Skin::muted);
        g.setFont (Skin::font (12.5f));
        g.drawFittedText (text, side.withTrimmedTop (6).withTrimmedBottom (40), juce::Justification::topLeft, 4, 1.0f);
        return;
    }
    g.setColour (Skin::muted);
    g.setFont (Skin::font (20, Skin::light));
    g.drawFittedText (text, area.toNearestInt().reduced (20), juce::Justification::centred, 2);
}
