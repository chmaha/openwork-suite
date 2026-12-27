#include "Pace.h"
#include "Bench.h"
#include "Surround.h"
#include "Advisor.h"
#include "Rack.h"
#include "Editor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <fstream>
#include <memory>
#include <vector>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const Aside aside;
    bool good = true;
    const auto check = [&] (const char* name, bool ok) { good = good && ok; std::printf ("%-4s %s\n", ok ? "ok" : "FAIL", name); };
    std::unique_ptr<juce::AudioProcessor> made (createPluginFilter());
    auto& p = dynamic_cast<LimiterProcessor&> (*made);
    check ("numbers are short", tidy (p));
    const auto set = [] (LimiterProcessor& to, const char* id, float v) { auto* q = to.tree.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
    p.prepareToPlay (48000, 512);
    check ("latency is reported", p.getLatencySamples() == 384);
    juce::Random random (3);
    juce::AudioBuffer<float> buffer (2, 512);
    juce::MidiBuffer midi;
    int clock = 0;
    float most = 0;
    const auto play = [&] (int blocks)
    {
        most = 0;
        for (int k = 0; k < blocks; ++k)
        {
            for (int i = 0; i < 512; ++i, ++clock)
            {
                const float beat = std::exp (-(float) (clock % 16000) / 2500), v = (random.nextFloat() - 0.5f) * (0.15f + 1.1f * beat) + 0.3f * std::sin ((float) clock * 0.012f);
                for (int c = 0; c < 2; ++c) buffer.setSample (c, i, v);
            }
            p.processBlock (buffer, midi);
            most = juce::jmax (most, buffer.getMagnitude (0, 512));
        }
    };
    set (p, "gain", 9);
    play (400);
    check ("output stays under the ceiling", most <= 0.8914f && most > 0.7f);
    check ("loudness and reduction are shown", p.loudOut.whole > -30 && p.deepest > 3 && p.trace.written() > 500);

    set (p, "bits", 5);
    play (20);
    bool grid = true;
    for (int i = 0; i < 512; ++i) grid = grid && std::abs (buffer.getSample (0, i) * 32768 - std::round (buffer.getSample (0, i) * 32768)) < 1e-3f;
    check ("16-bit dither lands on 16-bit values", grid);
    set (p, "bits", 0);
    set (p, "offset", 1);
    play (100);
    check ("DC filter keeps the output sound", most > 0.7f && most <= 0.8914f);
    set (p, "offset", 0);
    set (p, "bits", 0);

    bool under = true;
    for (int over : { 1, 2, 3, 0 })
    {
        set (p, "over", (float) over);
        play (100);
        under = under && most > 0.7f && most <= 0.8914f;
    }
    check ("oversampling keeps the output under the ceiling", under);
    {
        std::unique_ptr<juce::AudioProcessor> other (createPluginFilter());
        auto& q = dynamic_cast<LimiterProcessor&> (*other);
        auto wide = q.getBusesLayout();
        wide.inputBuses.getReference (1) = juce::AudioChannelSet::stereo();
        const bool takes = q.setBusesLayout (wide);
        q.prepareToPlay (48000, 512);
        juce::AudioBuffer<float> four (4, 512);
        const auto level = [&]
        {
            float top = 0;
            for (int k = 0; k < 60; ++k)
            {
                for (int i = 0; i < 512; ++i)
                {
                    const float s = std::sin ((float) (k * 512 + i) * 0.13f);
                    for (int c = 0; c < 4; ++c) four.setSample (c, i, (c < 2 ? 0.1f : 1.7f) * s);
                }
                q.processBlock (four, midi);
                if (k > 40) top = juce::jmax (top, four.getMagnitude (0, 0, 512));
            }
            return top;
        };
        const float off = level();
        set (q, "trigger", 1);
        const float down = level();
        std::printf ("     sidechain off %.3f, on %.3f\n", off, down);
        check ("the sidechain input turns the sound down, if asked", takes && std::abs (off - 0.1f) < 0.002f && std::abs (down - 0.1f * 0.8913f / 1.7f) < 0.003f);
    }

    set (p, "bypass", 1);
    play (4);
    std::vector<float> in;
    for (int k = 0; k < 4; ++k)
    {
        for (int i = 0; i < 512; ++i) { const float v = random.nextFloat() - 0.5f; in.push_back (v); buffer.setSample (0, i, v); buffer.setSample (1, i, v); }
        p.processBlock (buffer, midi);
    }
    float off = 0;
    for (int i = 0; i < 512; ++i) off = juce::jmax (off, std::abs (buffer.getSample (0, i) - in[(size_t) (1536 + i - 384)]));
    check ("bypass passes the input unchanged, only delayed", off == 0);
    set (p, "bypass", 0);
    {
        std::unique_ptr<juce::AudioProcessor> other (createPluginFilter());
        auto& q = dynamic_cast<LimiterProcessor&> (*other);
        q.prepareToPlay (48000, 512);
        q.bypassEvenly (true);
        juce::AudioBuffer<float> two (2, 512);
        int at = 0;
        const auto heard = [&]
        {
            float top = 0;
            for (int k = 0; k < 400; ++k)
            {
                for (int i = 0; i < 512; ++i, ++at)
                    for (int c = 0; c < 2; ++c) two.setSample (c, i, 0.1f * (float) std::sin (2 * juce::MathConstants<double>::pi * 1000 * (at % 48000) / 48000));
                q.processBlock (two, midi);
                if (k > 380) top = juce::jmax (top, two.getMagnitude (0, 0, 512));
            }
            return juce::Decibels::gainToDecibels (top);
        };
        set (q, "gain", 9);
        const float on = heard();
        set (q, "bypass", 1);
        const float even = heard();
        std::printf ("     limiter +9 dB: %.2f dB, bypassed at equal loudness %.2f dB\n", on, even);
        check ("bypass at equal loudness matches the limiter", std::abs (on + 11) < 0.1f && std::abs (on - even) < 0.1f);
    }

    std::unique_ptr<juce::AudioProcessorEditor> window (p.createEditor());
    auto& editor = dynamic_cast<LimiterEditor&> (*window);
    auto& d = editor.display;
    const auto event = [&] (float y) { const auto now = juce::Time::getCurrentTime(); return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), { 200, y }, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, &d, &d, now, { 200, y }, now, 1, true); };
    d.mouseDown (event (d.place (-1)));
    d.mouseDrag (event (d.place (-6)));
    d.mouseUp (event (d.place (-6)));
    check ("dragging the line moves the ceiling", std::abs (p.value ("ceiling") + 6) < 0.06f);
    set (p, "ceiling", -1);
    set (p, "gain", 0);
    p.aimFor (-14);
    const auto listenTo = [&] (int blocks, float size)
    {
        for (int k = 0; k < blocks; ++k)
        {
            for (int i = 0; i < 512; ++i, ++clock)
                for (int c = 0; c < 2; ++c) buffer.setSample (c, i, size * std::sin ((float) clock * 0.13f));
            p.processBlock (buffer, midi);
        }
    };
    p.restartMeters();
    listenTo (600, 0.05f);
    p.match();
    listenTo (600, 0.05f);
    check ("match reaches the loudness target", std::abs (p.loudnessNow() + 14) < 0.15f && p.value ("gain") > 5);
    set (p, "unity", 1);
    listenTo (100, 0.05f);
    p.restartMeters();
    listenTo (600, 0.05f);
    check ("the target allows for unity gain", std::abs (p.loudnessNow() + 14) < 0.15f && p.loudOut.whole < -18);
    check ("meters show the real level while unity gain is on", std::abs (p.real (p.loudOut.recent) + 14) < 0.2f && p.trace.at (p.trace.written() - 1).out > 0.1f && std::abs (p.trace.at (p.trace.written() - 1).loud + 14) < 0.3f);
    set (p, "unity", 0);
    listenTo (300, 0.05f);
    editor.tick();
    {
        bool ordered = true;
        for (int kind : { 60, 48, 32, 16, 120, 114, 112 })
        {
            ordered = ordered && std::abs (Meters::height (kind, 0) - 1) < 0.001f;
            float last = 2;
            for (const auto& [db, text] : Meters::ticks (kind)) { const float h = Meters::height (kind, db); ordered = ordered && h >= 0 && h < last; last = h; }
        }
        check ("every output scale starts at full scale and falls evenly", ordered && std::abs (Meters::height (16, -5) - 0.5f) < 0.001f && Meters::ticks (114).size() == 9);
    }
    {
        p.aimFor (-20);
        const auto clickRow = [&] (int row)
        {
            const auto at = editor.meters.row (row).getCentre().toFloat();
            const auto time = juce::Time::getCurrentTime();
            editor.meters.mouseDown ({ juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, &editor.meters, &editor.meters, time, at, time, 1, false });
        };
        clickRow (1);
        clickRow (2);
        check ("clicking short term or momentary leaves the target alone", p.loudnessTarget() == -20);
        clickRow (0);
        check ("clicking integrated makes it the target", std::abs (p.loudnessTarget() - p.loudOut.whole) < 0.06f && p.loudnessTarget() != -20);
        {
            const float gain = p.value ("gain");
            set (p, "gain", 0);
            p.aimFor (-20);
            p.restartMeters();
            listenTo (600, 0.05f);
            const float plain = p.loudnessNow();
            check ("a target within reach is not called missed", plain < -20 && p.missed() == 0);
            p.aimFor (-35);
            check ("a target below Gain 0 is called too loud", std::abs (p.missed() - (plain + 35)) < 0.06f);
            set (p, "gain", 4);
            p.restartMeters();
            listenTo (600, 0.05f);
            p.match();
            check ("match stops at 0 dB and still says how much is left", p.value ("gain") == 0 && p.loudnessNow() <= -70 && std::abs (p.missed() - (plain + 35)) < 0.1f);
            check ("match waits for new sound before it moves Gain again", ! p.canMatch());
            editor.tick();
            if (argc > 1)
            {
                juce::File shot (juce::File::getCurrentWorkingDirectory().getChildFile ("missed.png"));
                shot.deleteFile();
                juce::FileOutputStream out (shot);
                juce::PNGImageFormat().writeImageToStream (editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.5f), out);
            }
            p.aimFor (-20);
            check ("another target clears it", p.missed() == 0);
            p.restartMeters();
            listenTo (600, 0.0004f);
            p.aimFor (-5);
            check ("a target above the highest Gain is called too quiet", p.missed() < -1);
            set (p, "gain", gain);
            p.restartMeters();
            listenTo (300, 0.05f);
        }
        struct Head : juce::AudioPlayHead { bool on = false; juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setIsPlaying (on); return i; } } head;
        p.setPlayHead (&head);
        listenTo (100, 0.05f);
        const float kept = p.loudOut.seconds;
        p.restartWithPlayback (true);
        listenTo (10, 0.05f);
        const bool waits = p.loudOut.seconds >= kept;
        head.on = true;
        listenTo (60, 0.05f);
        check ("the reading restarts when playback starts, if asked", waits && p.loudOut.seconds < 1);
        p.restartWithPlayback (false);
        p.setPlayHead (nullptr);
        p.aimFor (-14);
    }
    check ("loudness history is kept", std::abs (p.trace.at (p.trace.written() - 1).loud - p.loudOut.recent) < 0.5f);
    set (p, "gain", 9);
    listenTo (40, 0.05f);
    listenTo (1, 0.9f);
    const int burst = p.trace.written();
    listenTo (60, 0.05f);
    editor.tick();
    const auto click = [&] (float x) { const auto now = juce::Time::getCurrentTime(); d.mouseDown ({ juce::Desktop::getInstance().getMainMouseSource(), { x, d.place (-20) }, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, &d, &d, now, { x, d.place (-20) }, now, 1, false }); };
    click (d.across (burst) + 3);
    const bool found = std::abs (d.marked() - burst) <= 4 && p.trace.at (d.marked()).in > 2;
    click (d.across (d.marked()));
    check ("clicking reads the nearest peak, clicking again clears it", found && d.marked() < 0);
    p.chooseSide (1);
    set (p, "gain", 2);
    p.chooseSide (0);
    check ("A and B keep their own settings", std::abs (p.value ("gain") - 9) < 0.01f);
    p.undo.undo();
    const bool other = p.side() == 1 && std::abs (p.value ("gain") - 2) < 0.01f;
    p.undo.redo();
    check ("switching between A and B can be undone", other && p.side() == 0 && std::abs (p.value ("gain") - 9) < 0.01f);
    {
        const auto kept = juce::File::createTempFile ("openwork");
        editor.library.save (kept);
        p.aimFor (-9);
        editor.library.load (1);
        const float before = p.value ("gain");
        editor.library.load (kept);
        const bool opened = std::abs (p.value ("gain") - 9) < 0.01f;
        p.undo.undo();
        check ("opening a saved preset can be undone", opened && std::abs (p.value ("gain") - before) < 0.01f && editor.library.name() == editor.library.factory()[1]);
        check ("presets leave the loudness target alone", p.loudnessTarget() == -9);
        kept.deleteFile();
    }
    const auto names = editor.library.factory();
    bool loaded = true;
    for (int i = 0; i < names.size(); ++i) { editor.library.load (i); loaded = loaded && editor.library.name() == names[i] && ! editor.library.edited(); }
    editor.library.load (0);
    set (p, "gain", 3);
    check ("presets load and show edits", loaded && editor.library.edited());

    {
        Story story;
        std::vector<Moment> back;
        for (int i = 0; i < 20000; ++i) story.add ({ i == 7777 ? 0.9f : 0.1f, 0.1f, i == 15001 ? 6.0f : 0.0f, -20 });
        const int per = story.read (back);
        bool right = per == 8 && back.size() == 2500 && back[7777 / 8].in == 0.9f && back[15001 / 8].down == 6;
        int loudest = 0;
        for (const auto& m : back) loudest += m.in > 0.5f || m.down > 1;
        story.restart();
        story.add ({ 0.2f, 0.2f, 0, -20 });
        check ("the whole-session record keeps every peak in place, and restarts", right && loudest == 2 && story.read (back) == 1 && back.size() == 1);

        set (p, "gain", 0);
        set (p, "fast", 0);
        set (p, "slow", 0);
        listenTo (100, 0.05f);
        p.cut (0);
        p.cut (1);
        for (int k = 0; k < 40; ++k)
        {
            for (int i = 0; i < 512; ++i, ++clock) { buffer.setSample (0, i, 1.7f * std::sin ((float) clock * 0.13f)); buffer.setSample (1, i, 0.05f * std::sin ((float) clock * 0.13f)); }
            p.processBlock (buffer, midi);
        }
        const float left = p.cut (0), right2 = p.cut (1);
        std::printf ("     reduction left %.2f, right %.2f dB\n", left, right2);
        check ("reduction is shown for each channel", left > 5 && left < 7 && right2 < 0.05f);
        set (p, "fast", 75);
        set (p, "slow", 100);

        p.restartMeters();
        for (int k = 0; k < 6; ++k) { listenTo (60, 0.05f); listenTo (2, 1.6f); }
        listenTo (60, 0.05f);
        for (int k = 0; k < 30; ++k) editor.tick (0.1);
        const int near = d.labels();
        p.show ("seconds", 0);
        editor.tick();
        const int far = d.labels();
        click (300);
        const bool reads = d.marked() > 0 && std::abs (d.across (d.marked()) - 300) < 8;
        click (300);
        p.show ("marks", 0);
        editor.tick();
        std::printf ("     %d labels in ten seconds, %d in all\n", near, far);
        check ("the biggest reductions are labelled, unless switched off", near >= 3 && near <= 7 && far >= 3 && d.labels() == 0);
        check ("the whole-session view can be read with a click", reads && d.marked() < 0);
        p.show ("marks", 1);
        p.show ("seconds", 10);
        p.show ("depth", 18);
        editor.tick();
        d.mouseDown (event (d.place (-1)));
        d.mouseDrag (event (d.place (-9)));
        d.mouseUp (event (d.place (-9)));
        check ("the ceiling follows the mouse on another scale", std::abs (p.value ("ceiling") + 9) < 0.06f);
        set (p, "ceiling", -1);
        p.show ("depth", 36);
        const auto usual = editor.getBounds();
        editor.setCompact (true);
        const bool less = ! d.isVisible() && editor.getWidth() < usual.getWidth() && editor.getHeight() < usual.getHeight();
        bool apart = true;
        const auto spots = editor.spots();
        for (size_t i = 0; i < spots.size(); ++i)
        {
            apart = apart && editor.getLocalBounds().contains (spots[i].second) && ! spots[i].second.intersects (editor.meters.getBounds());
            for (size_t k = i + 1; k < spots.size(); ++k) apart = apart && ! spots[i].second.intersects (spots[k].second);
        }
        check ("the compact window keeps every control, none overlapping", less && apart && spots.size() >= 14);
        if (argc > 1)
        {
            juce::File file (juce::File::getCurrentWorkingDirectory().getChildFile ("compact.png"));
            file.deleteFile();
            juce::FileOutputStream out (file);
            juce::PNGImageFormat().writeImageToStream (editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.5f), out);
        }
        editor.setCompact (false);
        check ("and the graph comes back", d.isVisible() && editor.getWidth() >= 1000);
        set (p, "gain", 3);
    }

    {
        auto& a = editor.helper();
        const auto settle = [&] { for (int k = 0; k < 3000; ++k) { juce::Thread::sleep (10); editor.tick(); if (! a.working()) break; } };
        const auto music = [&] (int i) { const float beat = std::exp (-(float) (i % 24000) / 3000); return 0.09f * std::sin ((float) i * 0.031f) + 0.05f * std::sin ((float) i * 0.13f) + 0.42f * beat * std::sin ((float) i * 0.012f); };
        const auto send = [&] (int blocks)
        {
            for (int k = 0; k < blocks; ++k)
            {
                for (int i = 0; i < 512; ++i, ++clock)
                    for (int c = 0; c < 2; ++c) buffer.setSample (c, i, music (clock));
                p.processBlock (buffer, midi);
            }
        };
        set (p, "gain", 0);
        set (p, "ceiling", -1);
        editor.advise (true);
        check ("the smart view takes the place of the graph", ! d.isVisible() && a.isVisible() && a.outcome().loudness < -99);
        a.listen (true);
        send (200);
        a.listen (false);
        editor.tick();
        check ("two seconds are not enough to judge", ! a.working() && a.results().empty());
        a.listen (true);
        clock = 0;
        send (1500);
        const double heard = p.caught.seconds();
        a.listen (false);
        settle();
        const auto& all = a.results();
        bool falls = all.size() == 11;
        for (size_t i = 1; i < all.size(); ++i) falls = falls && all[i].dynamics <= all[i - 1].dynamics + 0.05 && all[i].loudness > all[i - 1].loudness;
        check ("more Gain is louder and less lively", std::abs (heard - 16) < 0.1 && falls);
        const auto told = a.outcome();
        const float kept = p.value ("gain");
        a.keep();
        set (p, "unity", 0);
        const float now = p.value ("gain");
        send (100);
        p.restartMeters();
        clock = 0;
        send (1500);
        std::printf ("     Gain %.1f: told %.2f LUFS and -%.1f dB, came out %.2f and -%.1f\n", told.gain, told.loudness, told.reduction, p.loudOut.whole.load(), p.deepest.load());
        check ("the forecast is what comes out", now > 0.5f && std::abs (now - told.gain) < 0.06 && std::abs (told.loudness - p.loudOut.whole) < 0.15 && std::abs (told.reduction - p.deepest) < 0.3);
        p.undo.undo();
        check ("Set Gain can be undone", std::abs (p.value ("gain") - kept) < 0.01f);
        a.choose (3);
        const double loudest = a.outcome().gain;
        a.choose (0);
        check ("a livelier goal asks for less Gain", a.outcome().gain < loudest);
        const double first = a.results()[8].loudness;
        set (p, "ceiling", -6);
        for (int k = 0; k < 12; ++k) editor.tick();
        settle();
        check ("changing the Ceiling works it out again", a.results().size() == 11 && a.results()[8].loudness < first - 1);
        set (p, "ceiling", -1);

        const auto file = juce::File::createTempFile (".wav");
        {
            juce::AudioBuffer<float> song (2, 480000);
            for (int i = 0; i < song.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) song.setSample (c, i, music (i));
            std::unique_ptr<juce::OutputStream> to = file.createOutputStream();
            juce::WavAudioFormat wav;
            const auto writer = wav.createWriterFor (to, juce::AudioFormatWriterOptions{}.withSampleRate (48000).withNumChannels (2).withBitsPerSample (24));
            writer->writeFromAudioSampleBuffer (song, 0, song.getNumSamples());
        }
        const auto broken = juce::File::createTempFile (".wav");
        broken.replaceWithText ("not music");
        a.add ({ file.getFullPathName(), broken.getFullPathName() });
        for (int k = 0; k < 12; ++k) editor.tick();
        settle();
        check ("a recording becomes the goal, a broken file does not", a.recordings() == 1 && a.outcome().gain < loudest);
        {
            const auto wait = [&] { for (int k = 0; k < 6000; ++k) { editor.tick(); if (! a.trying()) break; juce::Thread::sleep (5); } };
            const auto drums = [&] (int i) { const int in = i % 12000; return 0.05f * std::sin ((float) i * 0.031f) + 0.6f * std::exp (-(float) in / 900) * std::sin ((float) in * 0.05f) + 0.15f * std::exp (-(float) in / 200) * std::sin ((float) in * 0.9f); };
            set (p, "gain", 0);
            set (p, "style", 0);
            a.listen (true);
            for (int k = 0; k < 800; ++k)
            {
                for (int i = 0; i < 512; ++i) for (int c = 0; c < 2; ++c) buffer.setSample (c, i, drums (k * 512 + i));
                p.processBlock (buffer, midi);
            }
            a.listen (false);
            settle();
            set (p, "gain", 12);
            a.turnTo (Advisor::Page::style);
            wait();
            const auto even = [&]
            {
                int reached = 0;
                for (const auto& t : a.tries())
                {
                    if (! t.result.reached) continue;
                    ++reached;
                    if (std::abs (t.result.loudness - a.target()) > 0.101 || t.result.punch < 0 || t.result.punch > 110) return 0;
                }
                return reached;
            };
            for (const auto& t : a.tries()) std::printf ("     %s: %.1f dB, %.2f LUFS, %.1f %%\n", t.name.toRawUTF8(), t.result.gain, t.result.loudness, t.result.punch);
            check ("eight styles are tried at one loudness", a.tries().size() == 8 && even() >= 6 && a.current() == 0);
            check ("trying sets nothing", std::abs (p.value ("gain") - 12) < 0.01f && p.pick ("style") == 0);
            if (argc > 1)
            {
                juce::File shot (juce::File::getCurrentWorkingDirectory().getChildFile ("styles.png"));
                shot.deleteFile();
                juce::FileOutputStream out (shot);
                juce::PNGImageFormat().writeImageToStream (editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.5f), out);
            }
            a.take (4);
            const auto bold = a.tries()[4].result;
            check ("a click takes the style and its Gain", bold.reached && p.pick ("style") == 4 && std::abs (p.value ("gain") - bold.gain) < 0.06);
            for (int k = 0; k < 14; ++k) editor.tick();
            check ("and nothing has to be worked out again", ! a.trying() && a.current() == 4);
            p.undo.undo();
            check ("one undo takes both back", p.pick ("style") == 0 && std::abs (p.value ("gain") - 12) < 0.01f);
            a.take (4);
            a.take (2);
            a.take (2);
            check ("a second click goes back to how it was", p.pick ("style") == 0 && std::abs (p.value ("gain") - 12) < 0.01f);
            const double at = a.target();
            a.louder (-2);
            for (int k = 0; k < 14; ++k) editor.tick();
            wait();
            check ("a lower loudness needs less Gain", std::abs (a.target() - at + 2) < 1e-9 && even() >= 6 && a.tries()[4].result.gain < bold.gain - 1);
            a.turnTo (Advisor::Page::release);
            wait();
            check ("six releases are tried", a.tries().size() == 6 && even() == 6 && a.current() == 3);
            const auto was = p.order();
            using K = openwork::limiter::Kind;
            p.arrange ({ K::compressor, K::limiter, K::high, K::clipper });
            a.turnTo (Advisor::Page::clipper);
            wait();
            check ("a clipper behind the limiter is not compared", a.tries().size() == 5 && even() == 0);
            p.arrange ({ K::compressor, K::clipper, K::limiter, K::high });
            for (int k = 0; k < 14; ++k) editor.tick();
            wait();
            const auto& c = a.tries();
            check ("more clipping leaves the limiter less to do", c.size() == 5 && even() == 5 && a.current() == 0 && c[4].result.punch > c[0].result.punch + 1 && c[3].result.punch > c[1].result.punch);
            p.arrange (was);
            a.turnTo (Advisor::Page::gain);
            for (int k = 0; k < 14; ++k) editor.tick();
            settle();
            check ("and the Gain page works as before", a.results().size() == 11 && ! a.working());
        }
        if (argc > 1)
        {
            juce::File shot (juce::File::getCurrentWorkingDirectory().getChildFile ("smart.png"));
            a.choose (3);
            shot.deleteFile();
            juce::FileOutputStream out (shot);
            juce::PNGImageFormat().writeImageToStream (editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.5f), out);
        }
        file.deleteFile();
        broken.deleteFile();
        editor.advise (false);
        set (p, "gain", 3);
        check ("closing it brings the graph back", d.isVisible() && ! a.isVisible());
    }

    {
        using openwork::limiter::Kind;
        const int plain = p.getLatencySamples();
        auto& row = editor.chain();
        auto& s = editor.settings();
        const auto click = [&] (juce::Point<int> from, juce::Point<int> to)
        {
            const auto e = [&] (juce::Point<int> at) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at.toFloat(), juce::ModifierKeys::leftButtonModifier, 1, 0, 0, 0, 0, &row, &row, juce::Time::getCurrentTime(), from.toFloat(), juce::Time::getCurrentTime(), 1, at != from); };
            row.mouseDown (e (from));
            if (from != to) { row.mouseDrag (e (from.withX ((from.x + to.x) / 2))); row.mouseDrag (e (to)); }
            row.mouseUp (e (to));
        };
        const auto picture = [&] (const char* name)
        {
            if (argc < 2) return;
            juce::File shot (juce::File::getCurrentWorkingDirectory().getChildFile (name));
            shot.deleteFile();
            juce::FileOutputStream out (shot);
            juce::PNGImageFormat().writeImageToStream (editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.5f), out);
        };
        const auto play = [&] (float bass = 0.9f, float highs = 0)
        {
            for (int k = 0; k < 60; ++k)
            {
                for (int i = 0; i < 512; ++i, ++clock) for (int c = 0; c < 2; ++c) buffer.setSample (c, i, bass * std::sin ((float) (clock % 48000) * 2 * juce::MathConstants<float>::pi * 60 / 48000) + highs * std::sin ((float) (clock % 48000) * 2 * juce::MathConstants<float>::pi * 9000 / 48000));
                p.processBlock (buffer, midi);
                if (k < 59) editor.tick();
            }
        };
        editor.tick();
        check ("the chain is always in view, with the graph above it", row.isVisible() && d.isVisible() && row.getY() == d.getBottom() && ! s.isVisible());
        bool room = true;
        for (int i = 0; i < 5; ++i) room = room && row.getLocalBounds().contains (row.box (i)) && (i == 0 || row.box (i).getX() > row.box (i - 1).getRight()) && ! row.box (i).intersects (row.usual.getBounds());
        check ("  its blocks fit without overlapping", room);
        const auto size = editor.getBounds();
        editor.setSize (1080, 640);
        for (int i = 0; i < 5; ++i) room = room && row.getLocalBounds().contains (row.box (i)) && ! row.box (i).intersects (row.usual.getBounds());
        check ("  also in the smallest window", room);
        editor.setBounds (size);

        click (row.box (0).getCentre(), row.box (3).getCentre().translated (30, 0));
        const LimiterProcessor::Order moved { Kind::limiter, Kind::high, Kind::clipper, Kind::compressor };
        editor.tick();
        check ("dragging the first block to the end moves it there", p.order() == moved && p.settings().order == moved && ! s.isVisible() && row.usual.isVisible());
        row.usual.onClick();
        check ("  Default order brings it back", p.pick ("order") == 0);
        click (row.box (3).getCentre(), row.box (0).getCentre().translated (-30, 0));
        check ("  and dragging the last one to the front works too", p.order()[0] == Kind::clipper && p.order()[1] == Kind::compressor && p.order()[3] == Kind::high);

        const float was = p.value ("gain");
        set (p, "gain", 9);
        click (row.flick (0).getCentre(), row.flick (0).getCentre());
        play();
        p.refreshLatency();
        check ("the switch on a block turns it on and reports the delay", p.settings().clip && ! s.isVisible() && p.getLatencySamples() == plain + 96);
        const float cut = row.reading (3), expected = juce::Decibels::gainToDecibels (0.9f) + p.value ("gain") - p.value ("ceiling") - p.value ("clipat");
        check ("  and the block shows how much it takes away", std::abs (cut - expected) < 0.1f);
        {
            int place = 0;
            while (p.order()[(size_t) place] != Kind::limiter) ++place;
            click (row.box (place).getCentre(), row.box (place).getCentre());
            set (p, "limitbands", 100);
            p.press ("clip", 0);
            play (0.9f, 0.05f);
            p.refreshLatency();
            check ("the Limiter block opens Bands", s.isVisible() && s.shown() == 1 && ! s.hear.isVisible() && p.settings().share == 1 && p.getLatencySamples() > plain + 390);
            play (0.9f, 0.05f);
            double sum[2] {};
            for (int i = 0; i < 480; ++i) for (int k = 0; k < 2; ++k) sum[k] += buffer.getSample (0, i) * std::cos ((float) i * 2 * juce::MathConstants<float>::pi * 9000 / 48000 + (float) k * juce::MathConstants<float>::halfPi);
            check ("  a loud bass leaves the highs at their level", std::abs (juce::Decibels::gainToDecibels (std::hypot (sum[0], sum[1]) / 240 / 0.05) - p.value ("gain")) < 1);
            bool apart = true;
            for (auto* x : s.getChildren()) for (auto* y : s.getChildren()) if (x->isVisible() && y->isVisible()) apart = apart && s.getLocalBounds().contains (x->getBounds()) && ! x->getBounds().isEmpty() && (x == y || ! x->getBounds().intersects (y->getBounds()));
            check ("  with room for every control", apart);
            {
                p.press ("limitsides", 0);
                const auto mix = [&] (bool all)
                {
                    std::array<double, 3> level {};
                    juce::MidiBuffer none;
                    double top = 0;
                    if (all) p.restartMeters();
                    for (int k = 0; k < 240; ++k)
                    {
                        const int n = buffer.getNumSamples();
                        for (int i = 0; i < n; ++i) for (int c = 0; c < 2; ++c) buffer.setSample (c, i, (float) (0.02 * (std::sin (2 * juce::MathConstants<double>::pi * 50 * (k * n + i) / 48000) + std::sin (2 * juce::MathConstants<double>::pi * 1200 * (k * n + i) / 48000) + std::sin (2 * juce::MathConstants<double>::pi * 14000 * (k * n + i) / 48000))));
                        p.processBlock (buffer, none);
                        if (k < 60) continue;
                        const double hz[] { 50, 1200, 14000 };
                        for (size_t h = 0; h < 3; ++h)
                        {
                            static std::array<std::complex<double>, 3> sum;
                            if (k == 60) sum[h] = 0;
                            for (int i = 0; i < n; ++i) sum[h] += (double) buffer.getSample (0, i) * std::polar (1.0, 2 * juce::MathConstants<double>::pi * hz[h] * (k * n + i) / 48000);
                            level[h] = 20 * std::log10 (2 * std::abs (sum[h]) / ((k - 59) * n) + 1e-12);
                        }
                        top = std::max (top, (double) buffer.getMagnitude (0, n));
                    }
                    return level;
                };
                s.advance (0);
                const auto first = mix (true);
                const float early = p.loudOut.whole;
                const auto whole = mix (true);
                const float loud = p.loudOut.whole;
                std::printf ("     without a choice, twice: 50 Hz %.3f and %.3f dB, loudness %.3f and %.3f LUFS\n", first[0], whole[0], early, loud);
                s.mouseDown (press (s, s.bar (2).getCentre()));
                const auto one = mix (true);
                const float loudToo = p.loudOut.whole;
                std::printf ("     hearing the third range: 50 Hz %.1f, 1.2 kHz %.1f, 14 kHz %.1f dB, loudness %.2f and %.2f LUFS\n", one[0] - whole[0], one[1] - whole[1], one[2] - whole[2], loud, loudToo);
                check ("  a click on a range plays only that range", p.range == 2 && one[0] - whole[0] < -40 && std::abs (one[1] - whole[1]) < 1 && one[2] - whole[2] < -20);
                check ("  while the meters keep showing the whole sound", std::abs (loud - loudToo) < 0.05f);
                picture ("range.png");
                p.setNonRealtime (true);
                check ("  an export is never narrowed to one range", std::abs (mix (true)[0] - whole[0]) < 0.1);
                p.setNonRealtime (false);
                s.mouseDown (press (s, s.bar (2).getCentre()));
                const auto back = mix (true);
                std::printf ("     back again: %.3f %.3f %.3f dB apart\n", back[0] - whole[0], back[1] - whole[1], back[2] - whole[2]);
                check ("  a second click brings everything back", p.range < 0 && std::abs (back[0] - whole[0]) < 0.01);
                s.mouseDown (press (s, s.bar (0).getCentre()));
                editor.openStage (-1);
                check ("  and so does closing the panel", p.range < 0);
                editor.openStage (1);
            }
            picture ("bands.png");
            s.choose ("limitsides", 1);
            editor.tick();
            check ("  Middle and sides is one click away", p.settings().apart);
            s.choose ("limitsides", 0);
            set (p, "limitbands", 0);
            p.press ("clip", 1);
        }
        for (int stage : { 0, 2, 3 })
        {
            int place = 0;
            while ((int) p.order()[(size_t) place] != stage) ++place;
            p.press (blocks()[(size_t) stage].id, 1);
            click (row.box (place).getCentre().translated (-20, 8), row.box (place).getCentre().translated (-20, 8));
            check ("a click opens the settings of a stage beside the meters", s.isVisible() && s.shown() == stage && ! d.isVisible() && editor.meters.isVisible());
            bool apart = true;
            for (auto* a : s.getChildren()) for (auto* b : s.getChildren()) apart = apart && s.getLocalBounds().contains (a->getBounds()) && ! a->getBounds().isEmpty() && (a == b || ! a->getBounds().intersects (b->getBounds()));
            check ("  with room for every control", apart);
            play (stage == 2 ? 0.2f : 0.9f, stage == 2 ? 0.4f : 0.02f);
            check ("  and it is working", row.reading (stage) > 1);
            picture (stage == 0 ? "compressor.png" : stage == 2 ? "high.png" : "clipper.png");
            s.hear.onClick();
            check ("  Hear what it removes plays this stage", p.settings().hear == stage && ! p.canMatch());
            p.press ("hear", 0);
        }
        s.choose ("clipway", 2);
        play();
        p.refreshLatency();
        check ("bass only is one click away", p.settings().clipWhere == 2 && p.getLatencySamples() > plain + 300);
        s.choose ("clipway", 0);
        editor.openStage (-1);
        play();
        editor.tick();
        picture ("chain.png");
        check ("closing the settings keeps the stages on", p.settings().clip && p.settings().body.on && p.settings().highs.on && d.isVisible());
        p.press ("limit", 0);
        play();
        check ("limiter off: a warning, and the output stays under the ceiling", row.warning().startsWith ("Limiter is off") && buffer.getMagnitude (0, 512) <= juce::Decibels::decibelsToGain (p.value ("ceiling")) + 1e-6f && row.reading (4) > 0.3f);
        picture ("stages.png");
        p.press ("limit", 1);
        p.arrange ({ Kind::compressor, Kind::limiter, Kind::high, Kind::clipper });
        check ("a clipper with nothing left to do says so", row.warning().startsWith ("The limiter leaves nothing"));
        set (p, "clipat", -3);
        check ("  until it clips below the ceiling", row.warning().isEmpty());
        set (p, "clipat", 3);
        for (const char* id : { "comp", "high", "clip" }) p.press (id, 0);
        set (p, "gain", was);
        buffer.clear();
        for (int k = 0; k < 20; ++k) p.processBlock (buffer, midi);
        p.refreshLatency();
    }

    juce::MemoryBlock state;
    set (p, "look", 2.5f);
    set (p, "style", 3);
    p.getStateInformation (state);
    std::unique_ptr<juce::AudioProcessor> again (createPluginFilter());
    auto& q = dynamic_cast<LimiterProcessor&> (*again);
    q.setStateInformation (state.getData(), (int) state.getSize());
    check ("settings survive saving and loading", std::abs (q.value ("look") - 2.5f) < 0.01f && (int) q.value ("style") == 3 && std::abs (q.value ("gain") - 3) < 0.01f);
    auto mono = q.getBusesLayout();
    mono.inputBuses.getReference (0) = mono.outputBuses.getReference (0) = juce::AudioChannelSet::mono();
    check ("mono works", q.setBusesLayout (mono));
    q.prepareToPlay (44100, 64);
    juce::AudioBuffer<float> one (1, 200);
    one.clear();
    q.processBlock (one, midi);
    check ("silence stays silent, in blocks longer than promised", one.getMagnitude (0, 200) == 0);

    double owed = 0, slowest = 1e9, fastest = 0, last = 0;
    for (int k = 0; k < 600; ++k)
    {
        for (owed += 800; owed >= 2048; owed -= 2048) play (4);
        editor.tick (1.0 / 60);
        const double moved = d.position() - last;
        last = d.position();
        if (k > 300) { slowest = juce::jmin (slowest, moved); fastest = juce::jmax (fastest, moved); }
    }
    std::printf ("     scrolls %.2f to %.2f steps a frame, 3.33 is even\n", slowest, fastest);
    check ("display scrolls evenly with large audio blocks", slowest > 2.9 && fastest < 3.8);
    juce::Image canvas (juce::Image::ARGB, d.getWidth(), d.getHeight(), true, juce::SoftwareImageType());
    const double began = juce::Time::getMillisecondCounterHiRes();
    for (int k = 0; k < 60; ++k) { juce::Graphics g (canvas); d.paint (g); }
    const double cost = (juce::Time::getMillisecondCounterHiRes() - began) / 60;
    std::printf ("     display takes %.2f ms to draw\n", cost);
    check ("display draws within a 60 Hz frame", cost < 8 * patience());

    if (argc > 1)
    {
        editor.library.load (1);
        p.restartMeters();
        juce::MemoryBlock song;
        if (argc > 2) juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]).loadFileAsData (song);
        const auto* from = static_cast<const float*> (song.getData());
        if (argc > 3) set (p, "gain", juce::String (argv[3]).getFloatValue());
        for (size_t at = 0; at + 1024 <= song.getSize() / sizeof (float); at += 1024)
        {
            for (int i = 0; i < 512; ++i)
                for (int c = 0; c < 2; ++c) buffer.setSample (c, i, from[at + (size_t) (2 * i + c)]);
            p.processBlock (buffer, midi);
            editor.tick (512.0 / 48000);
        }
        for (const char* name : { "whole.png", "" })
        {
            p.show ("seconds", *name != 0 ? 0 : 10);
            editor.tick (0.001);
            if (*name == 0) break;
            juce::File other (juce::File::getCurrentWorkingDirectory().getChildFile (name));
            other.deleteFile();
            juce::FileOutputStream to (other);
            juce::PNGImageFormat().writeImageToStream (editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.5f), to);
        }
        const auto image = editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.5f);
        juce::File file (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (image, out);
    }
    if (argc > 1) return good ? 0 : 1;
    Bench b (false);
    {
        Surround s (juce::AudioChannelSet::create7point1point4());
        auto& q = dynamic_cast<LimiterProcessor&> (s.p());
        q.put ("gain", 12);
        q.put ("speakerlink", 0);
        q.put ("speakercalm", 0);
        std::vector<double> in (12, -60);
        in[(size_t) s.at ("Rs")] = -6;
        s.tones (100, in);
        bool right = true;
        for (int c = 0; c < 12; ++c) right = right && (c == s.at ("Rs") ? q.cut (c) > 3 : q.cut (c) < 0.05f);
        b.check ("the meter shows which speaker is turned down", right);
    }
    {
        const auto taken = [] (float peaks, float recovery)
        {
            Surround s (juce::AudioChannelSet::create7point1point4());
            for (const auto& [id, v] : std::initializer_list<std::pair<const char*, float>> { { "gain", 12.0f }, { "unity", 1.0f }, { "fast", 100.0f }, { "slow", 100.0f }, { "speakerlink", peaks }, { "speakercalm", recovery } }) s.p().put (id, v);
            std::vector<double> in (12, -60);
            in[(size_t) s.at ("L")] = -6;
            return s.tones (200, in)[(size_t) s.at ("C")] + 60;
        };
        const double none = taken (0, 0), brisk = taken (100, 0), calm = taken (0, 100), both = taken (100, 100);
        std::printf ("     the centre beside a loud left: alone %.2f, peaks shared %.2f, recovery shared %.2f, both %.2f dB\n", none, brisk, calm, both);
        b.check ("peaks and recovery are shared between speakers separately", std::abs (none) < 0.05 && calm < -1 && both < -1 && std::abs (brisk - calm) > 0.05);
    }
    surroundings (b, [] (Surround& s) { s.p().put ("gain", 12); s.p().put ("unity", 1); s.p().put ("fast", 100); s.p().put ("slow", 100); });
    {
        bool under = true;
        double most = 0;
        for (int kind = 0; kind < 7; ++kind)
            for (const float link : { 0.0f, 50.0f, 100.0f })
            {
                std::array<std::vector<double>, 2> out;
                for (size_t k = 0; k < (link == 50 ? 2u : 1u); ++k)
                {
                    Surround s (k == 0 ? juce::AudioChannelSet::create7point1point4() : juce::AudioChannelSet::stereo());
                    for (const auto& [id, v] : std::initializer_list<std::pair<const char*, float>> { { "gain", 9.0f }, { "speakerlink", link }, { "speakercalm", link }, { "lfe", 1.0f }, { "over", (float) (kind % 3) } }) s.p().put (id, v);
                    if (kind == 2) s.p().put ("limitbands", 100);
                    if (kind == 3) { s.p().put ("limitbands", 100); s.p().put ("limitsides", 1); }
                    if (kind == 4) { s.p().put ("clip", 1); s.p().put ("high", 1); }
                    if (kind == 5) s.p().put ("comp", 1);
                    if (kind == 6) s.p().put ("limit", 0);
                    out[k] = s.play (60, [link, k] (int c, juce::int64 i) { return c > 1 && link == 50 ? 0.0 : 0.6 * std::sin (0.07 * (double) i * (c + 1)) * (i / 4000 % 2 == 0 ? 1 : 0.2); });
                    for (int c = 0; c < s.set.size(); ++c) under = under && s.p().speakerPeak (c) <= 1.00001f;
                }
                for (size_t c = 0; c < 2 && link == 50; ++c) most = std::max (most, std::abs (out[0][c] - out[1][c]));
            }
        std::printf ("     seven chains, 7.1.4 front against stereo: at most %.2g dB apart\n", most);
        b.check ("no chain lets a speaker over the ceiling", under);
        b.check ("every chain sounds the same in front", most < 1e-6);
    }
    b.extras ("gain");
    exporting (check, { { { "gain", 9 } }, { { "gain", 9 }, { "true", 0 } }, { { "gain", 9 }, { "style", 4 }, { "clip", 1 } }, { { "gain", 9 }, { "limitbands", 100 } }, { { "gain", 9 }, { "limit", 0 } } });
    return good ? b.result() : 1;
}
