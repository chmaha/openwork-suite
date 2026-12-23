#include "Editor.h"
#include <cstdio>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    bool good = true;
    const auto check = [&] (const char* name, bool ok) { good = good && ok; std::printf ("%-4s %s\n", ok ? "ok" : "FAIL", name); };
    std::unique_ptr<juce::AudioProcessor> made (createPluginFilter());
    auto& p = dynamic_cast<LimiterProcessor&> (*made);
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
    check ("loudness and reduction are shown", p.loudness.whole > -30 && p.deepest > 3 && p.trace.written() > 500);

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
    p.chooseSide (1);
    set (p, "gain", 2);
    p.chooseSide (0);
    check ("A and B keep their own settings", std::abs (p.value ("gain") - 9) < 0.01f);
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
        editor.library.load (2);
        for (int k = 0; k < 1000; ++k) play (1);
        for (int k = 0; k < 40; ++k) { play (1); editor.tick(); }
        const auto image = editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.5f);
        juce::File file (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (image, out);
    }
    return good ? 0 : 1;
}
