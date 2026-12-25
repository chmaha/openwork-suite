#include "Bench.h"
#include "Editor.h"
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
        const auto wait = [&] { for (int i = 0; i < 600 && editor.matching(); ++i) { juce::Thread::sleep (50); editor.tick(); } };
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
        p.show ("tail", 0);
        editor.tick();
        juce::Image canvas (juce::Image::ARGB, c.getWidth(), c.getHeight(), true);
        juce::Graphics g (canvas);
        c.paint (g);
        const auto at = c.handle (0);
        int found = 0;
        for (int x : { 900, 1000, 1100 })
        {
            float top = 0;
            for (int y = (int) at.y - 60; y < (int) at.y + 200; ++y) top = juce::jmax (top, canvas.getPixelAt (x, y).getBrightness());
            found += top > 0.8f;
        }
        b.check ("the curve is drawn", found == 3);
        p.show ("tail", 1);
        b.play (3000, [] (int, int) { return 0.0; });
        for (int i = 0; i < 200; ++i) editor.tick();
        juce::Image still (juce::Image::ARGB, c.getWidth(), c.getHeight(), true);
        juce::Graphics h (still);
        c.paint (h);
        p.show ("tail", 0);
        editor.tick();
        juce::Image bare (juce::Image::ARGB, c.getWidth(), c.getHeight(), true);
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
        p.put ("mix", 100);
        editor.suggest.turn (true);
        editor.suggest.use();
        b.check ("  a reverb on its own track keeps its mix", p.value ("mix") > 99.9f && std::abs (p.value ("decay") - far.decay) < 0.02);
        p.put ("mix", 25);
    }
    b.common (editor);
    b.extras ("decay");
    b.drawing (c);
    if (argc > 4)
    {
        const int look = juce::String (argv[4]).getIntValue();
        const auto point = [&] (int g, int i, float shape, float hz, float amount, float q) { p.put (g, i, P::shape, shape); p.put (g, i, P::frequency, hz); p.put (g, i, P::amount, amount); p.put (g, i, P::q, q); p.put (g, i, P::on, 1); };
        if (look > 0)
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
