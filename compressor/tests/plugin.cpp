#include "../../shared/tests/Tidy.h"
#include "Editor.h"
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <memory>
#include <vector>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

struct Clock : juce::AudioPlayHead
{
    double beat = 0;
    bool running = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setBpm (120.0);
        p.setPpqPosition (beat);
        p.setIsPlaying (running);
        return p;
    }
};

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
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

    Clock host;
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
    p.showOverlay (true);
    editor.tick();
    fresh();
    const auto laid = d.knee();
    pull (laid, laid.translated (-60, 0));
    check ("the handles also work with the curve laid over", std::abs (d.knee().x - (laid.x - 60)) < 1.5f);
    p.showOverlay (false);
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
    check ("typed text is understood", std::abs (text ("highcut", "1k") - 1000) < 1 && std::abs (text ("highcut", "1.5 kHz") - 1500) < 2 && std::abs (text ("release", "2 s") - 2000) < 3 && std::abs (text ("release", "300 ms") - 300) < 1);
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

    juce::Image canvas (juce::Image::ARGB, d.getWidth(), d.getHeight(), true);
    const double began = juce::Time::getMillisecondCounterHiRes();
    for (int k = 0; k < 60; ++k) { juce::Graphics g (canvas); d.paint (g); }
    const double cost = (juce::Time::getMillisecondCounterHiRes() - began) / 60;
    std::printf ("     display takes %.2f ms to draw\n", cost);
    check ("display draws within a 60 Hz frame", cost < 8);

    if (argc > 1)
    {
        fresh();
        editor.library.load (3);
        juce::MemoryBlock song;
        if (argc > 2) juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]).loadFileAsData (song);
        const auto* from = static_cast<const float*> (song.getData());
        p.restartMeters();
        p.showOverlay (argc > 4);
        if (argc > 3) editor.turnTo (juce::String (argv[3]).getIntValue());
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
    return good ? 0 : 1;
}
