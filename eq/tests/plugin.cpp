#include "Bench.h"
#include "Surround.h"
#include "Editor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>
#include <cstdio>
#include <memory>

struct Window : juce::Timer
{
    Window (bool inside, juce::File f) : file (std::move (f))
    {
        editor.reset (processor.createEditor());
        if (inside)
        {
            host.setBounds (150, 60, 1200, 800);
            host.addToDesktop (0);
            host.setVisible (true);
            editor->addToDesktop (0, host.getWindowHandle());
        }
        else editor->addToDesktop (0);
        editor->setTopLeftPosition (0, 0);
        editor->setVisible (true);
        startTimer (20);
        juce::Timer::callAfterDelay (25000, [] { juce::MessageManager::getInstance()->stopDispatchLoop(); });
    }
    void timerCallback() override
    {
        for (auto* c : editor->getChildren())
            if (auto* d = dynamic_cast<Dial*> (c); d != nullptr && d->isVisible() && d->isEnabled())
            {
                const auto at = d->getBounds().getCentre();
                file.replaceWithText (juce::String (at.x) + " " + juce::String (at.y - 14) + " " + juce::String (d->valueToProportionOfLength (d->getValue()), 5));
                return;
            }
    }
    EqProcessor processor;
    juce::Component host;
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    juce::File file;
};

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const Aside aside;
    if (argc > 3 && juce::String (argv[1]) == "window")
    {
        Window window (juce::String (argv[2]) == "inside", juce::File (argv[3]));
        juce::MessageManager::getInstance()->runDispatchLoop();
        return 0;
    }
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
    float loud = 1;
    const auto play = [&] (int blocks)
    {
        float low = 0;
        for (int k = 0; k < blocks; ++k)
        {
            for (int i = 0; i < 512; ++i)
            {
                low += (random.nextFloat() - 0.5f) * 0.12f - low * 0.02f;
                for (int c = 0; c < 2; ++c) buffer.setSample (c, i, low * loud);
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
    band (0, { { P::shape, 3 }, { P::frequency, 32 }, { P::slope, 24 } });
    band (1, { { P::shape, 1 }, { P::frequency, 110 }, { P::gain, 3.5f } });
    band (2, { { P::frequency, 420 }, { P::gain, -4 }, { P::q, 1.4f } });
    band (3, { { P::frequency, 2800 }, { P::gain, 2.5f }, { P::q, 1.1f }, { P::range, -6 }, { P::threshold, -50 } });
    band (4, { { P::shape, 2 }, { P::frequency, 9000 }, { P::gain, 4 } });
    play (300);
    check ("dynamic band is moving", p.liveGain (3) < -0.1);
    check ("output is finite", std::isfinite (buffer.getMagnitude (0, 512)) && buffer.getMagnitude (0, 512) < 10);

    set (p, 5, P::q, juce::MathConstants<float>::sqrt2 / 2);
    check ("a plain bell shows Q 1", p.parameter (5, P::q).getCurrentValueAsText() == "1.00" && std::abs (p.parameter (5, P::q).convertFrom0to1 (p.parameter (5, P::q).getValueForText ("2")) - juce::MathConstants<float>::sqrt2) < 0.001f);
    set (p, 5, P::slope, 100);
    check ("brickwall is only for cuts", p.band (5).order == 16);
    set (p, 5, P::shape, 3);
    check ("a cut can be a brickwall", p.band (5).order == openwork::eq::brickwall);
    for (auto f : { P::q, P::slope, P::shape }) p.parameter (5, f).setValueNotifyingHost (p.parameter (5, f).getDefaultValue());

    set (p, 3, P::ranged, 1);
    set (p, 3, P::low, 200);
    graph.choose (3);
    {
        const auto place = [&] (double hz) { return juce::Point<float> ((float) (std::log (hz / 10) / std::log (3000.0) * graph.getWidth()), (float) graph.getHeight() - 42); };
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
    check ("a group's gains keep their proportion", std::abs (p.value (2, P::gain) - g2) > 0.5f && std::abs (p.value (1, P::gain) / g1 - p.value (2, P::gain) / g2) < 0.01f);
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
            && std::abs (typed2 (P::gain, "2x") - 6.02f) < 0.02f && std::abs (typed2 (P::gain, "50%")) < 0.02f && std::abs (typed2 (P::frequency, "50%") - 547.7f) < 1);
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

    // Slopes, linked width, output

    {
        P q;
        q.prepareToPlay (48000, 512);
        const auto text = [&] (P::Field f, const char* t) { auto& x = q.parameter (0, f); x.setValueNotifyingHost (x.getValueForText (t)); return x.getCurrentValueAsText(); };
        set (q, 0, P::on, 1);
        set (q, 0, P::shape, 3);
        const auto one = text (P::slope, "7.5"), two = text (P::slope, "brickwall"), three = text (P::slope, "48 dB/oct");
        check ("any slope can be typed", one == "7.5 dB/oct" && two == "Brickwall" && three == "48 dB/oct");
        bool steady = true;
        auto& slope = q.parameter (0, P::slope);
        for (float v = 0; v <= 96; v += 0.1f) steady = steady && std::abs (slope.convertFrom0to1 (slope.convertTo0to1 (v)) - v) < 0.06f;
        check ("every slope keeps its value through the host", steady);
        set (q, 0, P::slope, 0);
        const bool flat = q.band (0).order == 0;
        set (q, 0, P::shape, 0);
        check ("a cut goes down to flat, a bell to 12 dB/oct", flat && q.band (0).order == 2);
        set (q, 0, P::q, 1);
        set (q, 0, P::linked, 1);
        set (q, 0, P::gain, 3);
        const double small = q.band (0).q;
        set (q, 0, P::gain, -18);
        const double large = q.band (0).q;
        set (q, 0, P::shape, 1);
        const double shelf = q.band (0).q;
        set (q, 0, P::shape, 0);
        set (q, 0, P::linked, 0);
        check ("linked bells get narrower with gain, others do not", small < 1 && large > 1.6 && std::abs (shelf - 1) < 1e-6 && std::abs (q.band (0).q - 1) < 1e-6);
        check ("bands reach 30 kHz", text (P::frequency, "30k").contains ("30") && q.band (0).frequency > 29999);
        set (q, 0, P::on, 0);

        juce::AudioBuffer<float> two2 (2, 512);
        struct Level { double l, r, m, s; };
        const auto measure = [&] (float output, float pan, float sides)
        {
            const auto to = [&] (const char* id, float v) { auto* x = q.tree.getParameter (id); x->setValueNotifyingHost (x->convertTo0to1 (v)); };
            to ("output", output); to ("pan", pan); to ("panside", sides);
            Level sum {}, in {};
            for (int k = 0; k < 20; ++k)
            {
                for (int i = 0; i < 512; ++i) { two2.setSample (0, i, random.nextFloat() - 0.5f); two2.setSample (1, i, random.nextFloat() - 0.5f); }
                const auto add = [&] (Level& t) { for (int i = 0; i < 512; ++i) { const double a = two2.getSample (0, i), b = two2.getSample (1, i); t.l += a * a; t.r += b * b; t.m += (a + b) * (a + b); t.s += (a - b) * (a - b); } };
                if (k > 9) add (in);
                q.processBlock (two2, midi);
                if (k > 9) add (sum);
            }
            return Level { std::sqrt (sum.l / in.l), std::sqrt (sum.r / in.r), std::sqrt (sum.m / in.m), std::sqrt (sum.s / in.s) };
        };
        const auto near = [] (double a, double b) { return std::abs (a - b) < 1e-4 * std::max (1.0, b); };
        const auto right = measure (0, 100, 0), half = measure (0, -50, 0), side = measure (0, 100, 1), middle = measure (0, -25, 1), loud = measure (36, 0, 0), none = measure (-72, 0, 0), plain = measure (0, 0, 0);
        check ("pan turns down the other side only", near (right.l, 0) && near (right.r, 1) && near (half.l, 1) && near (half.r, 0.5));
        check ("pan works between mid and side", near (side.m, 0) && near (side.s, 1) && near (middle.m, 1) && near (middle.s, 0.75));
        check ("output goes from silence to 36 dB", near (none.l, 0) && near (none.r, 0) && near (loud.l, std::pow (10, 1.8)) && near (plain.l, 1) && q.tree.getParameter ("output")->getText (0, 20) == "-inf dB");

        set (q, 0, P::on, 1);
        set (q, 0, P::spectral, 1);
        set (q, 0, P::range, -6);
        set (q, 0, P::threshold, -20);
        bool delays = true;
        int last = 0;
        for (int fine = 0; fine < 4; ++fine)
        {
            auto* x = q.tree.getParameter ("resolution");
            x->setValueNotifyingHost (x->convertTo0to1 ((float) fine));
            for (int k = 0; k < 60; ++k) { two2.clear(); q.processBlock (two2, midi); }
            q.refreshLatency();
            two2.setSample (0, 0, 0.05f);
            int seen = -1;
            for (int k = 0; k < 40 && seen < 0; ++k)
            {
                q.processBlock (two2, midi);
                for (int i = 0; i < 512; ++i) if (std::abs (two2.getSample (0, i)) > 0.02f) { seen = k * 512 + i; break; }
                two2.clear();
            }
            delays = delays && seen == q.getLatencySamples() && seen > last;
            std::printf ("     spectral resolution %d: %d samples, reported %d\n", fine, seen, q.getLatencySamples());
            last = seen;
        }
        check ("each spectral resolution has its own delay, and reports it", delays);
    }
    {
        P q;
        juce::AudioProcessor::BusesLayout narrow = q.getBusesLayout();
        for (auto* set2 : { &narrow.inputBuses, &narrow.outputBuses }) set2->getReference (0) = juce::AudioChannelSet::mono();
        const bool took = q.setBusesLayout (narrow);
        q.prepareToPlay (48000, 512);
        set (q, 0, P::on, 1);
        set (q, 0, P::gain, 12);
        std::array<bool, 5> on {};
        for (int i = 0; i < 5; ++i) { set (q, 0, P::place, (float) i); on[(size_t) i] = q.band (0).on; }
        std::unique_ptr<juce::AudioProcessorEditor> made3 (q.createEditor());
        auto& e = dynamic_cast<EqEditor&> (*made3);
        e.graph.choose (0);
        e.tick();
        bool hidden = true;
        for (auto* c : e.getChildren()) if (auto* box = dynamic_cast<juce::ComboBox*> (c); box != nullptr && box->isVisible()) hidden = hidden && ! box->getText().containsIgnoreCase ("side");
        check ("on a mono track placement is hidden, and right and side bands rest", took && q.mono() && on[0] && on[1] && ! on[2] && on[3] && ! on[4] && hidden);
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

    // Editing

    {
        for (auto* q : p.getParameters()) q->setValueNotifyingHost (q->getDefaultValue());
        band (0, { { P::frequency, 200 }, { P::gain, 4 } });
        band (1, { { P::frequency, 1000 }, { P::gain, -6 } });
        band (2, { { P::frequency, 5000 }, { P::gain, 2 }, { P::range, -8 } });
        band (3, { { P::shape, 3 }, { P::frequency, 40 }, { P::slope, 12 } });
        graph.choose (-1);
        editor.tick();
        p.tree.copyState();
        p.undo.clearUndoHistory();
        using Keys = juce::ModifierKeys;
        const int left = Keys::leftButtonModifier, ctrl = Keys::commandModifier, alt = Keys::altModifier, sh = Keys::shiftModifier;
        const auto act = [&] (int keys, juce::Point<float> from, juce::Point<float> to, bool lift2 = true)
        {
            const auto now = juce::Time::getCurrentTime();
            const auto one = [&] (juce::Point<float> at, bool moved) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, Keys (left | keys), 0, 0, 0, 0, 0, &graph, &graph, now, from, now, 1, moved); };
            graph.mouseMove (one (from, false));
            graph.mouseDown (one (from, false));
            if (from != to) graph.mouseDrag (one (to, true));
            if (lift2) graph.mouseUp (one (to, from != to));
        };
        const auto tap = [&] (int keys, juce::Point<float> at) { act (keys, at, at); };
        const auto wheel = [&] (int keys, juce::Point<float> at, float by)
        {
            juce::MouseWheelDetails w {};
            w.deltaY = by;
            const auto now = juce::Time::getCurrentTime();
            graph.mouseWheelMove (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, Keys (keys), 0, 0, 0, 0, 0, &graph, &graph, now, at, now, 0, false), w);
        };
        const auto is = [&] (int b, P::Field f, double v, double off = 0.02) { return std::abs (p.value (b, f) - v) <= off * std::max (1.0, std::abs (v)); };
        const auto part = [&] (int b, Graph::Part which) { for (const auto& [name, area] : graph.layout (b, graph.handle (b)).parts) if (name == which) return area.getCentre(); return juce::Point<float> (-99, -99); };
        const auto key = [&] (int code, int keys = 0, juce::juce_wchar c = 0) { graph.keyPressed (juce::KeyPress (code, Keys (keys), c)); };
        const auto write = [&] (const char* text) { for (const char* c = text; *c; ++c) key (*c, 0, (juce::juce_wchar) *c); };

        tap (0, graph.handle (0));
        tap (ctrl, graph.handle (1));
        auto& gain = p.parameter (graph.chosen(), P::gain);
        gain.beginChangeGesture();
        gain.setValueNotifyingHost (gain.convertTo0to1 (-3));
        gain.endChangeGesture();
        check ("a knob changes the whole group in proportion", graph.chosen() == 1 && is (0, P::gain, 2) && is (1, P::gain, -3) && is (2, P::gain, 2));
        auto& place = p.parameter (1, P::place);
        place.beginChangeGesture();
        place.setValueNotifyingHost (place.convertTo0to1 (3));
        place.endChangeGesture();
        check ("a menu sets the whole group", is (0, P::place, 3) && is (2, P::place, 0));
        std::thread ([&] { gain.setValueNotifyingHost (gain.convertTo0to1 (-5)); }).join();
        gain.setValueNotifyingHost (gain.convertTo0to1 (-6));
        check ("automation moves only its own band", is (0, P::gain, 2) && is (1, P::gain, -6));
        graph.apply (P::place, 0);
        set (p, 0, P::gain, 4);

        tap (0, graph.handle (0));
        tap (sh, graph.handle (2));
        check ("Shift-click selects a run", graph.inGroup (0) && graph.inGroup (1) && graph.inGroup (2) && ! graph.inGroup (3));
        tap (0, { 10, 10 });
        check ("clicking the background lets go", graph.chosen() < 0);
        const auto half = [&] (int b) { const auto h = graph.handle (b); return juce::Point<float> (h.x + 22, (h.y + (float) graph.getHeight() / 2) / 2); };
        tap (0, half (1));
        check ("clicking a coloured area selects its band", graph.chosen() == 1);

        tap (alt, graph.handle (1));
        const bool off = p.value (1, P::active) < 0.5f;
        tap (alt, graph.handle (1));
        tap (alt | ctrl, graph.handle (1));
        const bool shaped = is (1, P::shape, 1);
        set (p, 1, P::shape, 0);
        tap (alt | sh, graph.handle (1));
        check ("Alt-click turns off, with Ctrl next shape, with Shift next slope", off && p.value (1, P::active) > 0.5f && shaped && is (1, P::slope, 18));
        set (p, 1, P::slope, 12);

        auto at = graph.handle (1);
        act (alt, at, at.translated (60, 9));
        const bool flat = is (1, P::gain, -6) && p.value (1, P::frequency) > 1100;
        set (p, 1, P::frequency, 1000);
        at = graph.handle (1);
        act (alt, at, at.translated (9, 60));
        check ("Alt keeps a drag to one direction", flat && is (1, P::frequency, 1000) && p.value (1, P::gain) < -7);
        set (p, 1, P::gain, -6);
        at = graph.handle (1);
        act (ctrl, at, at.translated (0, -50));
        check ("Ctrl-drag sets Q", is (1, P::q, std::sqrt (2.0)) && is (1, P::gain, -6) && graph.inGroup (1));
        set (p, 1, P::q, 0.7071f);

        at = graph.marker (2);
        act (0, at, at.translated (0, -30));
        check ("the range marker drags", p.value (2, P::range) > -7.5f && is (2, P::gain, 2) && graph.chosen() == 2);
        set (p, 2, P::range, -8);

        at = graph.handle (1);
        tap (0, at);
        wheel (0, at, 0.2f);
        const bool narrower = p.value (1, P::q) > 0.8f;
        wheel (ctrl, at, 0.5f);
        const bool louder = is (1, P::gain, -3);
        wheel (alt, at, -1);
        const bool deeper = is (1, P::range, -6);
        wheel (alt | ctrl, at, 0.5f);
        check ("the wheel sets Q, with Ctrl gain, with Alt range, with both it trades them", narrower && louder && deeper && is (1, P::gain, 0) && is (1, P::range, -9));
        wheel (0, graph.handle (3), 0.2f);
        const bool steeper = is (3, P::slope, 18);
        key ('z', ctrl);
        check ("the wheel sets the slope of cuts, and can be undone", steeper && is (3, P::slope, 12));
        wheel (sh, graph.handle (3), 0.2f);
        const float finer = p.value (3, P::slope);
        key ('z', ctrl);
        check ("with Shift the wheel finds slopes in between", finer > 12 && finer < 18 && is (3, P::slope, 12));
        tap (0, graph.handle (3));
        editor.tick();
        for (auto* c : editor.getChildren())
            if (auto* s = dynamic_cast<Stepper*> (c); s != nullptr && s->getTitle() == "Slope")
            {
                const auto now2 = juce::Time::getCurrentTime();
                const auto one = [&] (float dx, bool moved) { const auto b = s->getLocalBounds().toFloat().getCentre(); return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), b.translated (dx, 0), Keys (left), 0, 0, 0, 0, 0, s, s, now2, b, now2, 1, moved); };
                s->mouseDown (one (0, false));
                s->mouseDrag (one (10, true));
                s->mouseUp (one (10, true));
                const float dragged = p.value (3, P::slope);
                key ('z', ctrl);
                check ("dragging the slope box gives any slope, as one undo step", dragged > 12 && dragged < 18 && std::abs (dragged - std::round (dragged / 6) * 6) > 0.05f && is (3, P::slope, 12));
                set (p, 3, P::shape, 0);
                editor.tick();
                s->mouseDown (one (0, false));
                s->mouseDrag (one (-250, true));
                s->mouseUp (one (-250, true));
                check ("the slope box stops where the shape stops", is (3, P::slope, 12));
                set (p, 3, P::shape, 3);
                set (p, 3, P::slope, 12);
            }

        set (p, 1, P::range, 0);
        set (p, 1, P::gain, -6);
        set (p, 1, P::q, 0.7071f);
        at = graph.handle (1);
        const auto now = juce::Time::getCurrentTime();
        graph.mouseDoubleClick (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, Keys (left), 0, 0, 0, 0, 0, &graph, &graph, now, at, now, 2, false));
        write ("A4");
        key (juce::KeyPress::tabKey);
        write ("-2.5");
        key (juce::KeyPress::tabKey);
        write ("2");
        key (juce::KeyPress::returnKey);
        check ("double-click a band and type its values", is (1, P::frequency, 440) && is (1, P::gain, -2.5) && is (1, P::q, 2 / std::sqrt (2.0)) && graph.typing() < 0);
        graph.mouseDoubleClick (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), graph.handle (1), Keys (left), 0, 0, 0, 0, 0, &graph, &graph, now, at, now, 2, false));
        write ("99");
        key (juce::KeyPress::escapeKey);
        check ("Escape leaves the value as it was", is (1, P::frequency, 440) && graph.chosen() == 1);

        const auto press = [&] (int b, Graph::Part which, juce::Point<float> by, bool release = true)
        {
            graph.mouseMove (event (graph.handle (b), graph.handle (b), 0));
            const auto spot2 = part (b, which);
            act (0, spot2, spot2 + by, release);
            return spot2;
        };
        press (1, Graph::Part::power, {});
        const bool dark = p.value (1, P::active) < 0.5f;
        press (1, Graph::Part::power, {});
        press (1, Graph::Part::level, { 0, -20 });
        check ("the panel beside a band turns it off and drags its values", dark && p.value (1, P::active) > 0.5f && p.value (1, P::gain) > -1);
        const float was = p.value (1, P::frequency);
        const auto from = press (1, Graph::Part::solo, { 60, 0 }, false);
        const bool heard = p.listen == 1;
        graph.mouseUp (event (from.translated (60, 0), from, 1));
        check ("holding the headphones and dragging searches by ear", heard && p.listen < 0 && p.value (1, P::frequency) > was * 1.2f);
        {
            const float q = p.value (1, P::q);
            const auto at = press (1, Graph::Part::solo, { 0, -48 }, false);
            const bool louder = std::abs (p.soloLevel() - 6) < 0.3 && p.value (1, P::q) == q;
            graph.mouseUp (event (at.translated (0, -48), at, 1));
            p.setSoloLevel (0);
            check ("dragging the headphones up listens louder and leaves the band alone", louder);
        }
        press (1, Graph::Part::solo, {});
        const bool latched = p.listen == 1;
        press (1, Graph::Part::solo, {});
        check ("a short click keeps the headphones on", latched && p.listen < 0);
        press (1, Graph::Part::kill, {});
        check ("the panel removes a band", p.value (1, P::on) < 0.5f);

        graph.choose (0);
        set (p, 0, P::gain, 4);
        graph.split (openwork::eq::Place::left, openwork::eq::Place::right);
        check ("a band splits into left and right", is (0, P::place, 1) && is (1, P::place, 2) && is (1, P::gain, 4) && is (1, P::frequency, 200) && ! graph.canSplit());
        graph.makeMoving (true);
        check ("a band becomes spectral, with its gain as range", is (0, P::gain, 0) && is (0, P::range, 4) && is (0, P::spectral, 1) && is (0, P::sloped, 1) && p.band (0).range > 3.9);
        set (p, 0, P::moving, 0);
        const bool paused = p.band (0).range == 0 && is (0, P::range, 4);
        graph.makeStill();
        check ("dynamics can be paused without losing the range, or cleared", paused && is (0, P::range, 0) && is (0, P::spectral, 0) && is (0, P::moving, 1));

        set (p, 1, P::on, 0);
        set (p, 0, P::frequency, 100);
        graph.choose (0);
        key (juce::KeyPress::rightKey);
        const bool second = graph.chosen() == 2;
        key (juce::KeyPress::rightKey);
        const bool third = graph.chosen() == 3;
        key (juce::KeyPress::leftKey);
        check ("the arrow keys step through bands by frequency", second && third && graph.chosen() == 2);

        const juce::Point<float> empty ((float) graph.getWidth() * 0.62f, 40);
        tap (ctrl, empty);
        check ("Ctrl-click adds a band to the selection", p.value (1, P::on) > 0.5f && graph.inGroup (1) && graph.inGroup (2));
        graph.choose (1);
        graph.removeGroup();
        graph.mouseDoubleClick (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), empty, Keys (left | alt | sh), 0, 0, 0, 0, 0, &graph, &graph, now, empty, now, 2, false));
        check ("Alt and Shift with a double-click make a spectral band", is (1, P::gain, 0) && p.value (1, P::range) > 3 && is (1, P::spectral, 1));
        graph.choose (1);
        graph.removeGroup();
        const auto stands = [&] (juce::Point<float> at, auto&& go)
        {
            graph.choose (-1);
            std::array<bool, openwork::eq::maxBands> old {};
            for (int i = 0; i < openwork::eq::maxBands; ++i) old[(size_t) i] = p.value (i, P::on) > 0.5f;
            go (at);
            int fresh = -1, many = 0;
            for (int i = 0; i < openwork::eq::maxBands; ++i) if (! old[(size_t) i] && p.value (i, P::on) > 0.5f) { fresh = i; ++many; }
            const auto kind = many == 1 ? (int) p.band (fresh).shape : -1;
            const bool moving = fresh >= 0 && std::abs (p.value (fresh, P::range)) > 1;
            if (fresh >= 0) set (p, fresh, P::on, 0);
            return std::pair { kind, moving };
        };
        const auto twice = [&] (juce::Point<float> at) { graph.mouseDoubleClick (event (at, at, 2)); };
        const auto deep = juce::Point<float> ((float) graph.getWidth() * 0.62f, (float) graph.getHeight() * 0.88f);
        check ("a double-click far down makes a notch", stands (deep, twice).first == (int) openwork::eq::Shape::notch);
        check ("Ctrl and Alt with a click make a dynamic band", stands (empty, [&] (juce::Point<float> at) { tap (ctrl | alt, at); }).second);
        const auto once = [&] (juce::Point<float> at) { graph.mouseDown (event (at, at, 1)); graph.mouseUp (event (at, at, 1)); };
        check ("with nothing chosen, one click makes a band, and a second one changes nothing", stands (empty, [&] (juce::Point<float> at) { once (at); twice (at); }).first == (int) openwork::eq::Shape::bell && graph.typing() < 0);
        graph.choose (2);
        check ("with a band chosen, one click only lets it go", stands (empty, [&] (juce::Point<float> at) { graph.choose (2); once (at); }).first == -1);
        graph.choose (2);
        // Graph

        for (auto* q : p.getParameters()) q->setValueNotifyingHost (q->getDefaultValue());
        editor.tick();
        const float wide = (float) graph.getWidth(), mid = (float) graph.getHeight() / 2, low = (float) graph.getHeight() - 10;
        act (0, { wide * 0.5f, low }, { wide * 0.5f, low - 120 });
        const bool closer = graph.lowEdge() > 40 && graph.highEdge() < 8000;
        band (0, { { P::frequency, 700 }, { P::gain, 5 } });
        const auto seen = graph.handle (0);
        act (0, { wide * 0.5f, low }, { wide * 0.4f, low });
        const bool panned = graph.handle (0).x < seen.x - wide * 0.09f;
        graph.mouseDoubleClick (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), { wide * 0.5f, low }, Keys (left), 0, 0, 0, 0, 0, &graph, &graph, now, { wide * 0.5f, low }, now, 2, false));
        check ("the frequency scale zooms, moves and resets", closer && panned && std::abs (graph.lowEdge() - 10) < 0.01 && std::abs (graph.highEdge() - 30000) < 1);
        check ("notes have names", graph.noteName (440) == "A4" && graph.noteName (261.63) == "C4" && graph.noteName (450) == "A4 +39");
        p.show ("keys", 1);
        at = graph.handle (0);
        act (0, at, at.translated (41, 0));
        const double steps = 12 * std::log2 (p.value (0, P::frequency) / 440);
        act (0, { wide * 0.45f, low }, { wide * 0.45f, low });
        const double steps2 = 12 * std::log2 (p.value (0, P::frequency) / 440);
        p.show ("keys", 0);
        check ("with the keys shown, bands snap to notes", std::abs (steps - std::round (steps)) < 0.01 && steps > 7 && std::abs (steps2 - std::round (steps2)) < 0.01 && steps2 < 0);

        p.show ("span", 0);
        set (p, 0, P::gain, 10);
        editor.tick();
        at = graph.handle (0);
        act (0, at, at.translated (0, -75), false);
        for (int i = 0; i < 60; ++i) editor.tick();
        const bool grown = graph.handle (0).y > at.y - 40 && p.value (0, P::gain) > 13;
        graph.mouseUp (event (at, at, 1));
        check ("the range grows while you drag", grown);

        for (auto* q : p.getParameters()) q->setValueNotifyingHost (q->getDefaultValue());
        for (int i = 0; i < 80; ++i) editor.tick();
        graph.sketching = true;
        {
            const auto stroke = [&] (juce::Point<float> a, int phase) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), a, Keys (left), 0, 0, 0, 0, 0, &graph, &graph, now, a, now, 1, phase == 1); };
            const auto y = [&] (float x) { const float a = (x - wide * 0.35f) / 90, c = (x - wide * 0.7f) / 70; return mid - 90 * std::exp (-a * a) + 60 * std::exp (-c * c); };
            graph.mouseDown (stroke ({ 2, y (2) }, 0));
            for (float x = 2; x < wide - 2; x += 9) graph.mouseDrag (stroke ({ x, y (x) }, 1));
            for (float x = wide - 2; x > wide * 0.8f; x -= 9) graph.mouseDrag (stroke ({ x, 30 }, 1));
            graph.mouseUp (stroke ({ wide * 0.8f, 30 }, 1));
            int count = 0;
            for (int i = 0; i < 24; ++i) count += p.value (i, P::on) > 0.5f;
            float off = 0;
            for (float x = 20; x < wide * 0.78f; x += 20) off = std::max (off, std::abs (graph.onLine (x).y - y (x)));
            std::printf ("     sketch: %d bands, %.1f pixels off at most\n", count, off);
            check ("a sketched curve becomes a few bands", count >= 2 && count <= 6 && off < 14 && ! graph.sketching);
            key ('z', ctrl);
            count = 0;
            for (int i = 0; i < 24; ++i) count += p.value (i, P::on) > 0.5f;
            check ("one undo removes the sketch", count == 0);
            graph.choose (-1);
            graph.mouseDown (stroke ({ wide * 0.2f, mid - 60 }, 0));
            for (float x = wide * 0.2f; x < wide * 0.8f; x += 9) graph.mouseDrag (stroke ({ x, y (x) - 60 * (x < wide * 0.21f) }, 1));
            graph.mouseUp (stroke ({ wide * 0.8f, y (wide * 0.8f) }, 1));
            count = 0;
            for (int i = 0; i < 24; ++i) count += p.value (i, P::on) > 0.5f;
            check ("dragging across an empty graph sketches too", count >= 1 && ! graph.sketching);
            key ('z', ctrl);
        }
        {
            using Points = std::vector<juce::Point<float>>;
            const auto clean = [&] { for (auto* q : p.getParameters()) q->setValueNotifyingHost (q->getDefaultValue()); graph.mouseDoubleClick (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), { wide * 0.5f, low }, Keys (left), 0, 0, 0, 0, 0, &graph, &graph, now, { wide * 0.5f, low }, now, 2, false)); for (int i = 0; i < 80; ++i) editor.tick(); };
            const auto draw = [&] (const Points& points)
            {
                const auto pen = [&] (juce::Point<float> a) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), a, Keys (left), 0, 0, 0, 0, 0, &graph, &graph, now, points[0], now, 1, true); };
                graph.sketching = true;
                graph.mouseDown (pen (points[0]));
                for (const auto& a : points) graph.mouseDrag (pen (a));
                graph.mouseUp (pen (points.back()));
                editor.tick();
            };
            const auto along = [&] (auto&& y, bool leftward = false) { Points all; for (float x = 6; x < wide - 6; x += 5 + 6 * random.nextFloat()) all.push_back ({ x, y (x) + (random.nextFloat() - 0.5f) * 3 }); if (leftward) std::reverse (all.begin(), all.end()); return all; };
            float where = 0;
            const auto gap = [&] (auto&& y, float a = 20, float b = 0) { float off = 0; for (float x = a; x < (b > 0 ? b : wide - 20); x += 8) if (const float o = std::abs (graph.onLine (x).y - y (x)); o > off) { off = o; where = x / wide; } return off; };
            const auto humps = [&] (float x) { float v = mid; for (int k = 0; k < 5; ++k) { const float a = (x / wide - (0.1f + 0.2f * (float) k)) / 0.06f; v += (k % 2 ? 70.0f : -70.0f) * std::exp (-a * a); } return v; };
            const auto told = [&] (const char* name, float off, float most) { std::printf ("     %s: %.1f pixels off at most, at %.0f Hz\n", name, off, 10 * std::pow (3000.0, where)); check (name, off < most); };

            clean();
            draw (along (humps));
            told ("a sketch with five humps is followed", gap (humps), 16);
            clean();
            draw (along (humps, true));
            told ("a sketch from right to left is followed", gap (humps), 16);
            clean();
            auto start = along (humps);
            for (float x : { 1.0f, 5.0f, 9.0f }) start.insert (start.begin(), { 6 + x, humps (6 + x) });
            start.insert (start.begin(), { 16, humps (16) });
            draw (start);
            told ("a first twitch the wrong way does not spoil a sketch", gap (humps), 16);
            clean();
            auto again = along ([&] (float x) { return x < wide * 0.5f ? humps (x) : mid - 100; });
            for (float x = wide - 6; x > wide * 0.45f; x -= 12) again.push_back ({ x, mid });
            for (float x = wide * 0.45f; x < wide - 6; x += 7) again.push_back ({ x, humps (x) });
            draw (again);
            told ("going back erases, and the new part counts", gap (humps), 16);
            clean();
            band (0, { { P::frequency, 200 }, { P::gain, 8 }, { P::q, 2 } });
            band (1, { { P::shape, 2 }, { P::frequency, 5000 }, { P::gain, -5 } });
            draw (along (humps));
            told ("a sketch over existing bands is followed", gap (humps), 16);
            clean();
            act (0, { wide * 0.5f, low }, { wide * 0.5f, low - 60 });
            draw (along (humps));
            told ("a sketch in a zoomed view is followed", gap (humps, wide * 0.05f, wide * 0.95f), 16);
            clean();
            const auto spike = [&] (float x) { const float a = (x - wide * 0.4f) / 24; return mid - 110 * std::exp (-a * a); };
            draw (along (spike));
            told ("a narrow peak keeps its height", gap (spike), 16);
            clean();
        }
        {
            std::vector<float> shaky (260, -1.0f);
            for (int i = 20; i < 240; ++i) shaky[(size_t) i] = 200 - 80 * std::exp (-std::pow ((float) (i - 120) / 25, 2.0f)) + (random.nextFloat() - 0.5f) * 14;
            const auto calm = Graph::smoothed (shaky);
            float rough = 0, bent = 0;
            for (int i = 40; i < 220; ++i)
            {
                rough = std::max (rough, std::abs (calm[(size_t) i - 1] - 2 * calm[(size_t) i] + calm[(size_t) i + 1]));
                bent = std::max (bent, std::abs (calm[(size_t) i] - (200 - 80 * std::exp (-std::pow ((float) (i - 120) / 25, 2.0f)))));
            }
            std::printf ("     shaky line: bends %.2f pixels a step, %.1f off the intended line\n", rough, bent);
            check ("a shaky hand gives a smooth line", rough < 1.2f && bent < 7 && calm[19] < 0 && calm[240] < 0);
        }

        p.listen = -1;
        int beat = 0;
        for (int k = 0; k < 260; ++k)
        {
            for (int i = 0; i < 512; ++i, ++beat)
            {
                const float v = (random.nextFloat() - 0.5f) * 0.02f + 0.2f * (float) std::sin (2 * juce::MathConstants<double>::pi * 1500 * beat / 48000);
                buffer.setSample (0, i, v);
                buffer.setSample (1, i, -v);
            }
            p.processBlock (buffer, midi);
            editor.tick();
        }
        int which = -1;
        for (int i = 0; i < graph.peaksFound(); ++i)
            if (std::abs (graph.toHertz (graph.peakSpot (i).x) - 1500) < 60) which = i;
        check ("a peak is found, even in sound that is only in the sides", which >= 0);
        if (which >= 0)
        {
            const auto spot3 = graph.peakSpot (which);
            graph.mouseMove (event (spot3, spot3, 0));
            for (int i = 0; i < 10; ++i) editor.tick();
            const bool early = graph.rests();
            for (int i = 0; i < 60; ++i) editor.tick();
            const bool held = graph.rests();
            const auto away = juce::Point<float> (spot3.x, spot3.y > (float) graph.getHeight() / 2 ? spot3.y - 120 : spot3.y + 120);
            graph.mouseMove (event (away, away, 0));
            for (int i = 0; i < 4; ++i) editor.tick();
            check ("the spectrum holds still while the mouse rests on it", ! early && held && ! graph.rests());
            graph.mouseMove (event (spot3, spot3, 0));
            act (0, spot3, spot3.translated (5, 60));
            check ("a peak can be grabbed and pulled down", p.value (0, P::on) > 0.5f && std::abs (p.value (0, P::frequency) - 1500) < 60 && p.value (0, P::gain) < -2 && p.value (0, P::q) > 1);
        }
        for (auto* q : p.getParameters()) q->setValueNotifyingHost (q->getDefaultValue());
        band (0, { { P::frequency, 300 }, { P::gain, 6 }, { P::place, 1 } });
        const auto both = graph.onLine (graph.handle (0).x);
        const float right = mid;
        editor.tick();
        act (0, { graph.handle (0).x, right }, { graph.handle (0).x, right + 40 });
        check ("left and right have their own lines, and new bands join the line you click", both.y < mid - 30 && is (1, P::place, 2) && p.value (1, P::gain) < -1);
        for (auto* q : p.getParameters()) q->setValueNotifyingHost (q->getDefaultValue());
        band (1, { { P::shape, 1 }, { P::frequency, 110 }, { P::gain, 3.5f } });
        band (2, { { P::frequency, 420 }, { P::gain, -4 }, { P::q, 1.4f } });
        band (3, { { P::frequency, 2800 }, { P::gain, 2.5f }, { P::q, 1.1f }, { P::range, -6 }, { P::threshold, -50 } });
        band (4, { { P::shape, 2 }, { P::frequency, 9000 }, { P::gain, 4 }, { P::place, argc > 3 ? 3.0f : 0.0f } });
        if (argc > 3) p.show ("keys", 1);
        graph.choose (-1);
    }

    // The smart panel

    {
        std::vector<float> kept;
        for (auto* q : p.getParameters()) kept.push_back (q->getValue());
        for (auto* q : p.getParameters()) q->setValueNotifyingHost (q->getDefaultValue());
        for (int i = 0; i < 60; ++i) { play (2); editor.tick(); }
        const auto count = [&] { int n = 0; for (int i = 0; i < openwork::eq::maxBands; ++i) n += p.value (i, P::on) > 0.5f ? 1 : 0; return n; };
        auto& h = editor.helper;
        std::array<double, 12> pole {}, state {};
        std::array<openwork::SvfState, 2> memory;
        double wobble = 0;
        juce::int64 clock = 0;
        const auto low = openwork::SvfCoefficients::from (openwork::eq::design (openwork::eq::Shape::bell, 2, 250, 14, 0.8, 48000).digital[0]);
        const auto thin = openwork::SvfCoefficients::from (openwork::eq::design (openwork::eq::Shape::bell, 2, 1800, 14, 22, 48000).digital[0]);
        for (int i = 0; i < 12; ++i) pole[(size_t) i] = std::exp (-2 * juce::MathConstants<double>::pi * 8 * std::exp2 (i) / 48000);
        double heardIn = 0, heardOut = 0;
        const auto music = [&] (int blocks)
        {
            for (int k2 = 0; k2 < blocks; ++k2)
            {
                double in = 0;
                for (int i = 0; i < 512; ++i, ++clock)
                {
                    const double x = random.nextDouble() - 0.5;
                    double sum = 0;
                    for (size_t n = 0; n < 12; ++n) sum += state[n] = pole[n] * state[n] + (1 - pole[n]) * std::pow (2.0, (double) (11 - n) * 0.5) * x;
                    wobble = memory[1].tick (memory[0].tick (sum, low), thin) * 0.25 + 0.02 * std::sin (2 * juce::MathConstants<double>::pi * 330 * (double) (clock % 4800000) / 48000);
                    in += wobble * wobble;
                    buffer.setSample (0, i, (float) wobble);
                    buffer.setSample (1, i, (float) wobble);
                }
                p.processBlock (buffer, midi);
                heardIn = in;
                heardOut = 0;
                for (int i = 0; i < 512; ++i) heardOut += std::pow (buffer.getSample (0, i), 2);
                if (k2 % 3 == 0) editor.tick();
            }
        };
        editor.help (true);
        check ("the smart panel opens, and offers nothing yet", h.isVisible() && h.trial().empty());
        h.choose ("Pink noise");
        h.listenNow (true);
        music (2400);
        h.listenNow (false);
        check ("it has listened", h.heard());
        const auto trial = h.trial();
        for (const auto& b : trial) std::printf ("     offered: %.0f Hz, %+.1f dB, Q %.2f\n", b.frequency, b.gain, b.q);
        check ("match offers a cut where the sound is too strong", std::any_of (trial.begin(), trial.end(), [] (const auto& b) { return std::abs (std::log2 (b.frequency / 250)) < 0.4 && b.gain < -7; }));
        check ("a trial is audible before anything is kept", count() == 0 && p.attempting (openwork::eq::maxBands - 1) && p.band (openwork::eq::maxBands - 1).on);
        h.amount (50);
        check ("half the amount, about half the cut", ! h.trial().empty() && h.trial()[0].gain > -9 && h.trial()[0].gain < -3);
        h.amount (100);
        const auto low2 = graph.boundSpot (true);
        graph.mouseDown (event (low2, low2, 1));
        graph.mouseDrag (event (low2.translated (300, 0), low2, 1));
        graph.mouseUp (event (low2.translated (300, 0), low2, 1));
        editor.tick();
        check ("dragging the edge past the bump leaves it alone", std::none_of (h.trial().begin(), h.trial().end(), [] (const auto& b) { return b.frequency < 300; }) && count() == 0);
        graph.mouseDown (event (graph.boundSpot (true), graph.boundSpot (true), 1));
        graph.mouseDrag (event (low2, graph.boundSpot (true), 1));
        graph.mouseUp (event (low2, graph.boundSpot (true), 1));
        if (argc > 2)
        {
            const auto shot = [&] (const juce::String& name) { const auto f = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (argv[1])).getSiblingFile (name); f.deleteFile(); juce::FileOutputStream out (f); juce::PNGImageFormat().writeImageToStream (editor.createComponentSnapshot (editor.getLocalBounds()), out); };
            h.choose ("Any music");
            music (120);
            shot ("smart-match.png");
            h.turnTo (Helper::resonances);
            for (int i = 0; i < h.ringCount(); ++i) if (std::abs (h.ringAt (i) - 1800) < 40) h.judge (i, 1);
            music (30);
            shot ("smart-rings.png");
            for (int i = 0; i < h.ringCount(); ++i) h.judge (i, 0);
            h.turnTo (Helper::cuts);
            editor.tick();
            shot ("smart-cuts.png");
            h.turnTo (Helper::match);
            h.choose ("Pink noise");
        }
        p.onlyChange = true;
        h.leave();
        editor.help (true);
        p.onlyChange = true;
        for (int i = 0; i < openwork::eq::maxBands; ++i) p.attempt (i, nullptr);
        music (20);
        check ("hearing only the change is silent when nothing changes", heardOut < heardIn * 1e-8);
        p.onlyChange = false;
        h.amount (100);
        const auto offered = h.trial().size();
        h.keep();
        check ("keep turns them into normal bands", offered > 0 && count() == (int) offered);
        for (const auto& b : h.trial()) std::printf ("     still offered: %.0f Hz, %+.1f dB\n", b.frequency, b.gain);
        check ("after that little is left to correct", std::all_of (h.trial().begin(), h.trial().end(), [] (const auto& b) { return std::abs (b.gain) < 1.6; }));
        p.tree.copyState();
        p.undo.undo();
        editor.tick();
        check ("one undo removes them", count() == 0);

        h.turnTo (Helper::resonances);
        int at2 = -1;
        for (int i = 0; i < h.ringCount(); ++i) { std::printf ("     found: %.0f Hz\n", h.ringAt (i)); if (std::abs (h.ringAt (i) - 1800) < 40) at2 = i; }
        check ("the resonance is found", at2 >= 0 && h.trial().empty());
        h.judge (at2, 1);
        check ("a cut that works only while it rings", h.trial().size() == 1 && h.trial()[0].range < -4 && std::abs (h.trial()[0].gain) < 0.01);
        h.judge (at2, 2);
        check ("leaving it removes the cut", h.trial().empty());

        juce::MemoryBlock session;
        p.getStateInformation (session);
        EqProcessor again;
        again.setStateInformation (session.getData(), (int) session.getSize());
        again.prepareToPlay (48000, 512);
        const std::unique_ptr<juce::AudioProcessorEditor> other (again.createEditor());
        auto& second = dynamic_cast<EqEditor&> (*other);
        second.help (true);
        check ("what it heard is kept with the session", second.helper.heard() && second.helper.ringCount() == h.ringCount() && second.helper.trial().size() > 0 && second.helper.target() == "Pink noise");

        {
            EqProcessor many;
            many.setStateInformation (session.getData(), (int) session.getSize());
            many.prepareToPlay (48000, 512);
            auto notes = juce::JSON::parse (many.tree.state.getProperty ("view_smart").toString());
            juce::Array<juce::var> rings;
            for (double hz : { 310.0, 900.0, 1800.0, 5200.0 })
            {
                auto* r = new juce::DynamicObject();
                for (const auto& [name, v] : { std::pair { "hz", hz }, { "q", 14.0 }, { "over", 8.0 }, { "state", 0.0 } }) r->setProperty (name, v);
                r->setProperty ("note", hz < 400);
                rings.add (juce::var (r));
            }
            notes.getDynamicObject()->setProperty ("rings", rings);
            many.tree.state.setProperty ("view_smart", juce::JSON::toString (notes, true), nullptr);
            const std::unique_ptr<juce::AudioProcessorEditor> window (many.createEditor());
            auto& e = dynamic_cast<EqEditor&> (*window);
            e.help (true);
            auto& all = e.helper;
            all.turnTo (Helper::resonances);
            check ("four peaks offer cut all and leave all", all.ringCount() == 4 && all.offersAll() && all.trial().empty());
            all.judgeAll (1);
            check ("cut all cuts every one", all.every (1) && all.trial().size() == 4);
            all.judge (1, 2);
            check ("one of them can still be left", ! all.every (1) && all.trial().size() == 3);
            if (argc > 2) { const auto f = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (argv[1])).getSiblingFile ("smart-all.png"); f.deleteFile(); juce::FileOutputStream out (f); juce::PNGImageFormat().writeImageToStream (window->createComponentSnapshot (window->getLocalBounds()), out); }
            all.judgeAll (2);
            check ("leave all takes every cut away", all.every (2) && all.trial().empty());
            all.judgeAll (1);
            all.keep();
            int bands = 0;
            for (int i = 0; i < openwork::eq::maxBands; ++i) bands += many.band (i).on && ! many.attempting (i);
            many.tree.copyState();
            many.undo.undo();
            e.tick();
            int left = 0;
            for (int i = 0; i < openwork::eq::maxBands; ++i) left += many.band (i).on && ! many.attempting (i);
            check ("keep makes four bands, and one undo removes them", bands == 4 && left == 0);
        }

        const auto wav = juce::File::createTempFile (".wav");
        {
            juce::WavAudioFormat format;
            std::unique_ptr<juce::OutputStream> stream (wav.createOutputStream());
            const auto writer = format.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (48000).withNumChannels (2).withBitsPerSample (24));
            for (int i = 0; i < 1200; ++i) { music (1); writer->writeFromAudioSampleBuffer (buffer, 0, 512); }
        }
        {
            EqProcessor both;
            both.enableAllBuses();
            both.prepareToPlay (48000, 512);
            const std::unique_ptr<juce::AudioProcessorEditor> window (both.createEditor());
            auto& e = dynamic_cast<EqEditor&> (*window);
            e.help (true);
            e.helper.choose ("Pink noise");
            juce::AudioBuffer<float> four (both.getTotalNumInputChannels(), 512);
            double dull = 0;
            const auto hear = [&] (float side)
            {
                e.helper.listenToBoth();
                for (int k2 = 0; k2 < 2400; ++k2)
                {
                    for (int i = 0; i < 512; ++i)
                    {
                        const double x = random.nextDouble() - 0.5;
                        dull += 0.05 * (random.nextDouble() - 0.5 - dull);
                        for (int c = 0; c < four.getNumChannels(); ++c) four.setSample (c, i, (float) (c < 2 ? 0.2 * x : side * dull));
                    }
                    both.processBlock (four, midi);
                    if (k2 % 3 == 0) e.tick();
                }
                e.helper.listenNow (false);
            };
            hear (0);
            check ("match keeps its target when the sidechain is silent", e.helper.heard() && e.helper.target() == "Pink noise");
            hear (1);
            const auto& made = e.helper.trial();
            check ("match hears the sound and the sidechain together", four.getNumChannels() == 4 && e.helper.heard() && e.helper.target() == "Sidechain" && std::any_of (made.begin(), made.end(), [] (const auto& b) { return b.gain < -2 && b.frequency > 1500; }));
        }
        h.turnTo (Helper::match);
        h.drop ({ wav.getFullPathName() });
        for (int i = 0; i < 3000 && h.reading(); ++i) { juce::Thread::sleep (20); editor.tick(); }
        check ("a dropped recording becomes the target", ! h.reading() && h.target() == wav.getFileNameWithoutExtension());
        h.turnTo (Helper::width);
        check ("width asks for a stereo recording when the target is mono", h.trial().empty());
        {
            const auto make = [&] (double sides)
            {
                const auto file = juce::File::createTempFile (".wav");
                juce::WavAudioFormat format;
                std::unique_ptr<juce::OutputStream> stream (file.createOutputStream());
                const auto writer = format.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (48000).withNumChannels (2).withBitsPerSample (24));
                juce::Random mid (5), side (6);
                for (int k2 = 0; k2 < 1200; ++k2)
                {
                    for (int i = 0; i < 512; ++i)
                    {
                        const double m = mid.nextDouble() - 0.5, s = sides * (side.nextDouble() - 0.5);
                        buffer.setSample (0, i, (float) (0.4 * (m + s)));
                        buffer.setSample (1, i, (float) (0.4 * (m - s)));
                    }
                    if (k2 < 600 && sides < 0.3) { auto copy = buffer; juce::MidiBuffer none; p.processBlock (copy, none); if (k2 % 3 == 0) editor.tick(); }
                    writer->writeFromAudioSampleBuffer (buffer, 0, 512);
                }
                return file;
            };
            h.listenNow (true);
            const auto narrow = make (0.2);
            h.listenNow (false);
            const auto broad = make (0.4);
            h.drop ({ broad.getFullPathName() });
            for (int i = 0; i < 3000 && h.reading(); ++i) { juce::Thread::sleep (20); editor.tick(); }
            h.choose (h.target());
            double most = 0;
            for (const auto& b : h.trial()) most = juce::jmax (most, b.gain);
            check ("width offers to lift the sides towards a wider recording", ! h.trial().empty() && h.trial().size() <= 4 && most > 3 && most < 9 && std::all_of (h.trial().begin(), h.trial().end(), [] (const auto& b) { return b.place == openwork::eq::Place::side; }));
            if (argc > 2) { for (int i = 0; i < 40; ++i) { play (1); editor.tick(); juce::Thread::sleep (5); } const auto f = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (argv[1])).getSiblingFile ("smart-width.png"); f.deleteFile(); juce::FileOutputStream out (f); juce::PNGImageFormat().writeImageToStream (editor.createComponentSnapshot (editor.getLocalBounds()), out); }
            const int offers = (int) h.trial().size();
            h.keep();
            int onSides = 0;
            for (int i = 0; i < openwork::eq::maxBands; ++i) onSides += p.value (i, P::on) > 0.5f && p.band (i).place == openwork::eq::Place::side ? 1 : 0;
            check ("  and keeps them as normal bands on the sides", onSides == offers);
            p.tree.copyState();
            p.undo.undo();
            for (const auto& f : { narrow, broad }) f.deleteFile();
        }
        wav.deleteFile();
        h.cancel();
        check ("cancel forgets everything", ! h.heard() && h.trial().empty() && ! p.attempting (openwork::eq::maxBands - 1));
        editor.help (false);
        int next = 0;
        for (auto* q : p.getParameters()) q->setValueNotifyingHost (kept[(size_t) next++]);
        editor.tick();
    }

    {
        std::vector<float> kept;
        for (auto* q : p.getParameters()) kept.push_back (q->getValue());
        for (auto* q : p.getParameters()) q->setValueNotifyingHost (q->getDefaultValue());
        editor.tick();
        graph.chooseRest (true);
        check ("everything else cannot be chosen before it is added", ! graph.restChosen());
        p.put ("rest", 1);
        graph.chooseRest (true);
        editor.tick();
        check ("once added, it covers everything", graph.restChosen() && graph.restCovers() == "Covers everything");
        set (p, 0, P::frequency, 200); set (p, 0, P::range, -4); set (p, 0, P::q, 1); set (p, 0, P::on, 1);
        set (p, 1, P::frequency, 3000); set (p, 1, P::range, 4); set (p, 1, P::q, 0.7f); set (p, 1, P::on, 1);
        std::printf ("     %s\n", graph.restCovers().toRawUTF8());
        check ("beside two bands it covers three parts", graph.restCovers().containsChar (',') && graph.restCovers().startsWith ("Covers up to"));
        const auto at = graph.restSpot(), to = at.translated (0, -40);
        const float before = p.value ("restrange");
        graph.mouseDown (event (at, at, 1));
        graph.mouseDrag (event (to, at, 1));
        graph.mouseUp (event (to, at, 1));
        check ("dragging the dot sets its range", graph.restSpot().getDistanceFrom (to) < 1.5f && p.value ("restrange") < before - 1 && graph.chosen() < 0);
        graph.mouseDown (event (graph.handle (0), graph.handle (0), 1));
        graph.mouseUp (event (graph.handle (0), graph.handle (0), 1));
        check ("choosing a band lets go of it", ! graph.restChosen() && graph.chosen() == 0);
        graph.chooseRest (true);
        check ("and the other way round", graph.restChosen() && graph.chosen() < 0);
        p.put ("restthreshold", -40);
        p.put ("restattack", 1);
        loud = 1;
        std::array<double, 3> down {};
        for (int mode = 0; mode < 3; ++mode)
        {
            p.put ("mode", (float) mode);
            play (60);
            for (int k = 0; k < 40; ++k) { play (1); down[(size_t) mode] += p.restGain() / 40; }
        }
        std::printf ("     everything else by phase mode: %.2f, %.2f, %.2f dB\n", down[0], down[1], down[2]);
        check ("it does the same in every phase mode", down[0] < -3 && std::abs (down[0] - down[1]) < 1 && std::abs (down[0] - down[2]) < 1);
        p.put ("mode", 0);
        play (4);
        p.refreshLatency();
        check ("and adds no delay", p.getLatencySamples() == 0);
        if (argc > 1)
        {
            for (int i = 0; i < 40; ++i) { play (3); editor.tick(); }
            const auto f = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (argv[1])).getSiblingFile ("rest.png");
            f.deleteFile();
            juce::FileOutputStream out (f);
            juce::PNGImageFormat().writeImageToStream (editor.createComponentSnapshot (editor.getLocalBounds()), out);
        }
        graph.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey));
        check ("Delete removes it", ! p.Base::on ("rest") && ! graph.restChosen());
        size_t next = 0;
        for (auto* q : p.getParameters()) q->setValueNotifyingHost (kept[next++]);
        editor.tick();
    }

    if (argc > 1)
    {
        graph.choose (3);
        loud = 0.3f;
        for (int i = 0; i < 40; ++i) { play (3); editor.tick(); }
        p.restartMeters();
        for (int i = 0; i < 20; ++i) { play (3); editor.tick(); }
        const auto start = juce::Time::getMillisecondCounterHiRes();
        for (int i = 0; i < 20; ++i) editor.createComponentSnapshot (editor.getLocalBounds());
        std::printf ("     full window draws in %.1f ms\n", (juce::Time::getMillisecondCounterHiRes() - start) / 20);
        if (argc > 2) { graph.mouseMove (event (graph.handle (2), graph.handle (2), 0)); editor.tick(); }
        const juce::File file (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (editor.createComponentSnapshot (editor.getLocalBounds()), out);
    }
    if (argc > 4)
    {
        for (auto* q : p.getParameters()) q->setValueNotifyingHost (q->getDefaultValue());
        graph.choose (-1);
        for (int i = 0; i < 80; ++i) editor.tick();
        const juce::File folder (argv[4]);
        const auto save = [&] (const juce::String& name)
        {
            const auto file = folder.getChildFile (name + ".png");
            file.deleteFile();
            juce::FileOutputStream out (file);
            juce::PNGImageFormat().writeImageToStream (editor.createComponentSnapshot (editor.getLocalBounds()), out);
        };
        const float wide = (float) graph.getWidth(), mid = (float) graph.getHeight() / 2;
        const auto y = [&] (float x) { const float a = (x - wide * 0.3f) / 100, c = (x - wide * 0.62f) / 80; return mid - 110 * std::exp (-a * a) + 90 * std::exp (-c * c) - 50 / (1 + std::exp ((wide * 0.82f - x) / 25)) + (random.nextFloat() - 0.5f) * 9; };
        graph.sketching = true;
        const auto now = juce::Time::getCurrentTime();
        const auto pen = [&] (float x) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), { x, y (x) }, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 0, 0, 0, 0, 0, &graph, &graph, now, { x, y (x) }, now, 1, true); };
        graph.mouseDown (pen (40));
        for (float x = 40; x < wide - 40; x += 7)
        {
            graph.mouseDrag (pen (x));
            if ((int) (x / 7) % 2 == 0) editor.tick();
            if (x < wide * 0.7f && x + 7 >= wide * 0.7f) save ("sketch-1");
        }
        graph.mouseUp (pen (wide - 40));
        float off = 0;
        for (float x = 60; x < wide - 60; x += 20) off = std::max (off, std::abs (graph.onLine (x).y - y (x)));
        std::printf ("     bands against the drawn line after a dynamic band was removed: %.1f pixels off at most\n", off);
        check ("a removed dynamic band leaves nothing behind in the picture", off < 16);
        for (int i = 1; i <= 60; ++i) { editor.tick(); if (i == 5 || i == 10 || i == 60) save ("sketch-" + juce::String (i == 5 ? 2 : i == 10 ? 3 : 4)); }
    }
    {
        std::unique_ptr<juce::AudioProcessor> fresh (createPluginFilter());
        auto& e = dynamic_cast<P&> (*fresh);
        const auto turn = [&e] (const char* id, float v) { auto* q = e.tree.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
        const auto through = [&] (double hz, float middle, float sides)
        {
            e.prepareToPlay (48000, 512);
            double m = 0, d = 0;
            int at = 0;
            for (int k = 0; k < 200; ++k)
            {
                for (int i = 0; i < 512; ++i, ++at)
                {
                    const float x = (float) std::sin (2 * juce::MathConstants<double>::pi * hz * at / 48000);
                    buffer.setSample (0, i, x * (middle + sides));
                    buffer.setSample (1, i, x * (middle - sides));
                }
                e.processBlock (buffer, midi);
                if (k < 100) continue;
                for (int i = 0; i < 512; ++i)
                {
                    const double a = buffer.getSample (0, i), b = buffer.getSample (1, i);
                    m += (a + b) * (a + b) / 4;
                    d += (a - b) * (a - b) / 4;
                }
            }
            return std::array<double, 2> { 10 * std::log10 (m / 25600 / (middle * middle)), 10 * std::log10 (d / 25600 / (sides * sides)) };
        };
        bool low = true, crossed = true;
        for (int mode = 0; mode < 3; ++mode)
        {
            turn ("mode", (float) mode);
            turn ("lowmono", 120);
            const auto deep = through (60, 0.2f, 0.2f), high = through (2000, 0.2f, 0.2f);
            std::printf ("     low mono, phase mode %d: at 60 Hz middle %.2f, sides %.2f dB, at 2 kHz sides %.2f dB\n", mode, deep[0], deep[1], high[1]);
            low = low && std::abs (deep[0]) < 0.1 && std::abs (deep[1] + 24.61) < 0.3 && std::abs (high[1]) < 0.1;
            turn ("lowmono", 19);
            set (e, 0, P::on, 1);
            set (e, 0, P::place, 4);
            set (e, 0, P::range, -12);
            set (e, 0, P::threshold, -40);
            set (e, 0, P::crossed, 1);
            const auto loud = through (1000, 0.4f, 0.001f), calm = through (1000, 0.0001f, 0.4f);
            std::printf ("     sides hear the middle, phase mode %d: loud middle %.2f, quiet middle %.2f dB\n", mode, loud[1], calm[1]);
            crossed = crossed && std::abs (loud[1] + 12) < 0.3 && std::abs (loud[0]) < 0.05 && std::abs (calm[1]) < 0.05;
            set (e, 0, P::on, 0);
        }
        check ("low mono lowers only the deep sides in every phase mode", low);
        check ("a side band moved by the middle works in every phase mode", crossed);
        turn ("mode", 0);
        turn ("lowmono", 120);
        e.prepareToPlay (48000, 512);
        check ("low mono adds no delay", e.getLatencySamples() == 0);
    }
    if (argc > 1) return good ? 0 : 1;
    Bench b (true);
    {
        using Set = juce::AudioChannelSet;
        using P = EqProcessor;
        const auto lift = [] (P& q, float group, float place, float mode, float spectral)
        {
            for (const auto& [f, v] : std::initializer_list<std::pair<P::Field, float>> { { P::on, 1.0f }, { P::frequency, 1000.0f }, { P::gain, spectral > 0 ? 0.0f : -9.0f }, { P::range, spectral > 0 ? -9.0f : 0.0f }, { P::threshold, -80.0f }, { P::q, 0.5f }, { P::spectral, spectral }, { P::reach, group }, { P::place, place } }) q.put (P::id (0, f), v);
            q.put ("mode", mode);
        };
        bool right = true;
        for (float mode : { 0.0f, 1.0f, 2.0f })
            for (float spectral : { 0.0f, 1.0f })
                for (int group : { 0, 1, 3, 5, 7, 8, (int) Speakers::frontal, (int) Speakers::surrounds, (int) Speakers::topsFront, (int) Speakers::topsRear })
                {
                    Surround s (Set::create7point1point4());
                    lift (dynamic_cast<P&> (s.p()), (float) group, 0, mode, spectral);
                    const auto out = s.tones (120, std::vector<double> (12, -12));
                    for (const auto& pair : s.p().speakers().pairs)
                        for (int c : { pair.a, pair.b })
                            if (c >= 0)
                            {
                                const double change = out[(size_t) c] + 12;
                                const bool fine = Speakers::covers (group, pair) ? change < -6 : std::abs (change) < 0.02;
                                if (! fine) std::printf ("     mode %.0f, spectral %.0f, %s: channel %d by %.2f dB\n", mode, spectral, Speakers::groupName (group).toRawUTF8(), c, change);
                                right = right && fine;
                            }
                }
        b.check ("a band reaches exactly its speakers, in every phase mode, spectral or not", right);
        for (const auto& [set, group] : { std::pair { Set::create5point1(), (int) Speakers::notLfe }, std::pair { Set::stereo(), 0 } })
        {
            Surround fresh (set);
            std::unique_ptr<juce::AudioProcessorEditor> window (fresh.p().createEditor());
            auto& own = dynamic_cast<EqEditor&> (*window);
            own.graph.mouseDoubleClick (press (own.graph, own.graph.getLocalBounds().toFloat().getCentre()));
            b.check ("a new band leaves the LFE out", dynamic_cast<P&> (fresh.p()).value (0, P::on) > 0.5f && dynamic_cast<P&> (fresh.p()).group (0) == group);
        }
        Surround s (Set::create5point1());
        lift (dynamic_cast<P&> (s.p()), 0, 2, 0, 0);
        const auto rights = s.tones (60, std::vector<double> (6, -12));
        b.check ("a band on the right leaves the centre and the left speakers alone", rights[(size_t) s.at ("R")] < -18 && rights[(size_t) s.at ("Rs")] < -18 && std::abs (rights[(size_t) s.at ("C")] + 12) < 0.02 && std::abs (rights[(size_t) s.at ("Ls")] + 12) < 0.02);
        Surround two (Set::stereo());
        lift (dynamic_cast<P&> (two.p()), 6, 0, 0, 0);
        const auto rests = two.tones (60, { -12, -12 });
        b.check ("a band for the rear rests in stereo", std::abs (rests[0] + 12) < 0.02);
        two.p().put (P::id (0, P::reach), Speakers::notLfe);
        b.check ("a band for all but the LFE works in stereo", two.tones (60, { -12, -12 })[0] < -18);
        two.p().put (P::id (0, P::reach), Speakers::frontal);
        b.check ("  and so does one for the front", two.tones (60, { -12, -12 })[0] < -18);
        const auto wide = Speakers::of (Set::create9point1point6()), plain = Speakers::of (Set::create5point1());
        b.check ("only groups that add something are offered", wide.offers (Speakers::topsMiddle) && wide.offers (Speakers::surrounds) && ! plain.offers (Speakers::surrounds) && plain.reaches (Speakers::surrounds) && ! plain.reaches (Speakers::topsRear));
        Surround shown (Set::create7point1point4());
        lift (dynamic_cast<P&> (shown.p()), 7, 0, 0, 0);
        shown.window (b, std::vector<double> (12, -12));
        for (const auto& set : { Set::stereo(), Set::create7point1point4(), Set::create9point1point6() })
        {
            Surround busy (set);
            lift (dynamic_cast<P&> (busy.p()), 0, 0, 2, 1);
            const auto before = std::chrono::steady_clock::now();
            busy.tones (200, std::vector<double> ((size_t) set.size(), -12));
            std::printf ("     linear phase with a spectral band, %d speakers use %.1f %% of one core\n", set.size(), std::chrono::duration<double> (std::chrono::steady_clock::now() - before).count() * 100 * 48000 / (200 * 512));
        }
    }
    {
        std::unique_ptr<juce::AudioProcessorEditor> window (b.p().createEditor());
        b.fresh();
        for (const auto& [f, v] : std::initializer_list<std::pair<P::Field, float>> { { P::on, 1.0f }, { P::frequency, 1000.0f }, { P::range, -9.0f }, { P::threshold, -80.0f }, { P::q, 0.5f }, { P::spectral, 1.0f } }) b.p().put (P::id (0, f), v);
        b.p().put ("mode", 2);
        b.blind (dynamic_cast<Frame&> (*window), "scale");
    }
    b.extras ("scale", "gain");
    evenly (check, {});
    return good ? b.result() : 1;
}
