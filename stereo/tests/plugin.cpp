#include "Bench.h"
#include "Editor.h"
#include <juce_audio_formats/juce_audio_formats.h>

int main (int argc, char** argv)
{
    const juce::ScopedJuceInitialiser_GUI gui;
    Bench b (false);
    auto& p = dynamic_cast<StereoProcessor&> (b.p());
    if (argc > 2)
        for (int i = 3; i < argc; ++i)
            if (const auto pair = juce::String (argv[i]); pair.contains ("=")) p.put (pair.upToFirstOccurrenceOf ("=", false, false), pair.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
    std::unique_ptr<juce::AudioProcessorEditor> window (p.createFrame());
    auto& e = dynamic_cast<StereoEditor&> (*window);
    if (argc > 2)
    {
        if (const char* s = std::getenv ("SIZE")) e.setSize (juce::String (s).getIntValue(), juce::String (s).fromFirstOccurrenceOf ("x", false, false).getIntValue());
        if (const char* t = std::getenv ("TASK")) { e.helper.turnTo ((Helper::Task) juce::String (t).getIntValue()); e.helper.listen (0); }
        b.picture (e, juce::jmin (argc, 3), argv);
        return 0;
    }
    b.common (e);
    p.put ("width", 160);
    b.blind (e, "width");
    b.fresh();

    juce::Random dice (7);
    float both = 0;
    const auto wide = [&] (int, int c) { if (c == 0) both = dice.nextFloat() * 0.4f - 0.2f; return both + (dice.nextFloat() * 0.2f - 0.1f); };
    const auto rest = [&]
    {
        for (int i = 0; i < 1000 && ! p.settled(); ++i) { juce::Thread::sleep (5); b.play (1, [] (int, int) { return 0.0f; }); }
        b.play (8, [] (int, int) { return 0.0f; });
    };
    {
        b.play (8, wide);
        rest();
        b.play (8, wide);
        p.refreshLatency();
        std::vector<float> in[2];
        float off = 0;
        for (int k = 0; k < 10; ++k)
        {
            for (int i = 0; i < 512; ++i) for (int c = 0; c < 2; ++c) { const float v = wide (0, c); b.buffer.setSample (c, i, v); in[c].push_back (v); }
            p.processBlock (b.buffer, b.midi);
            for (int i = 0; i < 512; ++i) for (int c = 0; c < 2; ++c) off = juce::jmax (off, std::abs (b.buffer.getSample (c, i) - in[c][in[c].size() - 512 + (size_t) i]));
        }
        std::printf ("     off by %g, delay %d\n", off, p.getLatencySamples());
        b.check ("the default leaves the sound as it is, without delay", off < 1e-7f && p.getLatencySamples() == 0);
    }
    {
        const auto left = [&] (double hz) { return b.play (100, [&] (int i, int c) { return (c == 0 ? 0.2 : -0.2) * std::sin (2 * juce::MathConstants<double>::pi * hz * (i % 48000) / 48000); }); };
        const float before = left (5000);
        p.draw ({ { { 1000, 1 }, { 5000, 0.5 } }, 0 });
        left (5000);
        rest();
        const float after = left (5000);
        b.check ("a drawn curve reaches the sound", std::abs (before - after - 6.02f) < 0.2f);
        p.put ("low", 200);
        left (50);
        rest();
        b.check ("Mono below takes the bass off the sides", left (50) < before - 40);
        b.fresh();
        left (50);
        rest();
        p.setNonRealtime (true);
        p.draw ({ { { 5000, 0.5 } }, 0 });
        const float exported = left (5000);
        p.setNonRealtime (false);
        b.check ("an export follows the curve at once", std::abs (before - exported - 6.02f) < 0.2f);
        b.fresh();
    }
    {
        p.put ("spread", 100);
        b.play (20, [&] (int, int c) { if (c == 0) both = dice.nextFloat() * 0.4f - 0.2f; return both; });
        float gap = 0;
        for (int i = 0; i < 512; ++i) gap = juce::jmax (gap, std::abs (b.buffer.getSample (0, i) - b.buffer.getSample (1, i)));
        b.check ("Spread makes a mono sound wide", gap > 0.1f);
        b.fresh();
    }
    {
        p.put ("shares", 1);
        b.play (4, wide);
        p.refreshLatency();
        b.check ("the host is told the delay", p.getLatencySamples() == 4096);
        b.fresh();
        b.play (4, wide);
        p.refreshLatency();
    }

    const auto listen = [&] (int which, int blocks, auto&& wave)
    {
        e.helper.listen (which);
        for (int k = 0; k < blocks; ++k) { b.play (1, wave); e.helper.advance(); }
        e.helper.listen (-1);
    };
    {
        std::vector<float> line (15, 0.0f);
        int at = 0;
        const auto late = [&] (int, int c)
        {
            if (c == 0) { both = dice.nextFloat() * 0.4f - 0.2f; line[(size_t) (at++ % 15)] = both; return both; }
            return -line[(size_t) (at % 15)];
        };
        e.helper.turnTo (Helper::line);
        listen (0, 700, late);
        const bool found = e.helper.useful();
        e.helper.apply();
        b.check ("Line up corrects a late, reversed side", found && std::abs (p.value ("delay") + 14 / 48.0f) < 0.004f && p.on ("flipr"));
        std::printf ("     delay %.3f ms\n", p.value ("delay"));
        p.put ("mutemiddle", 1);
        b.play (40, late);
        b.check ("afterwards both sides are the same", b.play (4, late) < -50);
        b.fresh();
    }
    {
        e.helper.turnTo (Helper::check);
        listen (0, 700, [&] (int, int c) { if (c == 0) both = dice.nextFloat() * 0.4f - 0.2f; return (c == 0 ? both : -both) + (dice.nextFloat() * 0.1f - 0.05f); });
        const bool found = e.helper.useful();
        e.helper.apply();
        b.check ("Mono check finds sound that would get lost", found && p.curve().points.size() > 0 && p.curve().drawn (1000) < 0.5);
        b.fresh();
        listen (0, 700, wide);
        b.check ("and leaves ordinary stereo alone", ! e.helper.useful());
        b.fresh();
    }
    {
        const auto file = juce::File::createTempFile ("wav");
        juce::WavAudioFormat wav;
        {
            juce::AudioBuffer<float> song (2, 44100 * 12);
            for (int i = 0; i < song.getNumSamples(); ++i)
            {
                const float m = dice.nextFloat() * 0.4f - 0.2f;
                for (int c = 0; c < 2; ++c) song.setSample (c, i, m + dice.nextFloat() * 0.4f - 0.2f);
            }
            std::unique_ptr<juce::OutputStream> to = file.createOutputStream();
            const auto writer = wav.createWriterFor (to, juce::AudioFormatWriterOptions().withSampleRate (44100).withNumChannels (2).withBitsPerSample (24));
            writer->writeFromAudioSampleBuffer (song, 0, song.getNumSamples());
        }
        e.filesDropped ({ file.getFullPathName() }, 0, 0);
        for (int i = 0; i < 6000 && e.helper.reading(); ++i) juce::Thread::sleep (10);
        e.helper.advance();
        listen (0, 700, wide);
        const bool ready = e.helper.useful();
        e.helper.apply();
        const double w = p.curve().drawn (1000);
        std::printf ("     width %.2f, right is %.2f\n", w, std::sqrt (0.5 / (1.0 + 0.5) / (0.125 / (1.0 + 0.125))));
        b.check ("Match makes the track as wide as a dropped recording", ready && std::abs (w - std::sqrt (0.5 / 1.5 / (0.125 / 1.125))) < 0.12);
        file.deleteFile();
        file.replaceWithText ("no sound");
        e.helper.open (file);
        for (int i = 0; i < 6000 && e.helper.reading(); ++i) juce::Thread::sleep (10);
        e.helper.advance();
        b.check ("a file without sound does no harm", e.helper.task() == Helper::match);
        file.deleteFile();
        e.helper.turnTo (Helper::nothing);
        b.fresh();
    }
    {
        e.setSize (1240, 760);
        e.tick();
        auto& g = e.graph;
        const auto press = [&] (juce::Point<float> at) { return Bench::at (g, at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier)); };
        const juce::Point<float> here (g.getWidth() * 0.6f, g.getHeight() * 0.35f), there (g.getWidth() * 0.7f, g.getHeight() * 0.6f);
        g.mouseDoubleClick (press (here));
        const bool added = p.on ("p1on") && g.spot (0).getDistanceFrom (here) < 2;
        g.mouseDown (press (here));
        g.mouseDrag (press (there));
        g.mouseUp (press (there));
        const bool moved = g.spot (0).getDistanceFrom (there) < 2;
        g.mouseDoubleClick (press (there));
        b.check ("points can be added, moved and removed", added && moved && ! p.on ("p1on"));
        for (int i = 0; i < 10; ++i) g.mouseDoubleClick (press ({ 200.0f + (float) i * 50, 200 }));
        b.check ("there are at most eight", p.curve().points.size() == 8);
        g.reset();
        b.check ("Reset curve removes them", p.curve().flat());
        const auto h = g.handle();
        g.mouseDown (press (h));
        g.mouseDrag (press (h.translated (200, 0)));
        g.mouseUp (press (h));
        b.check ("the yellow handle sets Mono below", p.value ("low") > 50);
        b.fresh();
    }
    {
        bool inside = true;
        for (const auto& [w, h] : { std::pair { 1060, 640 }, std::pair { 1240, 760 }, std::pair { 1900, 1000 } })
        {
            e.setSize (w, h);
            e.tick();
            std::vector<juce::Component*> seen;
            for (auto* c : e.getChildren())
                if (c->isVisible() && ! c->getBounds().isEmpty())
                {
                    if (! e.getLocalBounds().contains (c->getBounds())) { inside = false; std::printf ("     %s is outside at %d x %d\n", c->getName().toRawUTF8(), w, h); }
                    if (dynamic_cast<juce::Button*> (c) == nullptr && dynamic_cast<juce::Slider*> (c) == nullptr) continue;
                    for (auto* o : seen) if (o->getBounds().intersects (c->getBounds())) { inside = false; std::printf ("     %s covers %s at %d x %d\n", c->getName().toRawUTF8(), o->getName().toRawUTF8(), w, h); }
                    seen.push_back (c);
                }
        }
        b.check ("everything fits at every size", inside);
    }
    e.setSize (1240, 760);
    e.tick();
    b.drawing (e.graph);
    b.drawing (e.scope);
    b.shapes();
    return b.result();
}
