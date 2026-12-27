#include "Pace.h"
#include "Bench.h"
#include "Surround.h"
#include "Editor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <memory>
#include <vector>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const Aside aside;
    bool good = true;
    const auto check = [&] (const char* name, bool ok) { good = good && ok; std::printf ("%-4s %s\n", ok ? "ok" : "FAIL", name); };
    std::unique_ptr<juce::AudioProcessor> made (createPluginFilter());
    auto& p = dynamic_cast<CompressorProcessor&> (*made);
    check ("numbers are short", tidy (p));
    const auto set = [] (CompressorProcessor& to, const char* id, float v) { auto* q = to.tree.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
    const auto fresh = [&] { for (auto* q : p.getParameters()) q->setValueNotifyingHost (q->getDefaultValue()); };
    p.prepareToPlay (48000, 512);
    check ("no delay to start with", p.getLatencySamples() == 0);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buffer (2, 512);
    int clock = 0;
    const auto play = [&] (int blocks, float size)
    {
        for (int k = 0; k < blocks; ++k)
        {
            for (int i = 0; i < 512; ++i, ++clock)
                for (int c = 0; c < 2; ++c) buffer.setSample (c, i, size * std::sin ((float) (clock % 48000) * 0.1308997f));
            p.processBlock (buffer, midi);
        }
        return juce::Decibels::gainToDecibels (buffer.getMagnitude (0, 512));
    };
    set (p, "style", 8);
    set (p, "knee", 0);
    set (p, "ratio", 4);
    check ("a loud tone is turned down by the ratio", std::abs (play (100, 1) + 13.5f) < 0.05f);
    check ("a quiet tone passes", std::abs (play (200, 0.05f) + 26.02f) < 0.05f);

    set (p, "look", 3);
    set (p, "over", 2);
    play (30, 0.5f);
    p.refreshLatency();
    check ("lookahead and oversampling report their delay", p.getLatencySamples() == 244);
    set (p, "bypass", 1);
    play (10, 0.5f);
    std::vector<float> in;
    juce::Random random (5);
    for (int k = 0; k < 3; ++k)
    {
        for (int i = 0; i < 512; ++i) { const float v = random.nextFloat() - 0.5f; in.push_back (v); buffer.setSample (0, i, v); buffer.setSample (1, i, v); }
        p.processBlock (buffer, midi);
    }
    float off = 0;
    for (int i = 0; i < 512; ++i) off = juce::jmax (off, std::abs (buffer.getSample (0, i) - in[(size_t) (1024 + i - 244)]));
    check ("bypass passes the input unchanged, only delayed", off == 0);
    fresh();
    const auto wait = [&] (float room, float look)
    {
        set (p, "room", room);
        set (p, "look", look);
        play (4, 0.5f);
        p.refreshLatency();
        return p.getLatencySamples();
    };
    check ("a chosen lookahead delay stays the same while Lookahead turns", wait (3, 0) == 240 && wait (3, 2) == 240 && wait (3, 20) == 240 && wait (1, 20) == 0 && wait (0, 20) == 960 && wait (0, 0) == 0);
    fresh();

    set (p, "places", 100);
    set (p, "threshold", -30);
    play (60, 0.5f);
    p.refreshLatency();
    check ("by frequency reports its delay", p.getLatencySamples() == 2048 && std::abs (p.placeDelay - 42.67f) < 0.1f);
    check ("the graph hears the tone where it is", [&]
    {
        size_t top = 0;
        for (size_t i = 0; i < CompressorProcessor::points; ++i) if (p.placeTaken[i] > p.placeTaken[top]) top = i;
        return p.placeTaken[top] > 5 && std::abs (std::log2 (CompressorProcessor::placeHertz (top) / 1000)) < 0.3;
    }());
    set (p, "source", CompressorProcessor::beat);
    play (2, 0.5f);
    p.refreshLatency();
    check ("the beat has no frequencies to look at", p.getLatencySamples() == 0 && ! p.placing());
    fresh();
    play (2, 0.5f);
    p.refreshLatency();
    check ("back at 0 % there is no delay", p.getLatencySamples() == 0);

    Host host;
    p.setPlayHead (&host);
    set (p, "source", CompressorProcessor::beat);
    set (p, "attack", 0.5f);
    set (p, "release", 60);
    play (40, 0.05f);
    p.deepest = 0;
    float least = 100, most = 0;
    for (int k = 0; k < 200; ++k)
    {
        play (1, 0.05f);
        host.beat += 512.0 / 48000 * 2;
        least = juce::jmin (least, p.now.load());
        most = juce::jmax (most, p.now.load());
    }
    check ("the beat ducks and lets go", most > 11 && least < 0.5f);
    host.running = false;
    play (60, 0.05f);
    check ("a stopped host does not duck", p.now < 0.01f);
    p.setPlayHead (nullptr);
    set (p, "source", CompressorProcessor::notes);
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 100);
    play (1, 0.05f);
    midi.clear();
    play (20, 0.05f);
    const float down = p.now;
    midi.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
    play (1, 0.05f);
    midi.clear();
    play (60, 0.05f);
    check ("a note ducks until it ends", down > 11 && p.now < 0.1f);
    set (p, "listen", 1);
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 0);
    play (1, 0.05f);
    midi.clear();
    play (4, 0.05f);
    float sum = 0;
    for (int i = 0; i < 512; ++i) sum = juce::jmax (sum, std::abs (buffer.getSample (0, i)));
    check ("hearing the sidechain never plays the note trigger itself", sum < 0.06f);
    midi.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
    play (1, 0.05f);
    midi.clear();
    fresh();

    std::unique_ptr<juce::AudioProcessorEditor> window (p.createEditor());
    auto& editor = dynamic_cast<CompressorEditor&> (*window);
    auto& d = editor.display;
    const auto event = [&] (juce::Point<float> at) { const auto now = juce::Time::getCurrentTime(); return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, &d, &d, now, at, now, 1, true); };
    const auto pull = [&] (juce::Point<float> from, juce::Point<float> to) { d.mouseDown (event (from)); d.mouseDrag (event (to)); d.mouseUp (event (to)); };
    const auto start = d.knee();
    pull (start, start.translated (-60, 0));
    check ("dragging the round handle moves the threshold", std::abs (d.knee().x - (start.x - 60)) < 1.5f && p.value ("threshold") < -20);
    const auto grip = d.slope(), aim = grip.translated (0, 40);
    pull (grip, aim);
    check ("dragging the other handle moves the ratio", std::abs (d.slope().y - aim.y) < 4 && p.value ("ratio") > 3);
    set (p, "places", 60);
    editor.turnTo (3);
    editor.tick();
    check ("the Colour page shows where it is turned down", editor.where.isVisible() && ! d.isVisible());
    editor.turnTo (0);
    editor.tick();
    check ("the other pages keep the usual display", ! editor.where.isVisible() && d.isVisible());
    p.show ("overlay", 1);
    editor.tick();
    fresh();
    const auto laid = d.knee();
    pull (laid, laid.translated (-60, 0));
    check ("the handles also work with the curve laid over", std::abs (d.knee().x - (laid.x - 60)) < 1.5f);
    p.show ("overlay", 0);
    editor.tick();
    fresh();
    set (p, "threshold", -30);
    p.restartMeters();
    play (600, 0.5f);
    p.match();
    play (600, 0.5f);
    check ("match brings back the loudness", std::abs (p.difference()) < 0.1f && p.value ("output") > 5);
    p.chooseSide (1);
    set (p, "ratio", 9);
    p.chooseSide (0);
    check ("A and B keep their own settings", std::abs (p.value ("ratio") - 3) < 0.01f);
    p.undo.undo();
    const bool other = p.side() == 1 && std::abs (p.value ("ratio") - 9) < 0.01f;
    p.undo.redo();
    check ("switching between A and B can be undone", other && p.side() == 0 && std::abs (p.value ("ratio") - 3) < 0.01f);
    const auto text = [&] (const char* id, const char* t) { auto* q = p.tree.getParameter (id); return q->convertFrom0to1 (q->getValueForText (t)); };
    check ("typed text is understood", std::abs (text ("s1_hz", "1k") - 1000) < 1 && std::abs (text ("s1_hz", "1.5 kHz") - 1500) < 2 && std::abs (text ("release", "2 s") - 2000) < 3 && std::abs (text ("release", "300 ms") - 300) < 1);
    const auto written = [&] (const char* id, float v) { auto* q = p.tree.getParameter (id); return q->getText (q->convertTo0to1 (v), 64); };
    check ("the ends of ratio, dry and link below have words", written ("ratio", 100) == "Inf:1" && written ("ratio", 4) == "4.00:1" && written ("dry", -36) == "Off" && written ("linkbelow", 20) == "Off" && std::abs (text ("ratio", "inf:1") - 100) < 0.01f && std::abs (text ("dry", "off") + 36) < 0.01f);
    fresh();
    set (p, "knee", 0);
    set (p, "style", 8);
    set (p, "ratio", 100);
    check ("the top ratio is a true ceiling", std::abs (play (200, 1) + 18) < 0.05f);
    fresh();
    set (p, "mix", 0);
    set (p, "dry", 0);
    check ("dry is added on top of mix", std::abs (play (100, 0.1f) + 13.98f) < 0.05f);
    bool steady = true;
    for (int style = 0; style < (int) openwork::compressor::styles.size(); ++style)
        for (int over = 0; over < 5; ++over)
        {
            fresh();
            set (p, "style", (float) style);
            set (p, "over", (float) over);
            set (p, "relief", (float) (style % 4));
            set (p, "autoattack", 1);
            set (p, "pauses", 1);
            set (p, "inertia", style % 2 ? 100.0f : -100.0f);
            const float level = play (20, 0.7f);
            steady = steady && std::isfinite (level) && level < 6;
            editor.tick();
        }
    check ("every style runs at every rate with all helpers on", steady);
    fresh();
    const auto names = editor.library.factory();
    bool loaded = true;
    for (int i = 0; i < names.size(); ++i)
    {
        editor.library.load (i);
        loaded = loaded && editor.library.name() == names[i] && ! editor.library.edited();
        loaded = loaded && std::isfinite (play (30, 0.5f));
        editor.tick();
    }
    editor.library.load (0);
    set (p, "attack", 1);
    check ("presets load, play and show edits", loaded && editor.library.edited());

    juce::MemoryBlock state;
    set (p, "style", 5);
    p.getStateInformation (state);
    std::unique_ptr<juce::AudioProcessor> again (createPluginFilter());
    auto& q = dynamic_cast<CompressorProcessor&> (*again);
    q.setStateInformation (state.getData(), (int) state.getSize());
    check ("settings survive saving and loading", (int) q.value ("style") == 5 && std::abs (q.value ("attack") - 1) < 0.01f);
    auto keyed = q.getBusesLayout();
    keyed.inputBuses.getReference (1) = juce::AudioChannelSet::stereo();
    check ("a stereo sidechain works", q.setBusesLayout (keyed));
    set (q, "style", 0);
    set (q, "source", CompressorProcessor::input);
    q.prepareToPlay (48000, 512);
    juce::AudioBuffer<float> four (4, 512);
    for (int k = 0; k < 60; ++k)
    {
        for (int i = 0; i < 512; ++i)
            for (int c = 0; c < 4; ++c) four.setSample (c, i, (c < 2 ? 0.05f : 0.9f) * std::sin ((float) i * 0.1227185f));
        q.processBlock (four, midi);
    }
    check ("the sidechain input drives the reduction", q.now > 8);
    auto mono = q.getBusesLayout();
    mono.inputBuses.getReference (0) = mono.outputBuses.getReference (0) = juce::AudioChannelSet::mono();
    mono.inputBuses.getReference (1) = juce::AudioChannelSet::disabled();
    check ("mono works", q.setBusesLayout (mono));
    q.prepareToPlay (44100, 64);
    juce::AudioBuffer<float> one (1, 200);
    one.clear();
    q.processBlock (one, midi);
    check ("silence stays silent, in blocks longer than promised", one.getMagnitude (0, 200) == 0);

    auto old = p.tree.copyState();
    for (int i = old.getNumChildren(); --i >= 0;)
        if (old.getChild (i)["id"].toString().startsWith ("s") && old.getChild (i)["id"].toString().containsChar ('_')) old.removeChild (i, nullptr);
    for (const auto& [id, v] : { std::pair { "lowcut", 90.0f }, { "highcut", 9000.0f }, { "bellhz", 3000.0f }, { "bellgain", 4.0f }, { "bellq", 2.0f } })
    {
        juce::ValueTree child ("PARAM");
        child.setProperty ("id", id, nullptr);
        child.setProperty ("value", v, nullptr);
        old.appendChild (child, nullptr);
    }
    juce::MemoryBlock before;
    juce::AudioProcessor::copyXmlToBinary (*old.createXml(), before);
    q.setStateInformation (before.getData(), (int) before.getSize());
    const auto cut = q.band (0), bell = q.band (1), top = q.band (2);
    using openwork::eq::Shape;
    check ("filters of old sessions turn into bands", cut.on && cut.shape == Shape::lowCut && std::abs (cut.frequency - 90) < 0.1 && bell.on && bell.shape == Shape::bell && std::abs (bell.gain - 4) < 0.01 && std::abs (bell.q - 2) < 0.01 && top.on && top.shape == Shape::highCut && std::abs (top.frequency - 9000) < 5 && ! q.band (3).on);

    editor.turnTo (1);
    check ("the sidechain page shows its graph", editor.ear.isVisible() && ! d.isVisible());
    for (int i = 0; i < CompressorProcessor::bands; ++i) editor.ear.remove (i);
    const auto pointer = [&] (juce::Point<float> at, juce::Point<float> from) { const auto now = juce::Time::getCurrentTime(); return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, &editor.ear, &editor.ear, now, from, now, 1, at != from); };
    const juce::Point<float> spot ((float) editor.ear.getWidth() * 0.5f, (float) editor.ear.getHeight() * 0.3f);
    editor.ear.mouseDoubleClick (pointer (spot, spot));
    check ("a double click adds a band there", editor.ear.chosen() == 0 && p.band (0).on && editor.ear.node (0).getDistanceFrom (spot) < 2);
    const auto goal = spot + juce::Point<float> (120, 60);
    editor.ear.mouseDown (pointer (spot, spot));
    editor.ear.mouseDrag (pointer (goal, spot));
    editor.ear.mouseUp (pointer (goal, spot));
    check ("dragging moves it", editor.ear.node (0).getDistanceFrom (goal) < 2);
    editor.tick();
    juce::Image view (juce::Image::ARGB, editor.ear.getWidth(), editor.ear.getHeight(), true, juce::SoftwareImageType());
    const double from = juce::Time::getMillisecondCounterHiRes();
    for (int k = 0; k < 60; ++k) { juce::Graphics g (view); editor.ear.paint (g); }
    const double each = (juce::Time::getMillisecondCounterHiRes() - from) / 60;
    std::printf ("     sidechain graph takes %.2f ms to draw\n", each);
    check ("sidechain graph draws within a 60 Hz frame", each < 8 * patience());
    {
        const auto old = juce::SystemClipboard::getTextFromClipboard();
        auto& ear = editor.ear;
        const auto w = (float) ear.getWidth(), h = (float) ear.getHeight();
        const int second = ear.add ({ w * 0.3f, h * 0.5f });
        p.put (0, CompressorProcessor::gain, 8);
        p.put (second, CompressorProcessor::gain, -4);
        p.tree.copyState();
        ear.pick (0, true);
        const float hz = p.value (0, CompressorProcessor::frequency), other = p.value (second, CompressorProcessor::frequency), db = p.value (second, CompressorProcessor::gain), lead = p.value (0, CompressorProcessor::gain);
        const auto from = ear.node (0), to = from.translated (40, 25);
        ear.mouseDown (pointer (from, from));
        ear.mouseDrag (pointer (to, from));
        ear.mouseUp (pointer (to, from));
        p.tree.copyState();
        const float ratio = p.value (0, CompressorProcessor::frequency) / hz;
        check ("chosen bands move together", ear.picked() == 2 && ratio > 1.05f && std::abs (p.value (second, CompressorProcessor::frequency) / other / ratio - 1) < 0.01f && std::abs (p.value (0, CompressorProcessor::gain) - lead) > 0.5f && std::abs (p.value (second, CompressorProcessor::gain) / db - p.value (0, CompressorProcessor::gain) / lead) < 0.03f);
        p.undo.undo();
        check ("  one undo takes both back", std::abs (p.value (0, CompressorProcessor::frequency) / hz - 1) < 0.001f && std::abs (p.value (second, CompressorProcessor::frequency) / other - 1) < 0.001f);
        {
            const int cut = ear.add ({ w * 0.02f, h * 0.5f });
            const auto stepOf = [&] { return p.value (cut, CompressorProcessor::slope); };
            const auto old = stepOf();
            juce::MouseWheelDetails up {};
            up.deltaY = 0.3f;
            ear.mouseWheelMove (pointer (ear.node (cut), ear.node (cut)), up);
            check ("the wheel changes the slope of a cut", p.band (cut).shape == openwork::eq::Shape::lowCut && stepOf() == old + 1);
            ear.remove (cut);
            int before = 0, after = 0;
            for (int i = 0; i < CompressorProcessor::bands; ++i) before += p.value (i, CompressorProcessor::used) > 0.5f;
            const juce::Point<float> hold (w * 0.8f, ear.lineAt (w * 0.8f)), pulled = hold.translated (0, -40);
            ear.mouseDown (pointer (hold, hold));
            ear.mouseDrag (pointer (pulled, hold));
            ear.mouseUp (pointer (pulled, hold));
            for (int i = 0; i < CompressorProcessor::bands; ++i) after += p.value (i, CompressorProcessor::used) > 0.5f;
            const int fresh = ear.chosen();
            check ("pulling the curve makes a band", after == before + 1 && p.value (fresh, CompressorProcessor::gain) > 3);
            ear.choose (0);
            const auto inside = juce::Point<float> (hold.x + 4, (ear.lineAt (hold.x) + hold.y) / 2 + 6);
            ear.mouseDown (pointer (inside, inside));
            ear.mouseUp (pointer (inside, inside));
            check ("a click on a coloured area chooses its band", ear.areaAt (inside) == fresh && ear.chosen() == fresh);
            ear.remove (fresh);
            ear.choose (0);
            ear.pick (second, true);
        }
        ear.copy();
        ear.paste();
        bool same = p.band (2).on && p.band (3).on && ear.picked() == 2;
        for (int f = 1; f < CompressorProcessor::fields; ++f)
            for (int i : { 0, 1 }) same = same && std::abs (p.value (i, (CompressorProcessor::Field) f) - p.value (i + 2, (CompressorProcessor::Field) f)) < 0.01f;
        ear.removeGroup();
        check ("copied bands arrive as they were, and go together", same && p.band (0).on && p.band (1).on && ! p.band (2).on && ! p.band (3).on);
        const juce::Point<float> corner (1, 1), far (w - 1, h - 1);
        ear.mouseDown (pointer (corner, corner));
        ear.mouseDrag (pointer (far, corner));
        ear.mouseUp (pointer (far, corner));
        const bool boxed = ear.picked() == 2;
        ear.remove (second);
        ear.choose (0);
        check ("a box chooses the bands inside it", boxed && ear.picked() == 1);
        juce::SystemClipboard::copyTextToClipboard (old);
    }
    editor.ear.remove (0);
    check ("removing it leaves none", editor.ear.chosen() == -1 && ! p.band (0).on);
    editor.turnTo (0);

    fresh();
    p.show ("depth", 24);
    editor.tick();
    const auto place = d.knee();
    set (p, "knee", 0);
    set (p, "threshold", -12);
    check ("the scale changes the graph", d.lowest() == -24 && std::abs (d.knee().y - (float) d.getHeight() / 2) < 2 && place != d.knee());
    p.show ("depth", 60);
    fresh();
    p.restartMeters();
    p.show ("seconds", 0);
    play (100, 0.5f);
    editor.tick();
    const int few = d.moments();
    play (100, 0.5f);
    editor.tick();
    check ("the whole session grows", few > 100 && d.moments() > few);
    p.show ("seconds", 10);
    p.show ("overlay", CompressorProcessor::hidden);
    editor.tick();
    pull (d.knee(), d.knee().translated (-60, 0));
    check ("a hidden curve cannot be dragged", std::abs (p.value ("threshold") + 18) < 0.01f);
    p.show ("overlay", 0);
    editor.setCompact (true);
    editor.tick();
    bool inside = ! d.isVisible();
    for (const auto& [id, box] : editor.spots()) inside = inside && editor.getLocalBounds().contains (box);
    check ("the compact window drops the graph and keeps every control inside", inside && editor.getHeight() < 400);
    if (argc > 1)
    {
        play (30, 1.2f);
        editor.tick();
        const auto small = editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.5f);
        juce::File file (juce::File::getCurrentWorkingDirectory().getChildFile ("private/scratch/comp_compact.png"));
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (small, out);
    }
    editor.setCompact (false);
    editor.tick();
    fresh();

    {
        auto& a = editor.helper();
        const auto settle = [&] { for (int k = 0; k < 3000; ++k) { juce::Thread::sleep (10); editor.tick(); if (k > 12 && ! a.working()) break; } };
        const auto music = [] (int i) { return 0.05f * std::sin ((float) i * 0.13f) + 0.5f * std::exp (-(float) (i % 24000) / 5000) * std::sin ((float) i * 0.012f); };
        const auto send = [&] (int blocks)
        {
            for (int k = 0; k < blocks; ++k)
            {
                for (int i = 0; i < 512; ++i, ++clock)
                    for (int c = 0; c < 2; ++c) buffer.setSample (c, i, music (clock));
                p.processBlock (buffer, midi);
            }
        };
        fresh();
        set (p, "threshold", -7);
        editor.help (true);
        check ("the smart page takes the place of the graph", ! d.isVisible() && a.isVisible() && ! a.result().ready);
        a.listen (true);
        send (100);
        a.listen (false);
        settle();
        check ("one second is not enough to judge", ! a.result().ready && std::abs (p.value ("threshold") + 7) < 0.01f);
        a.listen (true);
        clock = 0;
        send (1100);
        a.listen (false);
        settle();
        const float first = p.value ("threshold");
        check ("the knobs follow the proposal", a.result().ready && first < -7.5f && std::abs (a.result().reached - 3) < 0.2 && std::abs (p.value ("ratio") - (float) a.result().ratio) < 0.02f);
        a.aim (6, 0.8);
        settle();
        check ("asking for more moves them on", p.value ("threshold") < first && std::abs (a.result().reached - 6) < 0.2);
        const float asked = p.value ("threshold");
        a.compare (true);
        check ("Compare brings the earlier settings back", std::abs (p.value ("threshold") + 7) < 0.02f);
        settle();
        a.compare (false);
        check ("and the new ones again", std::abs (p.value ("threshold") - asked) < 0.02f && ! a.byHand());
        set (p, "ratio", 9);
        settle();
        check ("a knob turned by hand is noticed and measured", a.byHand() && a.result().reached > 6.2);
        a.home();
        settle();
        check ("the proposal comes back", ! a.byHand() && std::abs (a.result().reached - 6) < 0.2 && p.value ("ratio") < 8);
        set (p, "attack", 90);
        editor.tick();
        a.listen (true);
        send (600);
        a.listen (false);
        a.aim (6, 0.8);
        settle();
        check ("listening again starts from the proposal", ! a.byHand() && p.value ("attack") < 50 && std::abs (a.result().reached - 6) < 0.2);
        a.rideAt (true, 5);
        settle();
        check ("riding is part of it", p.on ("ride") && p.value ("ridemost") == 5);
        editor.help (false);
        check ("closing brings the earlier settings back", d.isVisible() && std::abs (p.value ("threshold") + 7) < 0.02f && ! p.on ("ride"));
        editor.help (true);
        settle();
        a.keep();
        check ("Use these keeps them", ! editor.helping() && p.value ("threshold") < -8 && p.on ("ride"));
        set (p, "style", 10);
        editor.help (true);
        settle();
        check ("no proposal for a style that turns quiet parts up", p.value ("style") == 10 && ! a.working());
        set (p, "style", 0);
        const auto broken = juce::File::createTempFile (".wav");
        broken.replaceWithText ("not music");
        const auto before = a.result().threshold;
        a.read (broken);
        settle();
        check ("a broken file changes nothing", std::abs (a.result().threshold - before) < 0.3);
        broken.deleteFile();
        if (argc > 2)
        {
            juce::MemoryBlock song;
            juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]).loadFileAsData (song);
            const auto* from = static_cast<const float*> (song.getData());
            fresh();
            a.listen (true);
            for (int again = 0; again < 3; ++again)
            for (size_t at = 0; at + 1024 <= song.getSize() / sizeof (float); at += 1024)
            {
                for (int i = 0; i < 512; ++i)
                    for (int c = 0; c < 2; ++c) buffer.setSample (c, i, from[at + (size_t) (2 * i + c)]);
                p.processBlock (buffer, midi);
            }
            a.listen (false);
            a.rideAt (false, 4);
            a.aim (3, 0.35);
            settle();
            juce::File file (juce::File::getCurrentWorkingDirectory().getChildFile ("smart.png"));
            file.deleteFile();
            juce::FileOutputStream out (file);
            juce::PNGImageFormat().writeImageToStream (editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.5f), out);
        }
        a.keep();
        editor.help (false);
        fresh();
        editor.tick();
    }

    juce::Image canvas (juce::Image::ARGB, d.getWidth(), d.getHeight(), true, juce::SoftwareImageType());
    const double began = juce::Time::getMillisecondCounterHiRes();
    for (int k = 0; k < 60; ++k) { juce::Graphics g (canvas); d.paint (g); }
    const double cost = (juce::Time::getMillisecondCounterHiRes() - began) / 60;
    std::printf ("     display takes %.2f ms to draw\n", cost);
    check ("display draws within a 60 Hz frame", cost < 8 * patience());

    if (argc > 1)
    {
        fresh();
        editor.library.load (3);
        juce::MemoryBlock song;
        if (argc > 2) juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]).loadFileAsData (song);
        const auto* from = static_cast<const float*> (song.getData());
        p.restartMeters();
        p.show ("overlay", argc > 4);
        if (argc > 3) editor.turnTo (juce::String (argv[3]).getIntValue());
        if (argc > 3 && juce::String (argv[3]) == "3") set (p, "places", 100);
        if (argc > 3 && juce::String (argv[3]) == "1")
        {
            const auto w = (float) editor.ear.getWidth(), h = (float) editor.ear.getHeight();
            editor.ear.add ({ 5, h * 0.4f });
            set (p, "s1_hz", 90);
            editor.ear.add ({ w * 0.72f, h * 0.3f });
            editor.ear.add ({ w * 0.45f, h * 0.6f });
            set (p, "s3_place", 2);
            set (p, "target", 5);
        }
        for (size_t at = 0; at + 1024 <= song.getSize() / sizeof (float); at += 1024)
        {
            for (int i = 0; i < 512; ++i)
                for (int c = 0; c < 2; ++c) buffer.setSample (c, i, from[at + (size_t) (2 * i + c)]);
            p.processBlock (buffer, midi);
            editor.tick (512.0 / 48000);
        }
        const auto image = editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.5f);
        juce::File file (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (image, out);
    }
    if (argc > 1) return good ? 0 : 1;
    Bench b (true);
    {
        Surround s (juce::AudioChannelSet::create5point1());
        for (const auto& [id, v] : std::initializer_list<std::pair<const char*, float>> { { "threshold", -30.0f }, { "ratio", 8.0f }, { "speakerlink", 0.0f }, { "s1_used", 1.0f }, { "s1_shape", 3.0f }, { "s1_hz", 15000.0f }, { "s1_slope", 5.0f }, { "s1_reach", (float) (Speakers::rowsFrom + Speakers::centre) } }) s.p().put (id, v);
        const auto out = s.tones (200, std::vector<double> (6, -6));
        const double left = out[(size_t) s.at ("L")], centre = out[(size_t) s.at ("C")];
        std::printf ("     a cut that only the centre hears through: left %.2f, centre %.2f dB\n", left, centre);
        b.check ("a sidechain band works on the chosen speakers only", left < -15 && std::abs (centre + 6) < 0.3);
    }
    surroundings (b, [] (Surround& s) { s.p().put ("threshold", -30); s.p().put ("ratio", 4); });
    {
        double most = 0;
        bool sane = true;
        for (int style = 0; style < 15; ++style)
            for (int target = 0; target < 6; ++target)
            {
                std::array<std::vector<double>, 3> out;
                for (size_t k = 0; k < 3; ++k)
                {
                    Surround s (k == 0 ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::create5point1());
                    for (const auto& [id, v] : std::initializer_list<std::pair<const char*, float>> { { "style", (float) style }, { "target", (float) target }, { "threshold", -30.0f }, { "look", 3.0f }, { "link", 60.0f }, { "speakerlink", k == 2 ? 100.0f : 50.0f } }) s.p().put (id, v);
                    out[k] = s.play (40, [k] (int c, juce::int64 i) { return c > 1 && k < 2 ? 0.0 : 0.4 * std::sin (0.1 * (double) i * (c + 1)) * (i / 5000 % 2 == 0 ? 1 : 0.1); });
                }
                for (size_t c = 0; c < 2; ++c) most = std::max (most, std::abs (out[0][c] - out[1][c]));
                for (double v : out[2]) sane = sane && std::isfinite (v) && v < 20;
            }
        std::printf ("     15 styles and 6 targets, 5.1 front against stereo: at most %.2g dB apart\n", most);
        b.check ("every style and target works in surround", most < 1e-6 && sane);
    }
    surroundings (b, [] (Surround& s) { s.p().put ("threshold", -30); s.p().put ("ratio", 4); s.p().put ("places", 100); });
    b.extras ("ratio");
    exporting (check, { { { "threshold", -30 } }, { { "style", 3 }, { "threshold", -30 }, { "attack", 0.01f }, { "colour", 1 }, { "drive", 6 }, { "look", 3 } } });
    evenly (check, { { "threshold", -30 } });
    return good ? b.result() : 1;
}
