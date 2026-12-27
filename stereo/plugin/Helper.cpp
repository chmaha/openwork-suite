#include "Editor.h"
#include "Numbers.h"
#include <juce_audio_formats/juce_audio_formats.h>

using namespace openwork::stereo;
using openwork::Listen;

static constexpr double least = 5;

Helper::Helper (StereoProcessor& p, Skin& skin) : juce::Thread ("Openwork recording"), processor (p), a ((size_t) Tap::size), b (a.size())
{
    setLookAndFeel (&skin);
    for (auto* t : { &ear, &second, &browse, &use, &close }) addAndMakeVisible (t);
    for (auto* t : { &ear, &second, &use }) t->setColour (juce::TextButton::buttonOnColourId, Skin::glass (3));
    ear.onClick = [this] { listen (hears == track ? idle : track); };
    second.onClick = [this] { listen (hears == recording ? idle : recording); };
    second.setTooltip ("Play the recording through this track while this is on");
    use.onClick = [this] { apply(); };
    close.onClick = [this] { turnTo (nothing); };
    browse.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Open a recording", juce::File (processor.library.settings.get ("folder")), "*.wav;*.flac;*.mp3;*.aif;*.aiff;*.ogg");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe = SafePointer<Helper> (this)] (const juce::FileChooser& c)
        {
            const auto f = c.getResult();
            if (safe == nullptr || f == juce::File()) return;
            safe->processor.library.settings.set ("folder", f.getParentDirectory().getFullPathName());
            safe->open (f);
        });
    };
    setVisible (false);
}

Helper::~Helper()
{
    stopThread (10000);
    setLookAndFeel (nullptr);
}

void Helper::turnTo (Task t)
{
    if (hears != idle) listen (idle);
    now = t;
    trouble = {};
    applied = false;
    setVisible (t != nothing);
    if (t != nothing) { refresh(); resized(); repaint(); toFront (false); }
    if (changed) changed();
}

void Helper::listen (int which)
{
    if (which == idle)
    {
        const int was = std::exchange (hears, (int) idle);
        trouble = {};
        const double heard = now == line ? timing.seconds() : was == recording ? other.seconds() : own.seconds();
        if (heard < least) trouble = "Not enough sound came in. Play at least five seconds";
        else if (now == line) { found = timing.result(); heardLine = true; }
        else if (was == recording) { wanted = other.width(); name = "the recording you played"; heardOther = true; }
        else
        {
            wide = own.width();
            loss = losses (wide);
            heardOwn = true;
        }
        refresh();
        return;
    }
    if (now != line && processor.pick ("hear") != 0) processor.put ("hear", 0);
    trouble = {};
    applied = false;
    hears = which;
    if (now == line) { timing.begin (processor.rate()); heardLine = false; from = processor.before.written(); }
    else if (which == recording) { other.begin (processor.rate()); heardOther = false; from = processor.before.written(); }
    else
    {
        own.begin (processor.rate());
        heardOwn = false;
        drawnOver = processor.curve();
        widthThen = processor.value ("width");
        from = processor.middles.written();
    }
    refresh();
}

void Helper::advance()
{
    if (now == nothing) return;
    arrive();
    if (hears != idle)
    {
        const bool input = now == line || hears == recording;
        const auto &m = input ? processor.before : processor.middles, &s = input ? processor.beforeWide : processor.sideways;
        const int end = juce::jmin (m.written(), s.written()), count = juce::jmin (Tap::size / 2, (end - from) & 0x3fffffff);
        if (count > 0)
        {
            for (int i = 0; i < count; ++i) { a[(size_t) i] = m.at (end - count + i); b[(size_t) i] = s.at (end - count + i); }
            from = end;
            if (now == line) timing.add (a.data(), b.data(), count);
            else (hears == recording ? other : own).add (a.data(), b.data(), count);
        }
        if (hears == track && now != line && (! (processor.curve() == drawnOver) || processor.value ("width") != widthThen))
        {
            own.begin (processor.rate());
            drawnOver = processor.curve();
            widthThen = processor.value ("width");
        }
    }
    refresh();
}

// A recording from a file

void Helper::open (const juce::File& f)
{
    if (now != match) turnTo (match);
    if (hears != idle) listen (idle);
    stopThread (10000);
    {
        const std::lock_guard lock (desk);
        finished = {};
    }
    file = f;
    trouble = {};
    applied = false;
    startThread (juce::Thread::Priority::low);
    refresh();
}

void Helper::run()
{
    Finished f;
    f.any = true;
    f.name = file.getFileNameWithoutExtension();
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const std::unique_ptr<juce::AudioFormatReader> in (formats.createReaderFor (file));
    if (in != nullptr && in->sampleRate >= 8000 && in->sampleRate <= 400000 && in->numChannels >= 2)
    {
        Listen ears;
        ears.begin (in->sampleRate);
        juce::AudioBuffer<float> part (2, 65536);
        std::vector<float> m ((size_t) part.getNumSamples()), s (m.size());
        const auto count = juce::jmin (in->lengthInSamples, (juce::int64) (20 * 60 * in->sampleRate));
        for (juce::int64 at = 0; at < count; at += part.getNumSamples())
        {
            if (threadShouldExit()) return;
            const int n = (int) juce::jmin ((juce::int64) part.getNumSamples(), count - at);
            in->read (&part, 0, n, at, true, true);
            const float *l = part.getReadPointer (0), *r = part.getReadPointer (1);
            for (int i = 0; i < n; ++i) { m[(size_t) i] = (l[i] + r[i]) / 2; s[(size_t) i] = (l[i] - r[i]) / 2; }
            ears.add (m.data(), s.data(), n);
        }
        if (ears.seconds() >= least) { f.good = true; f.wide = ears.width(); }
    }
    const std::lock_guard lock (desk);
    finished = f;
}

void Helper::arrive()
{
    Finished f;
    {
        const std::lock_guard lock (desk);
        std::swap (f, finished);
    }
    if (! f.any) return;
    if (! f.good) { trouble = "This file cannot be used. It needs two channels and at least five seconds of sound"; return; }
    wanted = f.wide;
    name = f.name;
    heardOther = true;
}

// Words and the one change

juce::String Helper::result() const
{
    if (trouble.isNotEmpty()) return trouble;
    const auto seconds = [this] { return fixed (now == line ? timing.seconds() : hears == recording ? other.seconds() : own.seconds(), 0) + " s"; };
    if (hears == recording) return "Listening to the recording: " + seconds();
    if (hears == track) return "Listening: " + seconds() + ". A typical part of the song is best";
    if (now == match)
    {
        if (applied) return "Done. The curve is yours to change";
        if (isThreadRunning()) return "Reading " + file.getFileName() + "...";
        if (! heardOther) return "First choose a recording you like. Drop it here, or play it through this track";
        if (! heardOwn) return "Got " + name + ". Now play this track and press Listen";
        return "Both are known. This draws a curve with a few points, never more than 6 dB away from where it is now";
    }
    if (now == check)
    {
        if (applied) return "Done. Listen again to see what is left";
        if (! heardOwn) return "Looks for what would get lost when both sides are added. Play the loudest part and press Listen";
        if (! loss.any()) return "Nothing stands out. This works in mono";
        return "In mono, the range from " + Controls::write ((float) loss.from, 0, "Hz") + " to " + Controls::write ((float) loss.to, 0, "Hz") + " would lose up to " + fixed (loss.most, 1) + " dB. A gentler curve there would bring that down to about 2 dB";
    }
    if (applied) return "Done. This is one correction for the whole track";
    if (! heardLine) return "Finds out whether one side is late or reversed, as with two microphones or a wrong cable. Play the track and press Listen";
    if (! found.sure) return "The two sides have too little in common to be sure. Nothing should be changed";
    const double ms = std::abs (found.samples) / processor.rate() * 1000;
    const bool late = std::abs (found.samples) >= 0.5;
    if (! late && ! found.reversed) return "Both sides are in line already";
    return (late ? "The " + juce::String (found.samples > 0 ? "right" : "left") + " side is " + fixed (ms, 2) + " ms late" : juce::String ("Both sides arrive together")) + (found.reversed ? (late ? ", and one side is reversed" : ", but one side is reversed") : juce::String());
}

void Helper::refresh()
{
    const bool found_ = found.sure && (std::abs (found.samples) >= 0.5 || found.reversed);
    ear.setButtonText (hears == track ? "Stop" : now == match ? "Listen to this track" : "Listen");
    ear.setToggleState (hears == track, juce::dontSendNotification);
    second.setButtonText (hears == recording ? "Stop" : "Play it here");
    second.setToggleState (hears == recording, juce::dontSendNotification);
    use.setButtonText (now == match ? "Draw the curve" : now == check ? "Use the gentler curve" : "Correct it");
    use.setEnabled (hears == idle && ! applied && (now == match ? heardOwn && heardOther && ! isThreadRunning() : now == check ? heardOwn && loss.any() : heardLine && found_));
    use.setToggleState (use.isEnabled(), juce::dontSendNotification);
    browse.setVisible (now == match);
    second.setVisible (now == match);
    say (result());
}

void Helper::apply()
{
    if (! use.isEnabled()) return;
    processor.undo.beginNewTransaction();
    if (now == line)
    {
        const double sign = processor.on ("swap") ? -1 : 1;
        processor.put ("delay", (float) juce::jlimit (-20.0, 20.0, std::abs (found.samples) < 0.5 ? 0.0 : -sign * found.samples / processor.rate() * 1000));
        if (found.reversed) processor.put ("flipr", processor.on ("flipl") ? 0 : 1);
        heardLine = false;
    }
    else
    {
        processor.draw (now == match ? toward (drawnOver, wide, wanted) : gentler (drawnOver, wide));
        heardOwn = false;
    }
    applied = true;
    refresh();
}

void Helper::resized()
{
    auto r = getLocalBounds().reduced (16, 14);
    close.setBounds (r.withHeight (26).removeFromRight (26));
    auto row = r.removeFromBottom (32);
    if (now == match)
    {
        use.setBounds (row.removeFromRight (row.getWidth() / 2 - 4));
        ear.setBounds (row.withTrimmedRight (4));
        r.removeFromBottom (8);
        row = r.removeFromBottom (32);
        second.setBounds (row.removeFromRight (row.getWidth() / 2 - 4));
        browse.setBounds (row.withTrimmedRight (4));
        return;
    }
    use.setBounds (row.removeFromRight (row.getWidth() * 3 / 5));
    ear.setBounds (row.withTrimmedRight (8));
}

void Helper::paint (juce::Graphics& g)
{
    const auto all = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff171a2b));
    g.fillRoundedRectangle (all, 10);
    g.setColour (Skin::rim.brighter (0.25f));
    g.drawRoundedRectangle (all.reduced (0.5f), 10, 1);
    auto r = getLocalBounds().reduced (16, 14);
    g.setColour (Skin::ivory);
    g.setFont (Skin::font (15, Skin::bold));
    g.drawText (now == match ? "Match how wide a recording is" : now == check ? "Mono check" : "Line up left and right", r.removeFromTop (24), juce::Justification::centredLeft);
    r.removeFromTop (6);
    r.removeFromBottom (now == match ? 78 : 38);
    g.setColour (Skin::muted);
    juce::AttributedString s;
    s.append (words, Skin::font (13.5f), Skin::muted);
    s.setLineSpacing (3);
    s.draw (g, r.toFloat());
}
