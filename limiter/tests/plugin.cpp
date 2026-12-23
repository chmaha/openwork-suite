#include "Bench.h"
#include "Editor.h"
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
    auto& p = dynamic_cast<LimiterProcessor&> (*made);
    check ("numbers are short", tidy (p));
    const auto set = [] (LimiterProcessor& to, const char* id, float v) { auto* q = to.tree.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
    p.prepareToPlay (48000, 512);
    check ("latency is reported", p.getLatencySamples() == 288);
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

    set (p, "bits", 4);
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

    set (p, "bypass", 1);
    play (4);
    std::vector<float> in;
    for (int k = 0; k < 4; ++k)
    {
        for (int i = 0; i < 512; ++i) { const float v = random.nextFloat() - 0.5f; in.push_back (v); buffer.setSample (0, i, v); buffer.setSample (1, i, v); }
        p.processBlock (buffer, midi);
    }
    float off = 0;
    for (int i = 0; i < 512; ++i) off = juce::jmax (off, std::abs (buffer.getSample (0, i) - in[(size_t) (1536 + i - 288)]));
    check ("bypass passes the input unchanged, only delayed", off == 0);
    set (p, "bypass", 0);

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
    set (p, "unity", 0);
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
    juce::Image canvas (juce::Image::ARGB, d.getWidth(), d.getHeight(), true);
    const double began = juce::Time::getMillisecondCounterHiRes();
    for (int k = 0; k < 60; ++k) { juce::Graphics g (canvas); d.paint (g); }
    const double cost = (juce::Time::getMillisecondCounterHiRes() - began) / 60;
    std::printf ("     display takes %.2f ms to draw\n", cost);
    check ("display draws within a 60 Hz frame", cost < 8);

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
        const auto image = editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.5f);
        juce::File file (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (image, out);
    }
    if (argc > 1) return good ? 0 : 1;
    Bench b (false);
    b.extras ("gain");
    return good ? b.result() : 1;
}
