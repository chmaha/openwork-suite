#include "Bench.h"
#include "Editor.h"
#include <juce_audio_formats/juce_audio_formats.h>

using namespace openwork::monitor;

int main (int argc, char** argv)
{
    const juce::ScopedJuceInitialiser_GUI gui;
    Bench b (false);
    auto& p = dynamic_cast<MonitorProcessor&> (b.p());
    if (argc > 2)
        for (int i = 3; i < argc; ++i)
            if (const auto pair = juce::String (argv[i]); pair.contains ("=")) p.put (pair.upToFirstOccurrenceOf ("=", false, false), pair.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
    std::unique_ptr<juce::AudioProcessorEditor> window (p.createFrame());
    auto& e = dynamic_cast<MonitorEditor&> (*window);
    if (argc > 2) { if (const char* s = std::getenv ("SIZE")) e.setSize (juce::String (s).getIntValue(), juce::String (s).fromFirstOccurrenceOf ("x", false, false).getIntValue()); b.picture (e, juce::jmin (argc, 3), argv); return 0; }

    b.check ("numbers are short", tidy (p));
    juce::Random dice (7);
    const auto noise = [&] (int, int) { return dice.nextFloat() * 0.4f - 0.2f; };

    {
        bool alive = true;
        for (int i = 0; i < systems; ++i)
        {
            p.put ("system", (float) i);
            const float level = b.play (40, noise);
            alive = alive && std::isfinite (level) && level > -70 && level <= 0.01f;
            e.tick();
            if (! alive) { std::printf ("     %s: %.1f dB\n", MonitorProcessor::systems()[i].toRawUTF8(), level); break; }
        }
        b.check ("every room, speaker and check plays", alive);
        b.fresh();
    }
    {
        bool fits = true;
        for (int kind = 0; kind < 4; ++kind)
            for (int rate = 0; rate < juce::jmax (1, MonitorProcessor::rates (kind).size()); ++rate)
            {
                p.put ("codec", (float) kind);
                p.put (kind == 1 ? "mp3" : kind == 2 ? "aac" : "opus", (float) rate);
                b.play (60, noise);
                p.refreshLatency();
                fits = fits && (p.getLatencySamples() > 0) == (kind != 0) && p.codec().rate == MonitorProcessor::rates (kind)[rate].getIntValue();
            }
        b.check ("the host is told the delay of every codec", fits);
        b.fresh();
    }
    {
        const auto loud = [&] (float turn)
        {
            juce::Random same (21);
            float slow = 0;
            return [=] (int, int) mutable { slow += 0.35f * (same.nextFloat() * 2 - 1 - slow); return turn * juce::jlimit (-0.98f, 0.98f, 4 * slow); };
        };
        const float full = 0.47f;
        bool rises = true, advice = true;
        for (int kind = 1; kind < 4; ++kind)
        {
            p.put ("codec", (float) kind);
            p.put (kind == 1 ? "mp3" : kind == 2 ? "aac" : "opus", 0);
            b.play (60, loud (full));
            p.restartMeters();
            b.play (400, loud (full));
            const float before = p.peakBefore(), after = p.peakAfter();
            e.tick();
            const auto advised = [&] { return e.crest.words().fromFirstOccurrenceOf ("about ", false, false).getFloatValue(); };
            const float down = advised();
            float sum = down, left = after;
            int tries = 0;
            for (; tries < 3 && left > 0; ++tries)
            {
                b.play (60, loud (full * juce::Decibels::decibelsToGain (-sum)));
                p.restartMeters();
                b.play (400, loud (full * juce::Decibels::decibelsToGain (-sum)));
                left = p.peakAfter();
                e.tick();
                sum += advised();
            }
            std::printf ("     %.2f to %.2f dBTP, lowered by %.1f: %.2f after %d tries\n", before, after, sum, left, tries);
            rises = rises && after > before && after > 0 && down > 0;
            advice = advice && left <= 0;
        }
        b.check ("codecs raise the peaks, and the reading shows it", rises);
        b.check ("a master lowered as advised no longer clips", advice);
        p.put ("codec", 0);
        e.tick();
        b.check ("without a codec there is nothing to read", e.crest.words().startsWith ("Choose"));
        b.fresh();
    }
    {
        p.put ("codec", 3);
        p.put ("system", car);
        b.play (40, noise);
        p.refreshLatency();
        p.setNonRealtime (true);
        const int late = p.getLatencySamples();
        std::vector<float> in;
        bool same = late > 0;
        for (int k = 0; k < 20; ++k)
        {
            for (int i = 0; i < 512; ++i) { const float v = dice.nextFloat() - 0.5f; in.push_back (v); b.buffer.setSample (0, i, v); b.buffer.setSample (1, i, -v); }
            p.processBlock (b.buffer, b.midi);
            for (int i = 0; i < 512; ++i)
                if (const int at = (int) in.size() - 512 + i - late; at >= 0) same = same && b.buffer.getSample (0, i) == in[(size_t) at] && b.buffer.getSample (1, i) == -in[(size_t) at];
        }
        b.check ("an export gets the untouched sound", same && p.exports());
        p.put ("clean", 0);
        b.play (4, noise);
        b.check ("unless you want what you hear", ! p.exports());
        p.setNonRealtime (false);
        b.fresh();
    }
    {
        for (int i = 0; i < 6; ++i) b.play (1, noise);
        p.put ("codec", 2);
        b.play (30, noise);
        p.refreshLatency();
        const int late = p.getLatencySamples();
        p.put ("bypass", 1);
        std::vector<float> in;
        float off = 0;
        for (int k = 0; k < 24; ++k)
        {
            for (int i = 0; i < 512; ++i) { const float v = dice.nextFloat() - 0.5f; in.push_back (v); b.buffer.setSample (0, i, v); b.buffer.setSample (1, i, v); }
            p.processBlock (b.buffer, b.midi);
            for (int i = 0; i < 512; ++i) if (const int at = (int) in.size() - 512 + i - late; at >= 0 && k > 2) off = juce::jmax (off, std::abs (b.buffer.getSample (0, i) - in[(size_t) at]));
        }
        b.check ("monitoring off passes the input unchanged, only delayed", off == 0);
        b.fresh();
    }
    {
        const auto file = juce::File::createTempFile ("wav");
        juce::WavAudioFormat wav;
        {
            juce::AudioBuffer<float> song (2, 44100 * 4);
            for (int i = 0; i < song.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) song.setSample (c, i, 0.02f * std::sin (juce::MathConstants<float>::twoPi * 1000 * (float) i / 44100));
            std::unique_ptr<juce::OutputStream> to = file.createOutputStream();
            const auto writer = wav.createWriterFor (to, juce::AudioFormatWriterOptions().withSampleRate (44100).withNumChannels (2).withBitsPerSample (24));
            writer->writeFromAudioSampleBuffer (song, 0, song.getNumSamples());
        }
        p.put ("systemon", 0);
        p.restartMeters();
        b.tone (300, 1000, -12);
        e.filesDropped ({ file.getFullPathName() }, 0, 0);
        for (int i = 0; i < 6000 && p.reading(); ++i) juce::Thread::sleep (10);
        b.check ("a dropped song becomes the reference", ! p.failed() && p.songName() == file.getFileNameWithoutExtension());
        p.put ("reference", 1);
        b.tone (200, 1000, -12);
        const float same = b.tone (4, 1000, -12);
        p.put ("even", 0);
        b.tone (400, 1000, -12);
        const float own = b.tone (4, 1000, -12);
        std::printf ("     %.2f and %.2f dB\n", same, own);
        b.check ("it plays as loud as the mix, or as it is", std::abs (same + 12) < 0.6f && std::abs (own + 34) < 0.6f);
        juce::MemoryBlock state;
        p.getStateInformation (state);
        std::unique_ptr<juce::AudioProcessor> other (createPluginFilter());
        auto& o = dynamic_cast<MonitorProcessor&> (*other);
        o.setRateAndBufferSizeDetails (96000, 512);
        o.setStateInformation (state.getData(), (int) state.getSize());
        o.prepareToPlay (96000, 512);
        for (int i = 0; i < 6000 && o.reading(); ++i) juce::Thread::sleep (10);
        b.check ("the session remembers the song", o.songName() == p.songName());
        file.deleteFile();
        p.refer ({});
        b.tone (4, 1000, -12);
        b.check ("and it can be removed", p.songName().isEmpty() && b.tone (30, 1000, -12) > -13);
        b.fresh();
    }
    {
        const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("Test Phones ParametricEQ", ".txt");
        file.replaceWithText ("Preamp: -6 dB\nFilter 1: ON PK Fc 1000 Hz Gain -6.0 dB Q 1.00\n");
        p.put ("systemon", 0);
        p.put ("even", 0);
        const float before = b.tone (100, 1000, -12);
        const bool read = p.profile (file);
        const float after = b.tone (100, 1000, -12);
        p.put ("listen", 1);
        const float speakers = b.tone (100, 1000, -12);
        b.check ("a headphone profile works, and only on headphones", read && p.profileName() == "Test Phones" && std::abs (after - before + 12) < 0.3f && std::abs (speakers - before) < 0.1f);
        juce::MemoryBlock state;
        p.getStateInformation (state);
        std::unique_ptr<juce::AudioProcessor> other (createPluginFilter());
        other->setStateInformation (state.getData(), (int) state.getSize());
        b.check ("the session remembers it", dynamic_cast<MonitorProcessor&> (*other).profileName() == "Test Phones");
        file.replaceWithText ("just words");
        b.check ("a file without filters is refused", ! p.profile (file) && p.profileName() == "Test Phones");
        p.profile ({}, {});
        file.deleteFile();
        b.fresh();
    }
    {
        const auto click = [&] (juce::Component& c, juce::Point<float> at) { c.mouseDown (Bench::at (c, at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier))); e.tick(); };
        click (e.shelf, e.shelf.spot (car).getCentre());
        const bool chose = p.pick ("system") == car && p.on ("systemon");
        click (e.shelf, e.shelf.spot (car).getCentre());
        b.check ("a click chooses, a second click switches off", chose && ! p.on ("systemon"));
        click (e.chain, e.chain.box (2).getCentre());
        b.check ("the lights in the row switch", p.on ("systemon"));
        p.put ("listen", 1);
        click (e.shelf, e.shelf.spot (hall).getCentre());
        b.check ("rooms cannot be chosen on speakers", p.pick ("system") == car);
        p.put ("system", quiet);
        e.shelf.step (1);
        b.check ("the bracket keys skip what does not fit", p.pick ("system") == cube);
        bool inside = true;
        for (const auto& [w, h] : { std::pair { 1060, 740 }, std::pair { 1240, 780 }, std::pair { 1900, 1000 } })
            for (int i = 0; i < systems; ++i)
            {
                b.fresh();
                p.put ("system", (float) i);
                p.put ("codec", 3);
                e.setSize (w, h);
                e.tick();
                for (auto* c : e.getChildren())
                    if (c->isVisible() && ! c->getBounds().isEmpty() && ! e.getLocalBounds().contains (c->getBounds())) { inside = false; std::printf ("     %s is outside at %d x %d\n", c->getName().toRawUTF8(), w, h); }
                for (auto* c : e.getChildren()) if (auto* l = dynamic_cast<juce::Label*> (c); l != nullptr && l->isVisible() && l->getHeight() < 14) { inside = false; std::printf ("     no room for a line of text at %d x %d\n", w, h); }
                for (const auto& [id, area] : e.spots())
                    if (id != "bypass" && (area.getHeight() < 24 || area.getWidth() < 24)) { inside = false; std::printf ("     %s is too small at %d x %d\n", id.toRawUTF8(), w, h); }
            }
        b.check ("everything fits at every size", inside);
        b.fresh();
    }
    {
        bool sound = true;
        for (int round = 0; round < 40; ++round)
        {
            for (auto* q : p.getParameters()) if (q != p.getBypassParameter()) q->setValueNotifyingHost (dice.nextFloat());
            const float peak = b.play (12, [&] (int, int) { return dice.nextFloat() - 0.5f; });
            sound = sound && std::isfinite (peak) && peak < 1;
            p.refreshLatency();
        }
        b.check ("random settings never blow up", sound);
        juce::MemoryBlock state;
        p.getStateInformation (state);
        std::unique_ptr<juce::AudioProcessor> again (createPluginFilter());
        again->setStateInformation (state.getData(), (int) state.getSize());
        float worst = 0;
        for (auto* q : p.getParameters())
            if (const auto* r = dynamic_cast<juce::RangedAudioParameter*> (q)) worst = juce::jmax (worst, r->convertTo0to1 (p.value (r->paramID)) - r->convertTo0to1 (dynamic_cast<Base&> (*again).value (r->paramID)), r->convertTo0to1 (dynamic_cast<Base&> (*again).value (r->paramID)) - r->convertTo0to1 (p.value (r->paramID)));
        b.check ("settings survive saving and loading", worst < 0.001f);
        for (auto* q : again->getParameters()) q->setValueNotifyingHost (q->getDefaultValue());
        auto layout = again->getBusesLayout();
        layout.inputBuses.getReference (0) = layout.outputBuses.getReference (0) = juce::AudioChannelSet::mono();
        b.check ("mono works", again->setBusesLayout (layout));
        again->prepareToPlay (44100, 64);
        juce::AudioBuffer<float> one (1, 200);
        one.clear();
        again->processBlock (one, b.midi);
        b.check ("silence stays silent, in blocks longer than promised", one.getMagnitude (0, 200) == 0);
        b.fresh();
    }
    e.setSize (1240, 780);
    e.tick();
    b.drawing (e.scene);
    b.shapes();
    return b.result();
}
