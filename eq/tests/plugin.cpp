#include "Bench.h"
#include "Editor.h"
#include <cmath>
#include <cstdio>
#include <memory>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const Aside aside;
    bool good = true;
    const auto check = [&] (const char* name, bool ok) { good = good && ok; std::printf ("%-4s %s\n", ok ? "ok" : "FAIL", name); };
    using P = EqProcessor;
    std::unique_ptr<juce::AudioProcessor> made (createPluginFilter());
    auto& p = dynamic_cast<P&> (*made);
    check ("numbers are short", tidy (p));
    const auto set = [] (P& to, int b, P::Field f, float v) { auto& q = to.parameter (b, f); q.setValueNotifyingHost (q.convertTo0to1 (v)); };
    p.prepareToPlay (48000, 512);
    juce::Random random (3);
    juce::AudioBuffer<float> buffer (2, 512);
    juce::MidiBuffer midi;
    const auto play = [&] (int blocks)
    {
        float low = 0;
        for (int k = 0; k < blocks; ++k)
        {
            for (int i = 0; i < 512; ++i)
            {
                low += (random.nextFloat() - 0.5f) * 0.12f - low * 0.02f;
                for (int c = 0; c < 2; ++c) buffer.setSample (c, i, low);
            }
            p.processBlock (buffer, midi);
        }
    };

    std::unique_ptr<juce::AudioProcessorEditor> made2 (p.createEditor());
    auto& editor = dynamic_cast<EqEditor&> (*made2);
    auto& graph = editor.graph;
    const auto event = [&] (juce::Point<float> at, juce::Point<float> from, int clicks)
    {
        const auto now = juce::Time::getCurrentTime();
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, &graph, &graph, now, from, now, clicks, at != from);
    };
    const juce::Point<float> spot ((float) graph.getWidth() * 0.6f, (float) graph.getHeight() * 0.3f);
    graph.mouseDoubleClick (event (spot, spot, 2));
    check ("double-click adds a band where you clicked", p.value (0, P::on) > 0.5f && graph.handle (0).getDistanceFrom (spot) < 1.5f);
    const auto moved = spot.translated (-60, 90);
    graph.mouseDown (event (graph.handle (0), graph.handle (0), 1));
    graph.mouseDrag (event (moved, spot, 1));
    graph.mouseUp (event (moved, spot, 1));
    check ("dragging moves the band", graph.handle (0).getDistanceFrom (moved) < 2);
    const float x = (float) graph.getWidth() * 0.3f;
    editor.tick();
    const auto line = graph.onLine (x), pulled = line.translated (25, -70);
    graph.mouseMove (event (line, line, 0));
    graph.mouseDown (event (line, line, 1));
    graph.mouseDrag (event (pulled, line, 1));
    graph.mouseUp (event (pulled, line, 1));
    check ("clicking the line makes a band and drags it at once", p.value (1, P::on) > 0.5f && graph.chosen() == 1 && graph.handle (1).getDistanceFrom ({ pulled.x, (float) graph.getHeight() / 2 - 70 }) < 2);
    graph.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey));
    graph.choose (0);
    graph.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey));
    check ("delete removes the band", p.value (0, P::on) < 0.5f && graph.chosen() < 0);

    struct Item { P::Field f; float v; };
    const auto band = [&] (int b, std::initializer_list<Item> items) { for (const auto& i : items) set (p, b, i.f, i.v); set (p, b, P::on, 1); };
    band (0, { { P::shape, 3 }, { P::frequency, 32 }, { P::slope, 6 } });
    band (1, { { P::shape, 1 }, { P::frequency, 110 }, { P::gain, 3.5f } });
    band (2, { { P::frequency, 420 }, { P::gain, -4 }, { P::q, 1.4f } });
    band (3, { { P::frequency, 2800 }, { P::gain, 2.5f }, { P::q, 1.1f }, { P::range, -6 }, { P::threshold, -50 } });
    band (4, { { P::shape, 2 }, { P::frequency, 9000 }, { P::gain, 4 } });
    play (300);
    check ("dynamic band is moving", p.liveGain (3) < -0.1);
    check ("output is finite", std::isfinite (buffer.getMagnitude (0, 512)) && buffer.getMagnitude (0, 512) < 10);

    set (p, 5, P::q, juce::MathConstants<float>::sqrt2 / 2);
    check ("a plain bell shows Q 1", p.parameter (5, P::q).getCurrentValueAsText() == "1.00" && std::abs (p.parameter (5, P::q).convertFrom0to1 (p.parameter (5, P::q).getValueForText ("2")) - juce::MathConstants<float>::sqrt2) < 0.001f);
    set (p, 5, P::slope, 12);
    check ("brickwall is only for cuts", p.band (5).order == 16);
    set (p, 5, P::shape, 3);
    check ("a cut can be a brickwall", p.band (5).order == openwork::eq::brickwall);
    for (auto f : { P::q, P::slope, P::shape }) p.parameter (5, f).setValueNotifyingHost (p.parameter (5, f).getDefaultValue());

    set (p, 3, P::ranged, 1);
    set (p, 3, P::low, 200);
    graph.choose (3);
    {
        const auto place = [&] (double hz) { return juce::Point<float> ((float) (std::log (hz / 10) / std::log (2200.0) * graph.getWidth()), (float) graph.getHeight() - 42); };
        graph.mouseDown (event (place (200), place (200), 1));
        graph.mouseDrag (event (place (600), place (200), 1));
        graph.mouseUp (event (place (600), place (200), 1));
        check ("the sidechain range drags on the graph", std::abs (p.value (3, P::low) - 600) < 12 && graph.chosen() == 3);
    }

    juce::MemoryBlock state;
    p.getStateInformation (state);
    P other;
    other.setStateInformation (state.getData(), (int) state.getSize());
    bool same = true;
    for (int b = 0; b < openwork::eq::maxBands; ++b)
        for (int f = 0; f < P::fields; ++f) same = same && std::abs (p.value (b, (P::Field) f) - other.value (b, (P::Field) f)) < 1e-3f * (1 + std::abs (p.value (b, (P::Field) f)));
    check ("saved settings come back", same);

    const auto shift = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier);
    const auto click = [&] (juce::Point<float> at, juce::ModifierKeys keys)
    {
        const auto now = juce::Time::getCurrentTime();
        const juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), at, keys, 0, 0, 0, 0, 0, &graph, &graph, now, at, now, 1, false);
        graph.mouseDown (e);
        graph.mouseUp (e);
    };
    editor.tick();
    click (graph.handle (1), juce::ModifierKeys::leftButtonModifier);
    click (graph.handle (2), shift);
    check ("shift-click builds a group", graph.inGroup (1) && graph.inGroup (2) && ! graph.inGroup (4));
    const float g1 = p.value (1, P::gain), g2 = p.value (2, P::gain);
    const auto grip = graph.handle (2);
    graph.mouseDown (event (grip, grip, 1));
    graph.mouseDrag (event (grip.translated (0, -40), grip, 1));
    graph.mouseUp (event (grip.translated (0, -40), grip, 1));
    check ("a group moves together", p.value (1, P::gain) > g1 + 0.5f && std::abs ((p.value (1, P::gain) - g1) - (p.value (2, P::gain) - g2)) < 0.02f);
    set (p, 1, P::gain, g1);
    set (p, 2, P::gain, g2);
    graph.copy();
    graph.paste();
    check ("copy and paste fills free bands", p.value (5, P::on) > 0.5f && p.value (6, P::on) > 0.5f && std::abs (p.value (6, P::gain) - g2) < 0.01f && p.value (7, P::on) < 0.5f);
    graph.removeGroup();
    check ("removing a group removes only that group", p.value (5, P::on) < 0.5f && p.value (6, P::on) < 0.5f && p.value (2, P::on) > 0.5f);
    set (p, 2, P::active, 0);
    check ("a band can be off without being removed", ! p.band (2).on && p.value (2, P::on) > 0.5f);
    set (p, 2, P::active, 1);
    {
        auto& t = p.parameter (6, P::threshold);
        const bool rests = p.band (6).automatic && t.getCurrentValueAsText() == "Auto";
        t.setValueNotifyingHost (t.getValueForText ("-31.5"));
        const bool typed = ! p.band (6).automatic && std::abs (p.band (6).threshold + 31.5) < 0.1;
        t.setValueNotifyingHost (t.getValueForText ("auto"));
        const auto typed2 = [&] (P::Field f, const char* words) { auto& q = p.parameter (6, f); return q.convertFrom0to1 (q.getValueForText (words)); };
        check ("notes, factors and percentages can be typed", std::abs (typed2 (P::frequency, "A4") - 440) < 0.5f && std::abs (typed2 (P::frequency, "C#3+13") - 139.63f) < 0.2f && std::abs (typed2 (P::frequency, "Bb2") - 116.54f) < 0.2f && std::abs (typed2 (P::frequency, "1,5k") - 1500) < 2
            && std::abs (typed2 (P::gain, "2x") - 6.02f) < 0.02f && std::abs (typed2 (P::gain, "50%")) < 0.02f && std::abs (typed2 (P::frequency, "50%") - 447.2f) < 1);
        check ("threshold knob has an automatic position", rests && typed && p.band (6).automatic);
    }
    p.tree.getParameter ("scale")->setValueNotifyingHost (0.25f);
    check ("gain scale halves every gain", std::abs (p.band (2).gain - g2 / 2) < 0.01);
    p.tree.getParameter ("scale")->setValueNotifyingHost (0.5f);

    p.chooseSide (1);
    set (p, 2, P::gain, 5);
    p.chooseSide (0);
    const float a = p.value (2, P::gain);
    p.chooseSide (1);
    check ("A and B keep separate settings", std::abs (a + 4) < 0.01f && std::abs (p.value (2, P::gain) - 5) < 0.01f);
    p.chooseSide (0);

    {
        P q;
        q.prepareToPlay (48000, 512);
        auto& list = q.library;
        const auto parameter = [&] (const char* id, float v) { q.tree.getParameter (id)->setValueNotifyingHost (v); };
        check ("a new plugin shows an unedited preset", ! list.edited());
        q.show ("span", 6);
        list.load (4);
        check ("a preset loads its bands", q.value (0, P::on) > 0.5f && q.value (2, P::on) > 0.5f && q.value (3, P::on) < 0.5f && list.name() == "Clear the mud" && ! list.edited());
        set (q, 1, P::gain, -5);
        check ("changing a band marks the preset as edited", list.edited());
        const auto file = juce::File::createTempFile ("openworkeq");
        check ("a preset saves", list.save (file));
        list.load (0);
        check ("a saved preset opens", list.load (file) && q.value (2, P::on) > 0.5f && ! list.edited());
        q.undo.undo();
        const bool emptied = q.value (2, P::on) < 0.5f && list.name() == "Default" && ! list.edited();
        q.undo.redo();
        check ("opening a saved preset can be undone and redone", emptied && q.value (2, P::on) > 0.5f && ! list.edited());
        check ("presets leave the view settings alone", q.view ("span", 0) == 6);
        file.deleteFile();
        list.load (0);
        parameter ("mode", 0.5f);
        juce::AudioBuffer<float> one (2, 512);
        const auto silence = [&] (int blocks) { for (int i = 0; i < blocks; ++i) { one.clear(); q.processBlock (one, midi); } };
        silence (3);
        q.refreshLatency();
        const auto arrives = [&]
        {
            silence (80);
            one.clear();
            one.setSample (0, 0, 1);
            one.setSample (1, 0, 1);
            for (int k = 0; k < 80; ++k)
            {
                q.processBlock (one, midi);
                for (int i = 0; i < 512; ++i)
                    if (one.getSample (0, i) > 0.9f) return k * 512 + i;
                one.clear();
            }
            return -1;
        };
        const bool natural = q.getLatencySamples() == 320 && arrives() == 320;
        set (q, 0, P::on, 1);
        set (q, 0, P::spectral, 1);
        silence (3);
        q.refreshLatency();
        check ("natural phase delay matches the reported latency, with spectral bands too", natural && q.getLatencySamples() > 320 && arrives() == q.getLatencySamples());
        set (q, 0, P::spectral, 0);
        set (q, 0, P::on, 0);
        parameter ("mode", 1);
        silence (3);
        q.refreshLatency();
        check ("linear phase delay matches the reported latency", q.getLatencySamples() > 0 && arrives() == q.getLatencySamples());
        parameter ("bypass", 1);
        check ("bypass keeps the same delay", arrives() == q.getLatencySamples());
        parameter ("mode", 0);
        silence (3);
        q.refreshLatency();
        check ("zero latency mode has none", q.getLatencySamples() == 0 && arrives() == 0);
        set (q, 0, P::on, 1);
        set (q, 0, P::spectral, 1);
        silence (3);
        q.refreshLatency();
        check ("spectral bands delay by the reported latency, also in bypass", q.getLatencySamples() > 0 && arrives() == q.getLatencySamples());
        parameter ("bypass", 0);
        check ("spectral band at rest passes the pulse at the reported time", arrives() == q.getLatencySamples());
        set (q, 0, P::spectral, 0);
        silence (3);
        q.refreshLatency();
        check ("the delay goes when no band is spectral", q.getLatencySamples() == 0 && arrives() == 0);
    }

    {
        auto& about = editor.title.about;
        const bool shut = ! about.isVisible();
        editor.title.onClick();
        const bool shown = about.isVisible() && about.getBounds() == editor.getLocalBounds();
        if (argc > 3)
        {
            juce::FileOutputStream out (juce::File::getCurrentWorkingDirectory().getChildFile (argv[3]));
            juce::PNGImageFormat().writeImageToStream (editor.createComponentSnapshot (editor.getLocalBounds()), out);
        }
        about.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
        check ("the title opens the About window and Escape closes it", shut && shown && ! about.isVisible());
        editor.setSize (1040, 580);
        bool clear = true;
        for (auto* c : editor.getChildren()) clear = clear && (c == &editor.title || ! c->isVisible() || ! c->getBounds().intersects (editor.title.getBounds()));
        check ("the title has room in the smallest window", clear);
        editor.setSize (1180, 740);
    }

    if (argc > 1)
    {
        graph.choose (3);
        for (int i = 0; i < 40; ++i) { play (3); editor.tick(); }
        const auto start = juce::Time::getMillisecondCounterHiRes();
        for (int i = 0; i < 20; ++i) editor.createComponentSnapshot (editor.getLocalBounds());
        std::printf ("     full window draws in %.1f ms\n", (juce::Time::getMillisecondCounterHiRes() - start) / 20);
        if (argc > 2) { graph.choose (-1); const float at = (float) graph.getWidth() * 0.44f; graph.mouseMove (event (graph.onLine (at), graph.onLine (at), 0)); }
        const juce::File file (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (editor.createComponentSnapshot (editor.getLocalBounds()), out);
    }
    if (argc > 1) return good ? 0 : 1;
    Bench b (true);
    b.extras ("scale", "gain");
    return good ? b.result() : 1;
}
