#include "Bench.h"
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
    p.digest();
    const auto heard = p.picture();
    b.check ("it measures with the window closed and faster than real time", heard.ready && std::abs (heard.seconds - 25.6) < 1.5 && p.dynamics.overall() > 3);

    std::unique_ptr<juce::AudioProcessorEditor> window (p.createEditorIfNeeded());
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
    const auto began = juce::Time::getMillisecondCounterHiRes();
    for (int k = 0; k < 20; ++k) editor.createComponentSnapshot (editor.getLocalBounds(), true, 1);
    const double each = (juce::Time::getMillisecondCounterHiRes() - began) / 20;
    std::printf ("     the whole window takes %.1f ms to draw\n", each);
    b.check ("the window draws within a 60 Hz frame", each < 16);
    return b.result();
}
