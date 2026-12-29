#include "Bench.h"
#include "Surround.h"
#include "Editor.h"
#include "Random.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <vector>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    Bench b (false);
    auto& p = dynamic_cast<ReverbProcessor&> (b.p());
    using P = ReverbProcessor;
    b.check ("no delay", p.getLatencySamples() == 0);
    const auto text = [&] (const juce::String& id, const char* t) { auto* q = p.tree.getParameter (id); return q->convertFrom0to1 (q->getValueForText (t)); };
    b.check ("typed times are understood", std::abs (text ("decay", "3 s") - 3) < 0.01f && std::abs (text ("decay", "3") - 3) < 0.01f && std::abs (text ("decay", "800 ms") - 0.8f) < 0.01f && std::abs (text ("predelay", "0.2 s") - 200) < 0.1f);
    b.check ("a point's text can be typed over", std::abs (text (P::id (0, 0, P::amount), "118 % \xc2\xb7 2.90 s") - 118) < 0.5f && std::abs (text (P::id (0, 0, P::frequency), "1k") - 1000) < 1);
    const double plainly = p.getTailLengthSeconds();
    p.put (0, 1, P::on, 1);
    p.put (0, 1, P::amount, 400);
    const double longer = p.getTailLengthSeconds();
    p.put ("freeze", 1);
    b.check ("the reported tail follows decay points and freeze", plainly > 1.5 * 2.6 && longer > 2.5 * plainly && p.getTailLengthSeconds() > 1000);
    b.fresh();
    p.put ("mix", 0);
    b.tone (20, 1000, -20);
    b.check ("mix at zero leaves the sound alone", std::abs (b.tone (20, 1000, -20) + 20) < 0.01f);
    b.fresh();
    p.put ("mix", 100);
    const float wet = b.play (100, [&] (int i, int) { return i % 7 == 0 ? 0.2 : -0.03; });
    b.check ("the reverb is heard", wet > -40 && wet < 0);
    const float ring = b.play (20, [] (int, int) { return 0.0; });
    b.check ("and rings on", ring > -60);
    b.fresh();

    std::unique_ptr<juce::AudioProcessorEditor> window (p.createEditorIfNeeded());
    auto& editor = dynamic_cast<ReverbEditor&> (*window);
    auto& c = editor.curves;
    if (argc > 1 && juce::String (argv[1]) == "live") { b.live (editor, c, juce::String (argv[2]).getFloatValue()); return 0; }
    const auto presets = editor.library.factory();
    if (argc > 3 && juce::String (argv[1]) == "presets")
    {
        const auto here = juce::File::getCurrentWorkingDirectory();
        juce::MemoryBlock song;
        here.getChildFile (argv[2]).loadFileAsData (song);
        const auto* from = static_cast<const float*> (song.getData());
        const int length = (int) (song.getSize() / 8);
        for (int k = 4; k < argc; ++k)
        {
            const int index = juce::String (argv[k]).getIntValue();
            editor.library.load (index);
            if (juce::String (argv[3]).contains ("wet_")) { p.put ("mix", 100); p.put ("ducking", 0); }
            p.prepareToPlay (48000, 512);
            b.clock = 0;
            juce::FileOutputStream out (here.getChildFile (juce::String (argv[3]) + juce::String (index)));
            out.setPosition (0);
            out.truncate();
            while (b.clock < length)
            {
                b.play (1, [&] (int i, int side) { return i < length ? from[2 * i + side] : 0.0f; });
                for (int i = 0; i < 512; ++i) for (int side = 0; side < 2; ++side) out.writeFloat (b.buffer.getSample (side, i));
            }
            std::printf ("%s\n", presets[index].toRawUTF8());
        }
        return 0;
    }
    auto unique = presets;
    unique.removeDuplicates (true);
    b.check ("every preset has its own name", unique.size() == presets.size());
    {
        bool real = true;
        for (const char* name : { "Large Hall", "Concert Hall", "Warm Wooden Hall", "Bright Modern Hall", "Town Hall", "Opera House", "Recital Hall", "Grand Concert Hall", "Balcony Seat", "Festival Hall", "Wide Open Hall", "Grand Piano Hall", "Museum Hall", "Chapel", "Cathedral", "Basilica", "Church Organ" })
        {
            const int at = presets.indexOf (name);
            if (at < 0) { std::printf ("     no preset %s\n", name); real = false; continue; }
            editor.library.load (at);
            openwork::reverb::Shape curve;
            curve.set (p.settings(), 48000);
            const double middle = (curve.seconds (500) + curve.seconds (1000)) / 2, bass = (curve.seconds (125) + curve.seconds (250)) / 2 / middle, high = curve.seconds (4000) / middle;
            const bool church = juce::StringArray { "Museum Hall", "Chapel", "Cathedral", "Basilica", "Church Organ" }.contains (name), fits = bass > 0.92 && bass < 1.3 && high > (church ? 0.45 : 0.68) && high < 0.95 && curve.seconds (4000) < 6.6 && (church || p.settings().predelay < 31);
            if (! fits) std::printf ("     %s: bass %.2f, highs %.2f, %.1f s at 4 kHz\n", name, bass, high, curve.seconds (4000));
            real = real && fits;
        }
        b.check ("halls and churches decay as real ones do", real);
    }
    {
        std::vector<float> loudness;
        for (int i = 0; i < presets.size(); ++i)
        {
            editor.library.load (i);
            p.put ("mix", 100);
            p.put ("ducking", 0);
            p.put ("gate", 0);
            p.prepareToPlay (48000, 512);
            juce::Random noise (9);
            b.clock = 0;
            double sum = 0, last = 0;
            std::array<double, 2> bass {}, dull {};
            for (int k = 0; k < 188; ++k)
            {
                b.play (1, [&] (int i, int) { last += 0.03 * (noise.nextFloat() - 0.5 - last); return i > 60000 ? 0 : 5 * last * std::exp (-(i % 16000) / 4000.0); });
                for (int s = 0; s < 512; ++s)
                    for (int side = 0; side < 2; ++side)
                    {
                        const double x = b.buffer.getSample (side, s);
                        auto &low = bass[(size_t) side], &soft = dull[(size_t) side];
                        low += 0.008 * (x - low);
                        soft += 0.2 * (x - low - soft);
                        sum += juce::square (1.6 * (x - low) - 0.6 * soft);
                    }
            }
            const float loud = (float) (10 * std::log10 (sum + 1e-12));
            loudness.push_back (loud);
        }
        auto sorted = loudness;
        std::sort (sorted.begin(), sorted.end());
        const float middle = sorted[sorted.size() / 2];
        double spread = 0;
        for (size_t i = 0; i < loudness.size(); ++i)
        {
            spread += juce::square (loudness[i] - middle) / (double) loudness.size();
            if (std::abs (loudness[i] - middle) > 6) std::printf ("     %s: %+.1f dB\n", presets[(int) i].toRawUTF8(), loudness[i] - middle);
        }
        std::printf ("     presets differ by %.1f dB on average\n", std::sqrt (spread));
        b.check ("presets are about equally loud", std::sqrt (spread) < 3.2 && sorted.front() > middle - 9 && sorted.back() < middle + 9);
        editor.library.load (0);
        b.fresh();
    }
    for (int graph = 0; graph < 2; ++graph)
    {
        p.show ("graph", graph);
        p.put (graph, 0, P::on, 0);
        editor.tick();
        const auto at = juce::Point<float> (500, 150);
        const int made = c.add (at);
        editor.tick();
        b.check ("a new point lands where it was put", made == 0 && c.handle (0).getDistanceFrom (at) < 2);
        pull (c, c.handle (0), { 620, 230 });
        b.check ("a point follows the mouse", c.handle (0).getDistanceFrom ({ 620, 230 }) < 2);
        p.put (graph, 0, P::shape, 2);
        pull (c, c.handle (0), { 700, 160 });
        b.check ("a shelf follows the mouse", c.handle (0).getDistanceFrom ({ 700, 160 }) < 8);
        for (int i = 1; i < P::bands; ++i) c.add ({ 100.0f + 150 * (float) i, 200 });
        b.check ("there is room for six points", c.add ({ 60, 200 }) == -1);
        c.remove (0);
        b.check ("a point can be removed", p.value (graph, 0, P::on) < 0.5f);

        const auto clear = [&] { c.selectAll(); c.removeGroup(); };
        const auto shift = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier), alt = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::altModifier);
        clear();
        b.check ("select all and remove leaves an empty graph", c.bandCount() == 0 && c.chosen() == -1);
        const auto on = c.onLine (400);
        c.mouseMove (press (c, on.translated (0, 4)));
        b.check ("hovering over the line offers a new point", c.ghostAt() > 0);
        c.mouseMove (press (c, on.translated (0, 60)));
        b.check ("and not away from it", c.ghostAt() < 0);
        pull (c, on, { 430, on.y - 70 });
        b.check ("click the line and drag makes a point that follows", c.bandCount() == 1 && c.handle (0).getDistanceFrom ({ 430, on.y - 70 }) < 2);
        const auto before = c.handle (0);
        c.mouseDown (press (c, before));
        c.mouseDrag (press (c, before.translated (100, 50), shift));
        c.mouseUp (press (c, before));
        b.check ("Shift moves finely", c.handle (0).getDistanceFrom (before.translated (20, 10)) < 2);
        const float hz = p.value (graph, 0, P::frequency);
        const auto from = c.handle (0);
        c.mouseDown (press (c, from));
        c.mouseDrag (press (c, from.translated (9, 30), alt));
        c.mouseUp (press (c, from));
        b.check ("Alt keeps the frequency", std::abs (p.value (graph, 0, P::frequency) / hz - 1) < 0.001f && c.handle (0).y > from.y + 25);
        const auto flat = c.handle (0);
        c.mouseDown (press (c, flat, alt));
        c.mouseDrag (press (c, flat.translated (60, 20), alt));
        c.mouseUp (press (c, flat.translated (60, 20), alt));
        b.check ("or the gain, if you start sideways", std::abs (c.handle (0).x - flat.x - 60) < 2 && std::abs (c.handle (0).y - flat.y) < 2);
        const auto ctrl = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::commandModifier);
        const float wide = p.value (graph, 0, P::q);
        const auto still = c.handle (0);
        c.mouseDown (press (c, still, ctrl));
        c.mouseDrag (press (c, still.translated (0, -45), ctrl));
        c.mouseUp (press (c, still.translated (0, -45), ctrl));
        b.check ("Ctrl-drag changes the width only", std::abs (p.value (graph, 0, P::q) / wide - 2) < 0.02f && std::abs (c.handle (0).x - still.x) < 1);
        p.put (graph, 0, P::q, wide);
        const auto here = c.handle (0);
        c.mouseDown (press (c, here, alt));
        c.mouseUp (press (c, here, alt));
        const bool away = p.value (graph, 0, P::off) > 0.5f && ! p.band (graph, 0).on && c.bandCount() == 1;
        c.mouseDown (press (c, c.handle (0), alt));
        c.mouseUp (press (c, c.handle (0), alt));
        b.check ("Alt-click switches a point off and on", away && p.band (graph, 0).on);
        if (graph == 1)
        {
            p.put (1, 0, P::place, 4);
            b.check ("a tone point can work on the sides only", p.settings().tones[0].place == openwork::eq::Place::side);
            p.show ("tonescale", 12);
            editor.tick();
            const float y = c.handle (0).y, zero = (float) (c.getHeight() - 26) / 2;
            p.show ("tonescale", 24);
            editor.tick();
            b.check ("the scale of the tone can be changed", std::abs ((y - zero) / (c.handle (0).y - zero) - 2) < 0.05f);
            p.put (1, 0, P::place, 0);
        }
        c.add ({ 800, 220 });
        pull (c, { 300, 5 }, { 900, 440 });
        b.check ("a box selects several points", c.inGroup (0) && c.inGroup (1));
        const auto one = c.handle (0), two = c.handle (1);
        pull (c, one, one.translated (-40, 0));
        b.check ("a group moves together", std::abs (c.handle (0).x - one.x + 40) < 2 && std::abs (c.handle (1).x - two.x + 40) < 2);
        {
            const float first = (float) p.band (graph, 0).gain, second = (float) p.band (graph, 1).gain;
            c.choose (0);
            c.mouseDown (press (c, c.handle (1), shift));
            c.mouseUp (press (c, c.handle (1), shift));
            b.check ("Shift-click selects a run", c.inGroup (0) && c.inGroup (1));
            pull (c, c.handle (0), c.handle (0).translated (0, 25));
            const float now = (float) p.band (graph, 0).gain;
            b.check ("gains of a group keep their proportion", std::abs (first) > 0.5f && std::abs (now - first) > 0.5f && std::abs (p.band (graph, 1).gain - second * now / first) < 0.15f);
            c.mouseDown (press (c, c.handle (1), ctrl));
            c.mouseUp (press (c, c.handle (1), ctrl));
            b.check ("Ctrl-click takes one out", c.inGroup (0) && ! c.inGroup (1));
            c.mouseDown (press (c, c.handle (1), ctrl));
            c.mouseUp (press (c, c.handle (1), ctrl));
            const int had = c.bandCount();
            c.mouseDown (press (c, { 640, 60 }, ctrl));
            c.mouseUp (press (c, { 640, 60 }, ctrl));
            b.check ("Ctrl-click on the background adds one and keeps the others", c.bandCount() == had + 1 && c.inGroup (0) && c.inGroup (1) && c.inGroup (2));
            c.remove (2);
            c.choose (0);
            c.mouseDown (press (c, c.handle (1), ctrl));
            c.mouseUp (press (c, c.handle (1), ctrl));
        }
        c.copy();
        c.paste();
        b.check ("copies are pasted", c.bandCount() == 4 && c.inGroup (2) && c.inGroup (3) && ! c.inGroup (0));
        c.mouseDown (press (c, { 60, 20 }));
        c.mouseUp (press (c, { 60, 20 }));
        b.check ("clicking elsewhere lets go", c.chosen() == -1 && c.bandCount() == 4);
        bool asked = false;
        const auto usual = std::exchange (c.typed, [&] { asked = true; });
        c.mouseDoubleClick (press (c, c.handle (1)));
        c.typed = usual;
        b.check ("double-click asks for values", asked && c.chosen() >= 0);
        clear();
        const auto far = c.onLine (700);
        p.show ("graph", 1 - graph);
        editor.tick();
        clear();
        c.add ({ 500, 150 });
        const auto there = c.handle (0);
        p.show ("graph", graph);
        editor.tick();
        pull (c, there, there.translated (60, 40));
        b.check ("a point of the other curve can be dragged at once", c.graph() == 1 - graph && c.handle (0).getDistanceFrom (there.translated (60, 40)) < 2);
        clear();
        p.show ("graph", graph);
        editor.tick();
        juce::ignoreUnused (far);
        p.show ("keys", 1);
        editor.tick();
        c.add ({ 500, 150 });
        pull (c, c.handle (0), c.handle (0).translated (77, 10));
        const double note = 12 * std::log2 (p.value (graph, 0, P::frequency) / 440);
        b.check ("points snap to notes with Keys on", std::abs (note - std::round (note)) < 0.02);
        p.show ("keys", 0);
        clear();
    }
    {
        p.show ("graph", 0);
        editor.tick();
        c.selectAll();
        c.removeGroup();
        c.add ({ 600, (float) c.getHeight() - 60 });
        openwork::reverb::Shape made;
        made.set (p.settings(), 48000);
        b.check ("double-click near the bottom of the decay makes a notch", p.band (0, 0).shape == openwork::eq::Shape::notch && std::abs (made.seconds (p.value (0, 0, P::frequency)) / (made.seconds (20) + 1e-9) - 0.2) < 0.03);
        const auto& s = p.settings();
        p.put ("rate", 200);
        openwork::reverb::Shape longer2;
        longer2.set (p.settings(), 48000);
        b.check ("Decay rate doubles the time", std::abs (longer2.seconds (100) / made.seconds (100) - 2) < 0.01 && s.pace == 1);
        p.put ("rate", 100);
        c.selectAll();
        c.removeGroup();
    }
    {
        b.fresh();
        const auto file = juce::File::createTempFile (".wav");
        const auto write = [&] (const std::function<float (int, int)>& sound)
        {
            file.deleteFile();
            juce::AudioBuffer<float> x (2, 96000);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 96000; ++i) x.setSample (c, i, sound (i, c));
            std::unique_ptr<juce::OutputStream> to = file.createOutputStream();
            const auto writer = juce::WavAudioFormat().createWriterFor (to, juce::AudioFormatWriterOptions().withSampleRate (48000).withNumChannels (2).withBitsPerSample (24));
            writer->writeFromAudioSampleBuffer (x, 0, 96000);
        };
        const auto wait = [&] { for (int i = 0; i < 600 * patience() && editor.matching(); ++i) { juce::Thread::sleep (50); editor.tick(); } };
        juce::Random r (4);
        write ([&] (int i, int) { return (r.nextFloat() - 0.5f) * std::exp (-6.9f * (float) i / 48000 / 0.9f); });
        p.put ("mix", 41);
        p.tree.copyState();
        editor.filesDropped ({ file.getFullPathName() }, 0, 0);
        const bool began = editor.matching();
        wait();
        openwork::reverb::Shape made;
        made.set (p.settings(), 48000);
        b.check ("a dropped impulse response sets the decay", began && ! editor.matching() && std::abs (made.seconds (1000) / 0.9 - 1) < 0.1 && std::abs (made.seconds (4000) / 0.9 - 1) < 0.15);
        b.check ("and leaves the mix alone", std::abs (p.value ("mix") - 41) < 0.1f && editor.told().contains ("matched"));
        p.tree.copyState();
        p.undo.undo();
        b.check ("one undo brings the old settings back", std::abs (p.value ("decay") - 2.6f) < 0.01f);
        write ([&] (int, int) { return r.nextFloat() - 0.5f; });
        const float before = p.value ("decay");
        editor.match (file);
        wait();
        b.check ("steady noise is refused", std::abs (p.value ("decay") - before) < 0.001f && editor.told().contains ("not an impulse"));
        file.deleteFile();
    }
    b.fresh();
    b.check ("it opens as a hall of 2.6 seconds", std::abs (p.value ("decay") - 2.6f) < 0.01f && editor.library.name() == "Large Hall");
    p.put ("mix", 77);
    p.show ("lockmix", 1);
    editor.tick();
    editor.library.load (0);
    b.check ("a locked mix stays when a preset is loaded", std::abs (p.value ("mix") - 77) < 0.1f);
    p.show ("lockmix", 0);
    p.show ("graph", 0);
    editor.tick();
    b.tone (4, 1000, -20);
    editor.tick();
    b.check ("the meter shows the level", editor.slim.shown() > -30);
    {
        const auto drawn = [&]
        {
            editor.tick();
            const auto shot = editor.slim.createComponentSnapshot (editor.slim.getLocalBounds());
            int n = 0;
            for (int y = 0; y < shot.getHeight(); ++y) for (int x = 0; x < shot.getWidth(); ++x) n += shot.getPixelAt (x, y).getAlpha() > 0;
            return n;
        };
        const int before = drawn();
        editor.slim.hide (true);
        const int gone = drawn();
        editor.slim.hide (false);
        b.check ("the output meter can be hidden and comes back", before > 100 && gone == 0 && drawn() > 100);
    }
    {
        p.show ("tail", 0);
        editor.tick();
        juce::Image canvas (juce::Image::ARGB, c.getWidth(), c.getHeight(), true, juce::SoftwareImageType());
        juce::Graphics g (canvas);
        c.paint (g);
        const auto at = c.handle (0);
        int found = 0;
        for (int x : { 900, 1000, 1100 })
        {
            float top = 0;
            for (int y = (int) at.y - 60; y < (int) at.y + 200; ++y) top = juce::jmax (top, canvas.getPixelAt (x, y).getBrightness());
            const float empty = canvas.getPixelAt (x, (int) at.y - 60).getBrightness();
            if (top < 0.8f) std::printf ("     curve %.2f, beside it %.2f\n", top, empty);
            found += top > 0.6f && empty < 0.4f;
        }
        b.check ("the curve is drawn", found == 3);
        p.show ("tail", 1);
        b.play (3000, [] (int, int) { return 0.0; });
        for (int i = 0; i < 200; ++i) editor.tick();
        juce::Image still (juce::Image::ARGB, c.getWidth(), c.getHeight(), true, juce::SoftwareImageType());
        juce::Graphics h (still);
        c.paint (h);
        p.show ("tail", 0);
        editor.tick();
        juce::Image bare (juce::Image::ARGB, c.getWidth(), c.getHeight(), true, juce::SoftwareImageType());
        juce::Graphics k (bare);
        c.paint (k);
        p.show ("tail", 1);
        editor.tick();
        float most = 0;
        for (int x = 0; x < c.getWidth(); x += 2)
            for (int y = 0; y < c.getHeight(); ++y) most = juce::jmax (most, std::abs (still.getPixelAt (x, y).getBrightness() - bare.getPixelAt (x, y).getBrightness()));
        std::printf ("largest change from drawing silence: %.3f\n", most);
        b.check ("silence draws nothing anywhere on the graph", most < 0.03f);
    }
    p.put ("style", 1);
    b.play (40, [&] (int i, int) { return i % 7 == 0 ? 0.2 : -0.03; });
    b.check ("Vintage is heard", b.play (20, [] (int, int) { return 0.0; }) > -60);
    p.put ("style", 2);
    b.play (40, [&] (int i, int) { return i % 7 == 0 ? 0.2 : -0.03; });
    b.check ("Plate is heard", b.play (20, [] (int, int) { return 0.0; }) > -60);
    {
        p.put ("mix", 25);
        b.suggest (editor.suggest, editor, [&] (std::vector<float>& s, double rate)
        {
            double fade = 0, phase = 0;
            juce::Random dice (4);
            double hz = 220;
            for (size_t i = 0; i < s.size() / 2; ++i)
            {
                if (i % (size_t) (rate / 2) == 0) { fade = 1; hz = 110 * std::exp2 (dice.nextInt (24) / 12.0); }
                fade *= std::exp (-6.9 / (0.15 * rate));
                phase += hz / rate;
                double v = 0;
                for (int k = 1; k < 20; ++k) v += std::sin (2 * juce::MathConstants<double>::pi * k * phase) / k;
                s[2 * i] = s[2 * i + 1] = (float) (0.2 * v * fade);
            }
        });
        const auto& a = editor.suggest.result();
        std::printf ("     %.1f notes a second, falls in %.2f s\n", a.pace, a.rings);
        b.check ("  two notes a second are counted", std::abs (a.pace - 2) < 0.3);
        b.check ("  a dry sound is heard as dry", a.heard && a.rings < 0.25);
        editor.suggest.aim (0);
        const auto close = editor.suggest.settings();
        editor.suggest.aim (1);
        const auto far = editor.suggest.settings();
        b.check ("  far away is longer, sooner and has more reverb", far.decay > close.decay && far.predelay < close.predelay && far.mix > close.mix);
        p.show ("music", 5);
        const auto organ = editor.suggest.settings();
        p.show ("music", 7);
        const auto speech = editor.suggest.settings();
        b.check ("  the kind of music keeps the decay in its range", organ.decay > 2.7 && organ.decay < 5.1 && speech.decay > 0.35 && speech.decay < 1.25);
        p.show ("music", 0);
        b.check ("  any music works as before", editor.suggest.settings() == far);
        p.put ("mix", 100);
        editor.suggest.turn (true);
        editor.suggest.use();
        b.check ("  a reverb on its own track keeps its mix", p.value ("mix") > 99.9f && std::abs (p.value ("decay") - far.decay) < 0.02);
        p.put ("mix", 25);
    }
    {
        auto& room = editor.acoustics;
        const auto wait = [&]
        {
            const double start = juce::Time::getMillisecondCounterHiRes();
            for (int i = 0; i < 12000; ++i)
            {
                room.advance();
                if (i > 2 && ! room.working())
                {
                    room.advance();
                    if (! room.working()) break;
                }
                juce::Thread::sleep (10);
            }
            std::printf ("     measured in %.1f s\n", (juce::Time::getMillisecondCounterHiRes() - start) / 1000);
        };
        const int full = editor.curves.getWidth();
        b.check ("room readings are closed at first", ! room.isVisible() && ! room.result().ready);
        editor.room.onClick();
        b.check ("  they open beside the graph", room.isVisible() && editor.curves.getWidth() == full - Acoustics::wide && room.getX() == editor.curves.getRight());
        p.put ("style", 0);
        p.put ("decay", 2);
        p.put ("predelay", 10);
        p.put ("mix", 25);
        wait();
        const double first = room.result().decay;
        b.check ("  the reverb is measured", room.result().ready && first > 1 && first < 4);
        b.check ("  without a kind of music nothing is judged", room.verdict().startsWith ("Choose") && [&] { for (const auto& r : room.rows()) if (r.verdict() != 0) return false; return true; }());
        p.put ("decay", 4);
        wait();
        b.check ("  they follow the knobs", std::abs (room.result().decay / first - 2) < 0.1);
        const auto echo = [&] { return room.rows()[3].at; };
        const double near = echo();
        p.put ("predelay", 50);
        b.check ("  predelay is read at once", std::abs (echo() - near - 40) < 0.1);
        p.show ("music", 7);
        b.check ("  a long reverb is too long for speech", room.rows()[0].verdict() == 1 && room.verdict().contains ("decay is longer"));
        p.show ("music", 5);
        b.check ("  and right for an organ or longer", room.rows()[0].verdict() > 0 && room.rows()[3].verdict() == 0);
        editor.suggest.turn (true);
        b.check ("  they make way for Suggest", ! room.isVisible());
        editor.suggest.turn (false);
        b.check ("  and come back", room.isVisible());
        editor.room.onClick();
        b.check ("  the graph gets its room back", ! room.isVisible() && editor.curves.getWidth() == full);
        p.show ("music", 0);
        p.put ("predelay", 10);
        p.put ("decay", 2);
    }
    {
        using Set = juce::AudioChannelSet;
        using Sound = std::vector<std::vector<double>>;
        const auto record = [] (Surround& t, int blocks, const std::function<double (int, int)>& wave)
        {
            Sound out ((size_t) t.set.size());
            juce::AudioBuffer<float> x (t.made->getTotalNumInputChannels(), 512);
            juce::MidiBuffer none;
            for (int k = 0; k < blocks; ++k)
            {
                x.clear();
                for (int n = 0; n < t.set.size(); ++n) for (int i = 0; i < 512; ++i) x.setSample (n, i, (float) wave (n, k * 512 + i));
                t.made->processBlock (x, none);
                for (int n = 0; n < t.set.size(); ++n) for (int i = 0; i < 512; ++i) out[(size_t) n].push_back (x.getSample (n, i));
            }
            return out;
        };
        const auto loud = [] (const std::vector<double>& v, double from = 0, double to = 1) { double sum = 0; const auto a = (size_t) (from * (double) v.size()), z = (size_t) (to * (double) v.size()); for (size_t i = a; i < z; ++i) sum += v[i] * v[i]; return 10 * std::log10 (sum / (double) (z - a) + 1e-20); };
        const auto noise = [] (int channel, int i) { openwork::reverb::Random dice { (uint64_t) channel * 1000000007 + (uint64_t) i }; return 0.3 * (dice.uniform() * 2 - 1); };
        const auto wetly = [] (Surround& t, float share) { t.p().put ("mix", 100); t.p().put ("share", share); t.p().put ("movement", 0); };
        const auto from = [&] (int source) { return [&noise, source] (int n, int i) { return n == source ? noise (0, i) : 0.0; }; };
        std::array<double, 3> own {}, other {}, total {};
        for (size_t k = 0; k < 3; ++k)
        {
            Surround t (Set::create7point1point4());
            wetly (t, (float) k * 100);
            const auto out = record (t, 300, from (t.at ("L")));
            double all = 0, near = 0, rest = 0;
            for (int n = 0; n < 12; ++n) { const double p = std::pow (10, loud (out[(size_t) n], 0.5) / 10); all += p; if (n == t.at ("L") || n == t.at ("R")) near += p / 2; else if (n != t.at ("C") && n != t.at ("LFE")) rest += p / 8; }
            own[k] = 10 * std::log10 (near);
            other[k] = 10 * std::log10 (rest + 1e-20);
            total[k] = 10 * std::log10 (all);
            if (k == 2) b.check ("the LFE has no reverb at first", loud (out[(size_t) t.at ("LFE")]) < -190);
        }
        std::printf ("     sound from the left, share 0, 100, 200 %%: front %.1f %.1f %.1f, others %.1f %.1f %.1f, all %.1f %.1f %.1f dB\n", own[0], own[1], own[2], other[0], other[1], other[2], total[0], total[1], total[2]);
        b.check ("without sharing each pair has a reverb of its own", other[0] < -190);
        b.check ("shared sound is about 10.5 dB under the pair's own, and 6 dB louder at 200 %", std::abs (own[1] - other[1] - 10.5) < 1.5 && std::abs ((own[1] - other[1]) - (own[2] - other[2]) - 6) < 0.3);
        {
            Surround t (Set::create7point1point4());
            wetly (t, 0);
            const auto out = record (t, 500, [&] (int, int i) { return noise (0, i); });
            double low = 100, high = -100, most = 0;
            const auto& pairs = t.p().speakers().pairs;
            for (size_t g = 0; g < pairs.size(); ++g)
            {
                if (pairs[g].row == Speakers::lfe) continue;
                const auto& x = out[(size_t) pairs[g].a];
                const double l = loud (x, 0.4);
                if (! pairs[g].single()) { low = std::min (low, l); high = std::max (high, l); }
                for (size_t h = 0; h < g; ++h)
                {
                    if (pairs[h].row == Speakers::lfe) continue;
                    const auto& y = out[(size_t) pairs[h].a];
                    double xy = 0, xx = 0, yy = 0;
                    for (size_t i = x.size() * 2 / 5; i < x.size(); ++i) { xy += x[i] * y[i]; xx += x[i] * x[i]; yy += y[i] * y[i]; }
                    most = std::max (most, std::abs (xy) / std::sqrt (xx * yy));
                }
            }
            std::printf ("     one sound in every speaker: pairs differ by %.2f dB, two of them are alike by %.3f at most\n", high - low, most);
            b.check ("every pair is equally loud, and no two sound the same", high - low < 1.5 && most < 0.15);
        }
        {
            Surround many (Set::create5point1()), two (Set::stereo());
            for (auto* t : { &many, &two }) { t->p().put ("share", 0); t->p().put ("tilt_decay", t == &two ? 100 : 0); t->p().put ("ducking", 12); }
            const auto wave = [&] (int n, int i) { return n < 2 ? noise (n, i) * (i / 9000 % 2) : 0.0; };
            const auto x = record (many, 120, wave), y = record (two, 120, wave);
            double off = 0;
            for (size_t n = 0; n < 2; ++n) for (size_t i = 0; i < x[n].size(); ++i) off = std::max (off, std::abs (x[n][i] - y[n][i]));
            b.check ("the front pair in 5.1 sounds as in stereo, and front to rear does nothing there", off < 1e-6);
        }
        {
            Surround t (Set::create5point1());
            t.p().put ("mix", 0);
            t.p().put ("outputbalance", 100);
            const auto levels = t.tones (60, std::vector<double> (6, -20));
            b.check ("the output balance turns the left speakers down and leaves the centre", levels[(size_t) t.at ("L")] < -80 && levels[(size_t) t.at ("Ls")] < -80 && std::abs (levels[(size_t) t.at ("R")] + 20) < 0.02 && std::abs (levels[(size_t) t.at ("C")] + 20) < 0.02);
            auto& r = dynamic_cast<ReverbProcessor&> (t.p());
            t.p().put ("sync", 1);
            const double note = r.settings (r.speakers().pairs[0], 0).predelay;
            t.p().put ("beatscale", 150);
            const double dotted = r.settings (r.speakers().pairs[0], 0).predelay;
            t.p().put ("tilt_movement", 100);
            const double rear = r.settings (r.speakers().pairs[0], 1).movement, front = r.settings (r.speakers().pairs[0], -1).movement;
            b.check ("a synced predelay can be stretched, and movement can lean to the rear", std::abs (dotted / note - 1.5) < 0.001 && rear > 0.95 && front < 0.05);
        }
        {
            Surround t (Set::create5point1());
            t.p().put ("mix", 0);
            const auto levels = t.tones (60, std::vector<double> (6, -20));
            bool same = true;
            for (double l : levels) same = same && std::abs (l + 20) < 0.02;
            t.p().put ("mix", 50);
            const auto half = record (t, 100, from (t.at ("LFE")));
            b.check ("mix treats the original of every speaker alike, the LFE too", same && std::abs (loud (half[(size_t) t.at ("LFE")], 0.5) - 20 * std::log10 (0.3 / std::sqrt (3)) + 3.01) < 0.1);
        }
        {
            Surround t (Set::create7point1());
            wetly (t, 0);
            t.p().put ("tilt_mix", 100);
            const auto back = record (t, 200, [&] (int n, int i) { return noise (n, i); });
            Surround u (Set::create7point1());
            wetly (u, 0);
            u.p().put ("tilt_decay", 100);
            u.p().put ("decay", 1);
            const auto ring = record (u, 260, [&] (int n, int i) { return i < 24000 ? noise (n, i) : 0.0; });
            const auto fall = [&] (const char* name) { const auto& v = ring[(size_t) u.at (name)]; return 60 * 0.4 / (loud (v, 0.24, 0.28) - loud (v, 0.24 + 0.4 * 48000 / (double) v.size(), 0.28 + 0.4 * 48000 / (double) v.size())); };
            std::printf ("     front to rear at the end: reverb L %.1f, Ls %.1f, Lb %.1f dB, decay L %.2f, Ls %.2f, Lb %.2f s\n", loud (back[0], 0.5), loud (back[(size_t) u.at ("Ls")], 0.5), loud (back[(size_t) u.at ("Lb")], 0.5), fall ("L"), fall ("Ls"), fall ("Lb"));
            b.check ("front to rear: mix fades out the front, decay moves both ends, the sides stay", loud (back[0], 0.5) < -190 && loud (back[(size_t) u.at ("Lb")], 0.5) > -40 && std::abs (fall ("L") - 0.4) < 0.12 && std::abs (fall ("Ls") - 1) < 0.2 && std::abs (fall ("Lb") - 2.5) < 0.6);
        }
        {
            Surround t (Set::create5point1());
            wetly (t, 100);
            const auto quiet = record (t, 200, from (t.at ("C")));
            for (float focus : { 0.0f, 100.0f })
            {
                Surround u (Set::create5point1());
                wetly (u, 100);
                u.p().put ("ducking", 24);
                u.p().put ("focus", focus);
                const auto ducked = record (u, 200, from (u.at ("C")));
                const auto down = [&] (const char* name) { return loud (quiet[(size_t) t.at (name)], 0.5) - loud (ducked[(size_t) u.at (name)], 0.5); };
                std::printf ("     sound in the centre, focus %.0f: reverb goes down by %.1f dB there, %.1f at the front, %.1f at the rear\n", focus, down ("C"), down ("L"), down ("Ls"));
                b.check ("sound in one speaker ducks the reverb of all", down ("C") > 4 && std::abs (down ("C") - down ("L")) < 0.3 && std::abs (down ("C") - down ("Ls")) < 0.3);
            }
        }
        for (float style : { 0.0f, 1.0f, 2.0f })
        {
            Surround t (Set::create5point1());
            wetly (t, 100);
            t.p().put ("style", style);
            t.p().put ("decay", 15);
            record (t, 200, [&] (int n, int i) { return noise (n, i); });
            const auto off = [&] (float level) { t.p().put (ReverbProcessor::rowId (Speakers::sides, "level"), level); t.p().put (ReverbProcessor::rowId (Speakers::rear, "level"), level); };
            off (-60);
            const auto gone = record (t, 200, [&] (int n, int i) { return i < 48000 ? noise (n, i) : 0.0; });
            off (0);
            const auto woken = record (t, 100, [] (int, int) { return 0.0; });
            const auto again = record (t, 100, [&] (int n, int i) { return noise (n, i); });
            const auto ls = (size_t) t.at ("Ls");
            b.check ("a row switched off falls silent, wakes up empty and works again", loud (gone[ls], 0.6) < -150 && loud (gone[0], 0.6) > -60 && loud (woken[ls]) < -150 && loud (again[ls], 0.5) > -40);
        }
        {
            Surround t (Set::create7point1());
            wetly (t, 0);
            auto& q = dynamic_cast<ReverbProcessor&> (t.p());
            for (int g = 0; g < 2; ++g) { q.put (g, 3, P::shape, 0); q.put (g, 3, P::frequency, 1000); q.put (g, 3, P::amount, g == 0 ? 25 : -20); q.put (g, 3, P::q, 0.3f); q.put (g, 3, P::on, 1); q.put (g, 3, P::reach, g == 0 ? Speakers::rear + 2 : Speakers::sides + 2); }
            const auto toward = q.towards();
            bool right = true;
            for (size_t k = 0; k < toward.size(); ++k)
            {
                const auto& pair = q.speakers().pairs[k];
                const auto s = q.settings (pair, toward[k]);
                right = right && s.times[3].on == (pair.row == Speakers::rear) && s.tones[3].on == (pair.row == Speakers::sides);
            }
            b.check ("decay and tone points reach only their speakers", right);
        }
        for (float style : { 0.0f, 1.0f, 2.0f })
            for (const auto& set : { Set::stereo(), Set::create7point1point4(), Set::create9point1point6() })
            {
                Surround busy (set);
                busy.p().put ("style", style);
                const auto before = std::chrono::steady_clock::now();
                busy.tones (300, std::vector<double> ((size_t) set.size(), -12));
                std::printf ("     style %.0f, %d speakers use %.1f %% of one core\n", style, set.size(), std::chrono::duration<double> (std::chrono::steady_clock::now() - before).count() * 100 * 48000 / (300 * 512));
            }
        Surround shown (Set::create7point1point4());
        shown.p().put ("tilt_decay", 40);
        shown.window (b, std::vector<double> (12, -12));
        {
            const std::unique_ptr<juce::AudioProcessorEditor> made (shown.p().createEditor());
            auto& w = dynamic_cast<ReverbEditor&> (*made);
            auto& around = *w.speakers();
            w.tick();
            around.turn (true);
            around.advance (0);
            b.check ("the room page comes first", around.paged() && w.hall.isVisible() && w.hall.mark (0) != w.hall.mark (3));
            int tops = -1;
            for (int i = 0; i < (int) shown.p().speakers().pairs.size(); ++i) if (shown.p().speakers().pairs[(size_t) i].row == Speakers::tops) tops = i;
            around.mouseDown (press (around, around.box (tops, false).getCentre()));
            b.check ("a click on a speaker chooses its row", w.hall.row() == Speakers::tops);
            auto& q = dynamic_cast<P&> (shown.p());
            q.put (0, 2, P::shape, 0);
            q.put (0, 2, P::amount, 60);
            q.put (0, 2, P::on, 1);
            w.curves.choose (2);
            for (auto* child : around.getChildren()) if (auto* t = dynamic_cast<Tool*> (child); t != nullptr && t->getButtonText() == "Points") t->onClick();
            around.mouseDown (press (around, around.box (tops, true).getCentre()));
            w.tick();
            b.check ("on the points page the click sets the speakers of the point", ! around.paged() && ! w.hall.isVisible() && q.group (0, 2) == Speakers::tops + 2 && q.watching() == Speakers::tops + 2);
            if (const char* to = std::getenv ("SURROUND_PICTURE"))
                for (const char* ending : { "-points.png", "-graph.png" })
                {
                    const auto file = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (to) + ending);
                    file.deleteFile();
                    juce::FileOutputStream out (file);
                    juce::PNGImageFormat().writeImageToStream (w.createComponentSnapshot (w.getLocalBounds()), out);
                    around.turn (false);
                    w.tick();
                }
        }
    }
    b.common (editor);
    b.extras ("decay");
    b.drawing (c);
    if (argc > 4)
    {
        const int look = juce::String (argv[4]).getIntValue();
        const auto point = [&] (int g, int i, float shape, float hz, float amount, float q) { p.put (g, i, P::shape, shape); p.put (g, i, P::frequency, hz); p.put (g, i, P::amount, amount); p.put (g, i, P::q, q); p.put (g, i, P::on, 1); };
        if (look > 0 && look != 8)
        {
            point (0, 0, 1, 110, 145, 0.7f);
            point (0, 1, 0, 480, 68, 0.55f);
            point (0, 2, 2, 5200, 55, 0.7f);
            point (1, 0, 3, 90, 0, 0.7f);
            point (1, 1, 0, 2600, -3.5f, 0.6f);
            point (1, 2, 2, 9000, 3, 0.7f);
            c.choose (1);
        }
        if (look == 5) p.put ("style", 2);
        if (look >= 7)
        {
            const int kind = look == 7 ? 1 : look == 8 ? 3 : 0;
            p.show ("music", kind);
            editor.room.onClick();
            for (int i = 0; i < 12000 && (i < 3 || editor.acoustics.working()); ++i) { editor.acoustics.advance(); juce::Thread::sleep (10); }
            editor.acoustics.advance();
            if (look == 9)
            {
                juce::MemoryBlock song;
                juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]).loadFileAsData (song);
                const auto* from = static_cast<const float*> (song.getData());
                p.show ("music", 5);
                editor.suggest.turn (true);
                editor.suggest.hear (std::vector<float> (from, from + song.getSize() / sizeof (float)), {}, 48000);
                for (int i = 0; i < 12000 && (i < 3 || editor.suggest.working()); ++i) { juce::Thread::sleep (10); editor.suggest.advance(); }
            }
        }
        if (look == 6)
        {
            p.show ("page", 1);
            p.show ("keys", 1);
            p.put ("rate", 150);
            p.put ("focus", 100);
            point (0, 3, 3, 880, 100, 2);
        }
        if (look == 3) { c.mouseMove (press (c, c.handle (0))); c.mouseDown (press (c, c.handle (0), juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier))); }
        if (look == 4) c.mouseMove (press (c, c.onLine (420)));
        if (argc > 6) editor.setSize (juce::String (argv[5]).getIntValue(), juce::String (argv[6]).getIntValue());
        p.show ("graph", look == 2 ? 1 : 0);
        if (look == 2) p.put ("sync", 1);
        argc = 4;
    }
    b.picture (editor, argc, argv);
    return b.result();
}
