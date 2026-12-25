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
    for (auto* t : { &ear, &more, &apply, &close, &down, &up }) addAndMakeVisible (t);
    const char* about[] { "Finds the Gain for the life you want to keep", "Plays the same part through all eight styles", "Plays the same part with fast and slow recovery", "Plays the same part with more and more clipping before the limiter" };
    for (int i = 0; i < 4; ++i)
    {
        addAndMakeVisible (tabs[i]);
        tabs[i].setTooltip (about[i]);
        tabs[i].setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
        tabs[i].onClick = [this, i] { turnTo ((Page) i); };
    }
    down.setTooltip ("Compare at a lower loudness");
    up.setTooltip ("Compare at a higher loudness, where the differences grow");
    down.onClick = [this] { louder (-1); };
    up.onClick = [this] { louder (1); };
    ear.setTooltip ("Play the loudest part while this is on. A minute is plenty");
    more.setTooltip ("Add or remove recordings to compare with. You can also drop files on the window");
    apply.setTooltip ("Sets Gain to the marked value. Undo takes it back");
    ear.onClick = [this] { listen (! processor.caught.listening()); };
    more.onClick = [this] { menu(); };
    apply.onClick = [this] { keep(); };
    recall();
    choose (goal);
    turnTo (Page::gain);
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
        level = 1;
        row.clear();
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
    waiting = testing = 0;
    basis = {};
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
            const auto o = forecast (*from, hz, s, i * apart, [this, mine] { return quit || turn != mine; });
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
    if (page != Page::gain && sound != nullptr && ! heardOnce() && waiting == 0) begin();
    if (page != Page::gain)
    {
        if (heardOnce() && level > 0)
        {
            attacks = std::make_shared<const Attacks> (Attacks::of (*sound, rate));
            level = juce::jlimit (-40.0, 0.0, std::round (between (curve, processor.value ("gain")).loudness));
        }
        if (heardOnce() && level <= 0)
        {
            const auto now = described (page) + "/" + juce::String (level, 1);
            if (now != basis) { basis = now; due = true; calm = row.empty() ? 1 : 10; }
            else if (due && --calm <= 0) test();
        }
        return;
    }
    const auto now = described (Page::gain);
    if (now != shape) { shape = now; quiet = 10; }
    else if (quiet > 0 && --quiet == 0 && sound != nullptr) begin();
    apply.setEnabled (sound != nullptr && waiting == 0 && ! curve.empty());
    goals[own].setButtonText (records.empty() ? "My recordings" : "My recordings (" + juce::String (records.size()) + ")");
}

// Everything that a page's results depend on

juce::String Advisor::described (Page of) const
{
    auto s = processor.settings();
    juce::String stages;
    for (const char* id : { "order", "limit", "comp", "high" }) stages << "/" << processor.pick (id);
    if (of == Page::clipper) s.clip = true;
    else stages << "/" << processor.pick ("clip");
    if (s.limit && (s.share > 0 || s.apart)) for (const char* id : { "limitbands", "limitfocus", "limitsides", "limitedge1", "limitedge2", "limitedge3", "limitedge4" }) stages << "/" << juce::String (processor.value (id), 1);
    if (s.body.on) for (const char* id : { "compway", "compdrive", "compat", "compratio", "compattack", "comprelease", "compmix", "compsides" }) stages << "/" << juce::String (processor.value (id), 2);
    if (s.highs.on) for (const char* id : { "highway", "highat", "highrange", "highhertz", "highmix", "highsides" }) stages << "/" << juce::String (processor.value (id), 2);
    if (s.clip && of != Page::clipper) stages << "/" << juce::String (processor.value ("clipat"), 2);
    if (s.clip) for (const char* id : { "clipway", "clipsoft", "clipedge", "clipdrive", "clipmix", "clipsides" }) stages << "/" << juce::String (processor.value (id), 2);
    return juce::String ((int) of) + "/" + juce::String (s.ceiling, 3) + juce::String (s.look, 3) + "/" + juce::String (s.attack, 2) + "/" + (of == Page::release ? "" : juce::String (s.release, 2)) + "/" + juce::String (s.linkFast, 3) + juce::String (s.linkSlow, 3) + (s.steady ? "s" : "") + (s.truePeak ? "t" : "") + (s.automatic ? "a" : "") + (of == Page::style ? juce::String() : juce::String (processor.pick ("style"))) + stages;
}

// The same part through every choice, at one loudness

void Advisor::turnTo (Page to)
{
    if (testing > 0) { ++turn; testing = 0; }
    page = to;
    row.clear();
    before.clear();
    basis = {};
    for (int i = 0; i < 4; ++i) tabs[i].setToggleState (i == (int) to, juce::dontSendNotification);
    for (auto& g : goals) g.setVisible (to == Page::gain);
    more.setVisible (to == Page::gain);
    apply.setVisible (to == Page::gain);
    down.setVisible (to != Page::gain);
    up.setVisible (to != Page::gain);
    message = {};
    repaint();
}

void Advisor::louder (double by)
{
    if (level > 0) return;
    level = juce::jlimit (-40.0, 0.0, level + by);
    repaint();
}

juce::String Advisor::obstacle() const
{
    const auto s = processor.settings();
    if (page != Page::clipper && ! s.limit) return "The limiter stage is switched off, so there is nothing to compare.";
    const auto spot = [&] (Kind k) { return std::find (s.order.begin(), s.order.end(), k); };
    if (page == Page::clipper && s.limit && spot (Kind::clipper) > spot (Kind::limiter)) return "The clipper comes after the limiter, where there is nothing left to clip. Drag it before the limiter to compare.";
    if (attacks != nullptr && attacks->moments.empty()) return "This part has too few clear attacks to compare.";
    return {};
}

void Advisor::arrange()
{
    row.clear();
    const auto add = [this] (juce::String name, std::vector<std::pair<juce::String, float>> values) { row.push_back ({ std::move (name), std::move (values), {} }); };
    if (page == Page::style)
        for (size_t i = 0; i < styles.size(); ++i) add (styles[i].name, { { "style", (float) i } });
    const auto with = [] (std::vector<float> all, float mine, bool falling)
    {
        if (std::none_of (all.begin(), all.end(), [mine] (float v) { return std::abs (v - mine) < 0.05f; })) all.push_back (mine);
        std::sort (all.begin(), all.end());
        if (falling) std::reverse (all.begin(), all.end());
        return all;
    };
    if (page == Page::release)
        for (float v : with ({ 10, 40, 100, 227, 500, 1000 }, processor.value ("release"), false)) add (v >= 1000 ? juce::String (v / 1000, v == 1000 ? 0 : 1) + " s" : juce::String (v, std::abs (v - std::round (v)) < 0.05f ? 0 : 1) + " ms", { { "release", v } });
    if (page != Page::clipper) return;
    add ("Off", { { "clip", 0 } });
    for (float v : with ({ 1, 2, 3, 4 }, processor.on ("clip") ? processor.value ("clipat") : 1, true)) add (juce::String (v > 0 ? "+" : "") + juce::String (v, std::abs (v - std::round (v)) < 0.05f ? 0 : 1) + " dB", { { "clip", 1 }, { "clipat", v } });
}

void Advisor::test()
{
    due = false;
    ++turn;
    testing = 0;
    arrange();
    repaint();
    if (obstacle().isNotEmpty()) return;
    const int mine = turn;
    const double start = processor.value ("gain");
    testing = (int) row.size();
    for (int i = 0; i < (int) row.size(); ++i)
    {
        auto s = processor.settings();
        for (const auto& [id, v] : row[(size_t) i].values)
        {
            if (id == "style") s.style = styles[(size_t) v].style;
            if (id == "release") s.release = v;
            if (id == "clip") s.clip = v > 0;
            if (id == "clipat") s.clipAt = v;
        }
        pool.addJob ([this, i, s, mine, start, from = sound, hz = rate, aim = level, marks = attacks]
        {
            const auto stop = [this, mine] { return quit || turn != mine; };
            if (stop()) return;
            const auto t = matched (*from, hz, s, aim, start, *marks, stop);
            const std::lock_guard lock (desk);
            if (turn == mine) tested.push_back ({ i, t });
        });
    }
}

int Advisor::current() const
{
    for (size_t i = 0; i < row.size(); ++i)
    {
        bool same = true;
        for (const auto& [id, v] : row[i].values) same = same && std::abs (processor.value (id) - v) < 0.05f;
        if (same) return (int) i;
    }
    return -1;
}

void Advisor::set (const std::vector<std::pair<juce::String, float>>& values)
{
    processor.tree.copyState();
    processor.undo.beginNewTransaction();
    for (const auto& [id, v] : values)
    {
        auto* p = processor.tree.getParameter (id);
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (v));
        p->endChangeGesture();
    }
    processor.tree.copyState();
    processor.restartMeters();
    repaint();
}

void Advisor::take (int which)
{
    if (testing > 0 || which < 0 || which >= (int) row.size() || ! row[(size_t) which].result.reached) return;
    if (which == current() && ! before.empty()) return set (std::exchange (before, {}));
    if (before.empty())
        for (const char* id : { "gain", "style", "release", "clip", "clipat" }) before.push_back ({ id, processor.value (id) });
    auto values = row[(size_t) which].values;
    values.push_back ({ "gain", (float) row[(size_t) which].result.gain });
    set (values);
}

float Advisor::across (int i) const
{
    const auto a = graph();
    return a.getX() + a.getWidth() * ((float) i + 0.5f) / (float) juce::jmax (1, (int) row.size());
}

void Advisor::collect()
{
    std::vector<std::pair<int, Outcome>> some;
    std::vector<std::pair<Record, bool>> files;
    std::vector<std::pair<int, Trial>> trials;
    {
        const std::lock_guard lock (desk);
        some.swap (arrived);
        files.swap (finished);
        trials.swap (tested);
    }
    for (const auto& [i, t] : trials)
    {
        if (testing == 0 || i >= (int) row.size()) continue;
        row[(size_t) i].result = t;
        --testing;
        repaint();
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
    if (page != Page::gain)
    {
        if (row.empty() || ! area.expanded (0, 40).contains (e.position)) return;
        return take ((int) ((e.position.x - area.getX()) / area.getWidth() * (float) row.size()));
    }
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

void Advisor::paintTries (juce::Graphics& g, juce::Rectangle<int> side)
{
    const auto area = graph();
    g.setColour (Skin::muted);
    g.setFont (Skin::font (12.5f));
    g.drawText ("Everything at the same loudness", side.removeFromTop (22), juce::Justification::centredLeft);
    side.removeFromTop (44);
    auto text = obstacle();
    const int here = current(), all = (int) row.size();
    if (text.isEmpty() && (! heardOnce() || row.empty() || testing > 0))
        text = processor.caught.listening() ? "Listening. Play the loudest part." : message.isNotEmpty() ? message : sound == nullptr ? "Press Listen, then play the loudest part." : testing > 0 ? "Trying " + juce::String (all - testing + 1) + " of " + juce::String (all) : "Getting ready";
    const auto line = [&] (const juce::String& name, const juce::String& value)
    {
        auto r = side.removeFromTop (28);
        g.setColour (Skin::muted);
        g.setFont (Skin::font (13));
        g.drawText (name, r, juce::Justification::centredLeft);
        g.setColour (Skin::ivory);
        g.setFont (Skin::font (17, Skin::light));
        g.drawText (value, r, juce::Justification::centredRight);
    };
    if (level <= 0) line ("All brought to", juce::String (level, 0) + " LUFS");
    if (text.isNotEmpty())
    {
        g.setColour (Skin::muted);
        g.setFont (Skin::font (20, Skin::light));
        g.drawFittedText (text, area.toNearestInt().reduced (20), juce::Justification::centred, 3);
        return;
    }
    double low = 100, high = 0;
    int best = -1, reached = 0;
    for (int i = 0; i < all; ++i)
    {
        const auto& r = row[(size_t) i].result;
        if (! r.reached) continue;
        ++reached;
        low = std::min (low, r.punch);
        if (r.punch > high) { high = r.punch; best = i; }
    }
    if (high - low < 1) best = -1;
    const double top = std::min (100.0, std::ceil ((high + 1) / 5) * 5), floor = std::max (0.0, std::min (top - 20, std::floor ((low - 2) / 5) * 5));
    const auto y = [&] (double v) { return juce::jmap ((float) v, (float) floor, (float) top, area.getBottom(), area.getY()); };
    g.setFont (Skin::font (12));
    for (int i = 0; i <= 4; ++i)
    {
        const double v = floor + (top - floor) * i / 4;
        g.setColour (Skin::rim.withAlpha (0.5f));
        g.fillRect (area.getX(), y (v), area.getWidth(), 1.0f);
        g.setColour (Skin::faint);
        g.drawText (juce::String (juce::roundToInt (v)) + " %", juce::Rectangle<float> (area.getX() - 46, y (v) - 8, 40, 16), juce::Justification::centredRight);
    }
    g.setColour (Skin::muted);
    g.drawText ("Punch kept", juce::Rectangle<float> (area.getX() - 40, area.getY() - 28, 200, 16), juce::Justification::left);
    for (int i = 0; i < all; ++i)
    {
        const auto& t = row[(size_t) i];
        const float x = across (i), at = t.result.reached ? y (t.result.punch) : area.getBottom();
        const auto tint = i == best ? Skin::glass (3) : i == here ? Skin::glass (4) : Skin::glass (0);
        if (t.result.reached)
        {
            g.setColour (i == here ? tint : Skin::rim);
            g.drawLine (x, area.getBottom(), x, at, 2);
            g.setColour (tint);
            const float size = i == best || i == here ? 18.0f : 14.0f;
            g.fillEllipse (juce::Rectangle<float> (size, size).withCentre ({ x, at }));
            g.setFont (Skin::font (12.5f));
            g.setColour (Skin::ivory);
            g.drawText (juce::String (juce::roundToInt (t.result.punch)) + " %" + (i == here ? ", now" : ""), juce::Rectangle<float> (90, 16).withCentre ({ x, at - 20 }), juce::Justification::centred);
        }
        else
        {
            g.setColour (Skin::faint);
            g.setFont (Skin::font (12));
            g.drawFittedText ("Cannot get this loud", juce::Rectangle<float> (74, 34).withCentre ({ x, at - 24 }).toNearestInt(), juce::Justification::centred, 2);
        }
        g.setColour (i == here ? Skin::ivory : Skin::muted);
        g.setFont (Skin::font (13, i == here ? Skin::bold : Skin::medium));
        g.drawText (t.name, juce::Rectangle<float> (90, 18).withCentre ({ x, area.getBottom() + 18 }), juce::Justification::centred);
    }
    line ("Kept most punch", best < 0 ? "No clear winner" : row[(size_t) best].name);
    line ("Now", here < 0 ? "Something else" : row[(size_t) here].name);
    if (here >= 0 && row[(size_t) here].result.reached) line ("Gain for this", "+" + juce::String (row[(size_t) here].result.gain, 1) + " dB");
    side.removeFromTop (8);
    g.setColour (Skin::muted);
    g.setFont (Skin::font (12.5f));
    const auto words = reached == 0 ? juce::String ("Nothing gets this loud, or this quiet. Try another loudness.") : best < 0 ? juce::String ("Hardly any difference here. Press Louder to make the limiter work harder.") : "Click a dot to take that setting with its Gain. Click it again to go back. " + juce::String (page == Page::clipper ? "This counts attacks only. Clipping also adds distortion, so listen for it." : "This counts attacks only, not distortion, so let your ears decide.");
    g.drawFittedText (words, side, juce::Justification::topLeft, 6, 1.0f);
}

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
    down.setBounds (goals[0].getBounds());
    up.setBounds (goals[1].getBounds());
    auto head = getLocalBounds().withTrimmedRight (270).reduced (16, 14).removeFromTop (30);
    for (auto& t : tabs) { t.setBounds (head.removeFromLeft (90)); head.removeFromLeft (6); }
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
    g.drawText (page == Page::gain ? "Smart gain" : page == Page::style ? "Try each style" : page == Page::release ? "Try each release" : "Try the clipper", side.removeFromTop (30), juce::Justification::centredLeft);
    side.removeFromTop (44);
    if (page != Page::gain) return paintTries (g, side);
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
