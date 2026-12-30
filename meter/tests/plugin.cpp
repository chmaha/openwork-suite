#include "Pace.h"
#include "Bench.h"
#include "Surround.h"
#include "Editor.h"
#include <cmath>
#include <fstream>
#include <juce_audio_formats/juce_audio_formats.h>
#include <memory>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    Bench b (false);
    auto& p = dynamic_cast<MeterProcessor&> (b.p());
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer (2, 512);
    std::vector<float> song;
    if (argc > 2)
    {
        std::ifstream in (argv[2], std::ios::binary);
        song.resize (48000 * 2 * 60);
        in.read ((char*) song.data(), (std::streamsize) (song.size() * 4));
        song.resize ((size_t) in.gcount() / 4 / 2 * 2);
    }
    int clock = 0;
    const auto wave = [&] (int i, int c) { const float beat = std::exp (-(float) (i % 24000) / 3000); return 0.09f * std::sin ((float) i * 0.031f) + 0.03f * std::sin ((float) i * (c == 0 ? 0.13f : 0.131f)) + 0.42f * beat * std::sin ((float) i * 0.012f); };
    const auto play = [&] (int blocks)
    {
        bool same = true;
        for (int k = 0; k < blocks; ++k)
        {
            for (int i = 0; i < 512; ++i, ++clock)
                for (int c = 0; c < 2; ++c) buffer.setSample (c, i, song.empty() ? wave (clock, c) : song[((size_t) clock * 2 + (size_t) c) % song.size()]);
            const juce::AudioBuffer<float> before (buffer);
            p.processBlock (buffer, midi);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 512; ++i) same = same && juce::exactlyEqual (before.getSample (c, i), buffer.getSample (c, i));
        }
        return same;
    };
    p.setNonRealtime (true);
    b.check ("the sound passes unchanged, without delay", play (2400) && p.getLatencySamples() == 0);
    b.check ("the new name keeps old projects, presets and settings", p.tree.state.getType().toString() == "OpenworkMeter" && p.product == "Meter" && p.getName() == "Openwork Loudness and Balance Meter");
    p.digest();
    const auto heard = p.picture();
    b.check ("it measures with the window closed and faster than real time", heard.ready && std::abs (heard.seconds - 25.6) < 1.5 && p.dynamics.overall() > 3);

    std::unique_ptr<juce::AudioProcessorEditor> window (p.createFrame());
    auto& editor = dynamic_cast<MeterEditor&> (*window);
    const auto picture = [&] (const char* name)
    {
        if (argc < 2) return;
        editor.tick();
        const auto shot = juce::File::getCurrentWorkingDirectory().getChildFile (name);
        shot.deleteFile();
        juce::FileOutputStream out (shot);
        juce::PNGImageFormat().writeImageToStream (editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.5f), out);
    };
    editor.tick();
    b.check ("the loudness page comes first", editor.map.isVisible() && editor.numbers.isVisible() && ! editor.tone.isVisible());
    picture ("loud.png");
    b.check ("the music sets the loudness goal at first", zone (p, editor.shelf).usual && editor.numbers.verdict().contains ("usual for this music"));
    p.show ("goal", 3);
    b.check ("a goal is judged in words", editor.numbers.verdict().contains ("the goal"));
    std::printf ("     %s\n", editor.numbers.verdict().toRawUTF8());
    const auto z = zone (p, editor.shelf);
    b.check ("the goal zone fits the standard", std::abs (z.low + 23.5f) < 0.01f && std::abs (z.high + 22.5f) < 0.01f && z.peak == -1);
    bool same = true, sound = true;
    for (size_t i = 0; i < openwork::eq::styles.size(); ++i)
    {
        const auto& s = openwork::meter::spans[(size_t) openwork::meter::broad ((int) i)];
        p.show ("target", (int) i);
        const auto each = zone (p, editor.shelf);
        same = same && juce::String (openwork::eq::styles[i].name).startsWith (i > 11 && i < 17 ? openwork::eq::styles[i].name : s.name) && each.least == s.least && each.most == s.most && each.low == z.low;
        p.show ("goal", MeterProcessor::usual);
        const auto own = zone (p, editor.shelf);
        p.show ("goal", 3);
        same = same && own.usual && own.low == s.low && own.high == s.high && s.high >= s.low + 2 && s.low >= -24 && s.high <= -7;
        sound = sound && s.least >= 8 && s.most >= s.least + 3 && s.most <= 23;
    }
    const auto spanOf = [] (int i) { return openwork::meter::spans[(size_t) openwork::meter::broad (i)]; };
    b.check ("jazz is denser than classical and livelier than pop", spanOf (8).most <= spanOf (11).least && spanOf (8).least > spanOf (1).most);
    b.check ("every type of music sets its dynamics and loudness, and a chosen goal wins", same && sound);
    const auto names = [&] { juce::StringArray all; auto m = editor.musicMenu(); for (juce::PopupMenu::MenuItemIterator i (m); i.next();) all.add (i.getItem().text); return all; };
    const auto few = names();
    p.show ("page", 1);
    const auto many = names();
    p.show ("page", 0);
    b.check ("one Classical for loudness, each ensemble for balance", few.contains ("Classical") && ! few.contains ("Piano") && few.contains ("Speech") && many.contains ("Classical") && many.contains ("Piano") && many.contains ("Orchestra"));
    p.show ("target", 8);
    picture ("jazz.png");
    p.show ("goal", 0);
    b.check ("dynamics are judged without a loudness goal", ! zone (p, editor.shelf).any && editor.numbers.verdict().contains ("this music"));
    p.show ("goal", 3);
    p.show ("target", 0);
    p.show ("history", 1);
    picture ("history.png");
    p.show ("history", 0);

    editor.turnTo (1);
    editor.tick();
    b.check ("the balance page takes over", ! editor.map.isVisible() && editor.tone.isVisible() && editor.tone.now.ready);
    std::printf ("     %s\n", editor.tone.verdict().toRawUTF8());
    p.show ("way", 2);
    picture ("tone.png");

    editor.turnTo (2);
    editor.tick();
    b.check ("without a level the third page asks for one", editor.sones.isVisible() && ! editor.map.isVisible() && ! editor.tone.isVisible() && editor.sones.advice().isNotEmpty() && ! p.listens);
    p.setNonRealtime (false);
    p.hissing = true;
    b.check ("the test sound replaces the music", ! play (200) && std::abs (juce::Decibels::gainToDecibels (buffer.getRMSLevel (0, 0, 512)) + 20) < 3);
    editor.tick();
    picture ("test.png");
    editor.turnTo (0);
    editor.tick();
    play (20);
    b.check ("leaving the page stops it, and the sound is untouched again", ! p.hissing && play (20));
    p.setNonRealtime (true);
    p.hissing = true;
    b.check ("an export never contains it", play (20) && ! p.hissing);
    editor.turnTo (2);
    p.sitAt (75);
    editor.tick();
    play (1200);
    for (int k = 0; k < 40; ++k) editor.tick();
    const double before = p.heard.loudest();
    double area = 0;
    for (int i = 0; i < 24; ++i) area += editor.sones.bar (i);
    std::printf ("     %.1f sone now, %.1f in the loudest moments, bars add up to %.1f\n", (double) p.heard.now, before, area);
    b.check ("with a level it shows sone and bars", editor.sones.advice().isEmpty() && p.heard.now > 1 && before >= p.heard.now * 0.9 && area > 1 && p.heard.written() > 100);
    picture ("sones.png");
    p.show ("sones", 1);
    picture ("time.png");
    p.show ("sones", 0);
    p.sitAt (85);
    play (1200);
    b.check ("10 dB more at the seat is about twice as loud", p.heard.loudest() / before > 1.7 && p.heard.loudest() / before < 2.3);
    p.restartMeters();
    play (1);
    b.check ("Restart forgets the loudest moments", p.heard.written() == 0);
    editor.turnTo (1);
    editor.tick();
    play (2400);
    p.digest();

    const float whole = p.dynamics.loud.whole;
    p.pause (true);
    const double seconds = p.picture().seconds;
    b.tone (200, 3000, -3);
    p.digest();
    b.check ("Pause keeps every reading", std::abs (p.dynamics.loud.whole - whole) < 0.001f && std::abs (p.picture().seconds - seconds) < 0.001);
    p.pause (false);
    p.restartMeters();
    b.play (1, [] (int, int) { return 0; });
    p.digest();
    b.check ("Restart empties every reading", p.dynamics.loud.whole < -70 && p.dynamics.written() == 0 && ! p.picture().ready);

    {
        const auto steady = [] (int i, int) { return 0.1 * std::sin (2 * juce::MathConstants<double>::pi * 997 * (i % 48000) / 48000); };
        b.play (100, steady);
        float top = -100;
        for (int k = 0; k < 40; ++k)
        {
            p.restartMeters();
            b.play (21, steady);
            top = juce::jmax (top, p.highestPeak());
        }
        std::printf ("     true peak of a -20 dBFS tone after 40 restarts: %.3f\n", top);
        b.check ("Restart in the middle of a tone makes no false true peak", std::abs (top + 20) < 0.02f);
        p.restartMeters();
        b.play (200, [] (int, int) { return 0; });
        p.restartMeters();
        b.play (1, [] (int, int) { return 0; });
        p.digest();
    }

    const auto file = juce::File::createTempFile (".wav"), broken = juce::File::createTempFile (".wav");
    {
        juce::AudioBuffer<float> part (2, 48000 * 20);
        for (int i = 0; i < part.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) part.setSample (c, i, wave (i, c) / 2);
        std::unique_ptr<juce::OutputStream> to = file.createOutputStream();
        juce::WavAudioFormat wav;
        const auto writer = wav.createWriterFor (to, juce::AudioFormatWriterOptions{}.withSampleRate (48000).withNumChannels (2).withBitsPerSample (24));
        writer->writeFromAudioSampleBuffer (part, 0, part.getNumSamples());
    }
    broken.replaceWithText ("not music");
    editor.shelf.add ({ file.getFullPathName(), broken.getFullPathName() });
    for (int k = 0; k < 1500 && editor.shelf.working(); ++k) { juce::Thread::sleep (10); editor.tick(); }
    b.check ("a recording becomes goal and target, a broken file does not", editor.shelf.records.size() == 1 && zone (p, editor.shelf).mine && zone (p, editor.shelf).alike && editor.tone.targetName().contains ("1") && editor.shelf.message.isNotEmpty());
    song.clear();
    clock = 0;
    play (1860);
    p.digest();
    editor.tick();
    const auto& r = editor.shelf.records[0];
    std::printf ("     recording %.2f LUFS, %.2f dB; playing twice as loud %.2f, %.2f\n", r.loudness, r.dynamics, p.dynamics.loud.whole.load(), p.dynamics.overall());
    b.check ("the same music twice as loud: 6 dB louder, dynamics and balance alike", std::abs (p.dynamics.loud.whole - r.loudness - 6.02f) < 0.1f && std::abs (p.dynamics.overall() - r.dynamics) < 0.15f && std::abs (editor.tone.apart (0)) < 0.2f && std::abs (editor.tone.apart (1)) < 0.2f);
    juce::MemoryBlock state;
    p.getStateInformation (state);
    {
        MeterProcessor other;
        other.setStateInformation (state.getData(), (int) state.getSize());
        Shelf shelf (other);
        b.check ("goals and recordings are saved with the project", shelf.records.size() == 1 && shelf.records[0].name == r.name && std::abs (shelf.records[0].curve[80] - r.curve[80]) < 0.02f && other.view ("goal", 1) == MeterProcessor::mine);
    }
    editor.turnTo (0);
    picture ("mine.png");
    editor.setCompact (true);
    editor.tick();
    b.check ("the compact window keeps the numbers alone", editor.numbers.isVisible() && ! editor.map.isVisible() && editor.getWidth() <= 420);
    picture ("small.png");
    editor.setCompact (false);
    editor.tick();
    b.check ("  and the map comes back", editor.map.isVisible());
    editor.shelf.remove (0);
    b.check ("removing the last recording returns to a common goal", p.view ("goal", 0) == MeterProcessor::usual && p.view ("target", 5) == 0);
    file.deleteFile();
    broken.deleteFile();

    {
        MeterProcessor one;
        auto layout = one.getBusesLayout();
        layout.inputBuses.getReference (0) = layout.outputBuses.getReference (0) = juce::AudioChannelSet::mono();
        const bool fits = one.setBusesLayout (layout);
        one.prepareToPlay (44100, 64);
        juce::AudioBuffer<float> mono (1, 200);
        mono.clear();
        one.processBlock (mono, midi);
        b.check ("mono works, and silence in longer blocks", fits && mono.getMagnitude (0, 200) == 0);
    }
    {
        p.setNonRealtime (false);
        p.prepareToPlay (48000, 512);
        for (int k = 0; k < 40; ++k) { play (10); juce::Thread::sleep (12); }
        juce::Thread::sleep (100);
        const auto now = p.picture();
        b.check ("in real time the spectrum is worked out beside the sound", now.sounding && now.seconds > 2);
    }
    {
        using Set = juce::AudioChannelSet;
        struct Reading { double loudness, balance; juce::String loudest; };
        const auto read = [] (const char* speaker, int group)
        {
            Surround s (Set::create7point1point4());
            auto& m = dynamic_cast<MeterProcessor&> (s.p());
            m.setNonRealtime (true);
            m.watch (group);
            std::vector<double> in (12, -200);
            in[(size_t) s.at (speaker)] = -20;
            s.tones (1200, in);
            m.digest();
            const auto seen = m.picture();
            return Reading { m.dynamics.loud.whole, seen.ready ? 1.0 : 0.0, m.speakers().labels[m.dynamics.loudest] };
        };
        const auto left = read ("L", 0), centre = read ("C", 0), side = read ("Ls", 0), back = read ("Lb", 0), low = read ("LFE", 0);
        std::printf ("     one speaker at a time: L %.2f, C %.2f, Ls %.2f, Lb %.2f, LFE %.2f LUFS\n", left.loudness, centre.loudness, side.loudness, back.loudness, low.loudness);
        b.check ("speakers at the side count 1.5 dB more, the LFE does not count", std::abs (left.loudness + 23) < 0.1 && std::abs (centre.loudness - left.loudness) < 0.02 && std::abs (side.loudness - left.loudness - 1.49) < 0.02 && std::abs (back.loudness - left.loudness) < 0.02 && low.loudness < -70);
        b.check ("it names the speaker with the highest peak", left.loudest == "L" && centre.loudest == "C" && side.loudest == "Ls" && low.loudest == "LFE");
        bool same = true;
        for (const auto& set : { Set::createLCR(), Set::create5point1(), Set::create7point1point4(), Set::create9point1point6() })
        {
            Surround s (set);
            juce::Random dice (3);
            juce::MidiBuffer none;
            for (int k = 0; k < 20; ++k)
            {
                juce::AudioBuffer<float> sound (s.p().getTotalNumInputChannels(), 512);
                for (int c = 0; c < sound.getNumChannels(); ++c) for (int i = 0; i < 512; ++i) sound.setSample (c, i, dice.nextFloat() - 0.5f);
                const juce::AudioBuffer<float> before (sound);
                s.made->processBlock (sound, none);
                for (int c = 0; c < set.size(); ++c) for (int i = 0; i < 512; ++i) same = same && juce::exactlyEqual (before.getSample (c, i), sound.getSample (c, i));
            }
        }
        b.check ("every sample passes unchanged in surround", same);
        const auto tops = Speakers::tops + 2;
        b.check ("balance follows the chosen speakers", left.balance > 0 && read ("Tfl", tops).balance > 0 && read ("L", tops).balance < 1 && low.balance < 1);
        const auto shares = Speakers::of (Set::create5point1()).mix (0);
        const auto half = std::numbers::sqrt2 / 4;
        b.check ("the mix to stereo is the one of ITU-R BS.775", std::abs (shares[0].middle - 0.5) < 1e-9 && std::abs (shares[2].middle - 2 * half) < 1e-9 && shares[3].middle == 0 && std::abs (shares[4].middle - half) < 1e-9 && std::abs (shares[5].sides + half) < 1e-9);
        Surround shown (Set::create7point1point4());
        shown.p().setNonRealtime (true);
        shown.window (b, { -6, -9, -4, -14, -18, -20, -22, -24, -26, -28, -30, -32 });
    }
    // Reports

    {
        const auto folder = juce::File::createTempFile ("");
        folder.createDirectory();
        const auto save = [&] (const juce::String& name, int channels, double seconds, double rate, auto&& sound)
        {
            juce::AudioBuffer<float> part (channels, (int) (seconds * rate));
            for (int c = 0; c < channels; ++c) for (int i = 0; i < part.getNumSamples(); ++i) part.setSample (c, i, (float) sound (i / rate, c));
            const auto to = folder.getChildFile (name);
            std::unique_ptr<juce::OutputStream> stream = to.createOutputStream();
            juce::WavAudioFormat wav;
            wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (rate).withNumChannels (channels).withBitsPerSample (24))->writeFromAudioSampleBuffer (part, 0, part.getNumSamples());
            return to.getFullPathName();
        };
        const auto sine = [] (double level, double t) { return std::pow (10, level / 20) * std::sin (2 * juce::MathConstants<double>::pi * 1000 * t); };
        juce::StringArray files {
            save ("1 Loud & soft.wav", 2, 40.03, 48000, [&] (double t, int c) { return t >= 12.5 && t < 12.52 && c == 1 ? sine (-3, t) : sine (t < 20 ? -20 : -30, t); }),
            save (juce::String::fromUTF8 ("2 \xc3\x89tude, Dvo\xc5\x99\xc3\xa1k.wav"), 2, 20, 44100, [&] (double t, int) { return sine (-26, t); }),
            save ("3 Silence.wav", 1, 2, 48000, [] (double, int) { return 0.0; }),
            save ("4 Six speakers.wav", 6, 15, 48000, [&] (double t, int c) { return c == 3 ? sine (-6, t) : c == 2 ? sine (-20, t) : 0; }) };
        const auto wrong = folder.getChildFile ("5 broken.wav");
        wrong.replaceWithText ("not music");
        files.add (wrong.getFullPathName());
        p.show ("goal", MeterProcessor::usual);
        p.show ("target", 11);
        b.check ("files are measured beside the music", editor.press.desk.start (files) && ! editor.press.desk.start (files) && editor.press.desk.all() == 5);
        for (int k = 0; k < 2000 && ! editor.press.desk.ready(); ++k) juce::Thread::sleep (10);
        juce::StringArray failed;
        auto r = editor.report (editor.press.desk.collect (failed), "Late <Pianos> & more");
        r.date = "1 January 2027";
        b.check ("  a broken one is named, the others are all there and in order", failed.size() == 1 && failed[0] == "5 broken" && r.pieces.size() == 4 && r.pieces[1].name.startsWith ("2 ") && ! editor.press.desk.working());
        const auto& one = r.pieces[0];
        std::printf ("     %.2f LUFS, range %.2f, peak %.2f at %.1f s, %d over, %d columns\n", one.whole, one.range, one.peak, one.trip.peakAt, one.trip.overs, (int) one.trip.columns.size());
        b.check ("  length, range, peak and its time are right", std::abs (one.seconds - 40.03) < 0.001 && one.range > 9.9 && one.range < 11.5 && std::abs (one.peak + 3) < 0.4 && std::abs (one.trip.peakAt - 12.5) < 0.05 && one.trip.columns.size() == 401);
        b.check ("  the time of the loudest three seconds", one.trip.recentAt > 12.4 && one.trip.recentAt < 15.7);
        b.check ("  six speakers: the centre counts, the LFE only as a peak", r.pieces[3].labels.size() == 6 && std::abs (r.pieces[3].whole + 23) < 0.1 && r.pieces[3].loudest == "LFE" && std::abs (r.pieces[3].peak + 6) < 0.1);
        b.check ("  silence has no numbers", r.pieces[2].whole <= -70 && r.row (r.pieces[2])[2] == "--" && r.facts (r.pieces[2]).empty());
        const double strong = std::pow (10, -2.0), weak = std::pow (10, -2.6), low = std::pow (10, -2.3) / 1;
        const double wanted = -0.691 + 10 * std::log10 ((20 * strong + 20 * strong / 10 + 20 * weak + 15 * low / 2) / 75) + 0.691;
        std::printf ("     together %.2f, roughly %.2f\n", r.together(), wanted);
        b.check ("  all together is between the quietest and the loudest", r.together() < one.whole + 1 && r.together() > r.pieces[1].whole);
        const auto text = r.asText(), page = r.asPage();
        const auto paper = r.asPdf();
        const juce::String raw = juce::String::createStringFromData (paper.getData(), (int) juce::jmin ((size_t) 8, paper.getSize()));
        b.check ("  all three are written", text.contains ("LATE <PIANOS>") && page.contains ("Late &lt;Pianos&gt; &amp; more") && page.contains ("Loud &amp; soft") && ! page.contains ("Loud & soft") && raw == "%PDF-1.7" && paper.getSize() > 50000);
        b.check ("  comparisons are there, and the page can hide them", text.contains ("usual") && page.contains ("id=\"views\"") && page.contains ("Usual for classical"));
        const auto keep = [&] (const char* name, const Paperwork& what) { if (argc > 1) for (int k = 0; k < Paperwork::kinds; ++k) what.write ((Paperwork::Kind) k, juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (name) + Paperwork::endings[k])); };
        keep ("report", r);
        const auto opinion = [] (const juce::String& s) { bool any = false; for (const char* w : { "usual", "Usual", "denser", "livelier", "suit", "habits", "class=\"view\"", "id=\"views\"" }) any = any || s.contains (w); return any; };
        r.compares = false;
        b.check ("  switched off, nothing but measurements is left", ! opinion (r.asText()) && ! opinion (r.asPage()) && r.asText().contains ("LU apart"));
        keep ("facts", r);
        p.show ("goal", 3);
        r.zone = zone (p, editor.shelf);
        b.check ("  a goal of your own stays, it is a number", ! opinion (r.asPage()) && r.asPage().contains ("the goal") && r.asText().contains ("Goal: -23.5 to -22.5 LUFS"));
        p.show ("goal", MeterProcessor::usual);
        p.show ("target", 0);
        p.setNonRealtime (false);
        p.restartMeters();
        play (1500);
        juce::Thread::sleep (200);
        const auto live = p.piece ("What was played");
        auto single = editor.report ({ live }, "Session");
        b.check ("what was played can be reported while it goes on", live.whole > -70 && std::abs (live.seconds - 16) < 0.01 && live.trip.columns.size() == 160 && single.asText().contains ("SESSION") && single.asPdf().getSize() > 40000 && ! single.asText().contains ("All together"));
        keep ("single", single);
        juce::File opened;
        editor.press.browse = [&] (const juce::File& f) { opened = f; return true; };
        editor.press.save (Paperwork::page, false);
        const auto shown = opened.loadFileAsString();
        b.check ("the web page opens at once, from the temporary folder", opened.isAChildOf (juce::File::getSpecialLocation (juce::File::tempDirectory)) && shown.contains ("id=\"save\"") && shown.contains ("<h1 contenteditable") && ! single.asPage().contains ("class=\"once\"") && ! single.asPage().contains (" contenteditable=\"true\""));
        if (argc > 1) opened.copyFileTo (juce::File::getCurrentWorkingDirectory().getChildFile ("opened.html"));
        opened.deleteFile();
        if (argc > 3)
        {
            juce::StringArray music;
            for (int i = 3; i < argc; ++i) music.add (argv[i]);
            editor.press.desk.start (music);
            const auto start = juce::Time::getMillisecondCounterHiRes();
            while (! editor.press.desk.ready()) juce::Thread::sleep (10);
            std::printf ("     measured in %.1f s\n", (juce::Time::getMillisecondCounterHiRes() - start) / 1000);
            p.show ("target", 11);
            keep ("music", editor.report (editor.press.desk.collect (failed), "Music"));
            p.show ("target", 0);
        }
        folder.deleteRecursively();
    }

    const auto began = juce::Time::getMillisecondCounterHiRes();
    for (int k = 0; k < 20; ++k) editor.createComponentSnapshot (editor.getLocalBounds(), true, 1);
    const double each = (juce::Time::getMillisecondCounterHiRes() - began) / 20;
    std::printf ("     the whole window takes %.1f ms to draw\n", each);
    b.check ("the window draws within a 60 Hz frame", each < 16 * patience());
    b.shapes();
    return b.result();
}
