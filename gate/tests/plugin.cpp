#include "Bench.h"
#include "Editor.h"
#include <cmath>
#include <memory>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    Bench b (true);
    auto& p = b.p();
    b.check ("no delay without lookahead", p.getLatencySamples() == 0);
    b.check ("a loud sound passes", std::abs (b.tone (60, 1000, -10) + 10) < 0.05f);
    b.check ("a quiet sound is closed", b.tone (120, 1000, -50) < -95);
    p.put ("input", 20);
    b.check ("the input level opens the gate", std::abs (b.tone (60, 1000, -50) + 30) < 0.1f);
    p.put ("input", 0);
    b.check ("the lookahead knob does nothing while it is off", p.getLatencySamples() == 0);
    p.put ("ahead", 1);
    p.put ("look", 2);
    b.tone (2, 1000, -10);
    p.refreshLatency();
    b.check ("lookahead is reported as delay", p.getLatencySamples() == 480);
    b.fresh();
    p.put ("upthreshold", -60);
    p.put ("uprange", 24);
    p.put ("upratio", 3);
    p.put ("style", 4);
    b.check ("the upward style never adds more than 24 dB", b.tone (120, 1000, -30) < -30 + 24.1f);
    b.fresh();
    p.put ("notes", 1);
    p.put ("hold", 0);
    b.midi.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 0);
    b.check ("a note holds the gate open", std::abs (b.tone (60, 1000, -50) + 50) < 0.05f);
    b.midi.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
    b.check ("and lets it close", b.tone (200, 1000, -50) < -95);
    b.fresh();
    std::unique_ptr<juce::AudioProcessorEditor> window (p.createEditorIfNeeded());
    auto& editor = dynamic_cast<GateEditor&> (*window);
    auto& d = editor.display;
    for (int laid = 0; laid < 2; ++laid)
    {
        b.fresh();
        p.show ("overlay", laid);
        editor.tick();
        const auto k = d.edge();
        pull (d, k, k.translated (40, 0));
        b.check ("dragging the round handle moves the threshold", std::abs (d.edge().x - k.x - 40) < 1.5f);
        const auto r = d.slope();
        pull (d, r, r.translated (-20, 0));
        b.check ("dragging the square handle moves the ratio", std::abs (d.slope().x - r.x + 20) < 1.5f && p.value ("ratio") < 8);
    }
    p.show ("overlay", 0);
    p.show ("depth", 36);
    b.fresh();
    p.put ("threshold", -18);
    editor.tick();
    b.check ("the scale changes the graph", std::abs (d.edge().y - (float) d.getHeight() / 2) < 1);
    p.show ("depth", 60);
    p.put ("style", 4);
    editor.tick();
    int ratios = 0;
    for (const auto& [id, box] : editor.spots()) ratios += id == "upratio" || id == "uprange" || id == "upthreshold" ? 1 : id == "ratio" || id == "range" || id == "threshold" ? 10 : 0;
    b.check ("the upward style has its own threshold, ratio and range", ratios == 3);
    b.fresh();
    for (int page : { 1, 3 })
    {
        editor.turnTo (page);
        editor.tick();
        const char* one = page == 1 ? "lowcut" : "lowedge";
        const char* two = page == 1 ? "highcut" : "highedge";
        p.put (one, 200);
        p.put (two, 4000);
        editor.tick();
        const auto a = d.grip (0), c = d.grip (1);
        pull (d, a, a.translated (50, 0));
        b.check ("dragging the low edge of the picture", std::abs (d.grip (0).x - a.x - 50) < 1.5f && p.value (one) > 250 && std::abs (p.value (two) - 4000) < 1);
        pull (d, c, c.translated (-30, page == 3 ? 20 : 0));
        b.check ("dragging the high edge", std::abs (d.grip (1).x - c.x + 30) < 1.5f && (page == 1 || p.value ("highshare") < 95));
        const float ratio = p.value (two) / p.value (one), was = p.value (one);
        const auto between = juce::Point<float> ((d.grip (0).x + d.grip (1).x) / 2, d.grip (0).y);
        pull (d, between, between.translated (25, 0));
        b.check ("dragging between them moves both", p.value (one) > was * 1.1f && std::abs (p.value (two) / p.value (one) / ratio - 1) < 0.03f);
        const auto k = d.edge();
        pull (d, k, k.translated (20, 0));
        b.check ("the graph above still works", std::abs (d.edge().x - k.x - 20) < 1.5f);
        b.fresh();
    }
    editor.turnTo (0);
    editor.setCompact (true);
    editor.tick();
    bool inside = ! d.isVisible();
    for (const auto& [id, box] : editor.spots()) inside = inside && editor.getLocalBounds().contains (box);
    b.check ("the compact window keeps every control inside", inside && editor.getHeight() < 400);
    editor.setCompact (false);
    b.common (editor);
    b.extras ("threshold");
    {
        juce::Random random (3);
        b.fresh();
        b.suggest (editor.suggest, editor, [&] (std::vector<float>& s, double rate)
        {
            for (size_t i = 0; i < s.size() / 2; ++i)
            {
                const double t = (double) i / rate, beat = std::fmod (t, 0.8);
                const double v = 0.006 * (random.nextDouble() - 0.5) + (beat < 0.4 ? 0.3 * std::exp (-4 * beat) * std::sin (1382 * t) : 0);
                s[2 * i] = s[2 * i + 1] = (float) v;
            }
        });
        const double t = editor.suggest.threshold();
        b.check ("  the threshold lies between noise and notes", t > editor.suggest.result().quiet + 3 && t < editor.suggest.result().wanted - 3);
        editor.suggest.aim (0);
        const double low = editor.suggest.threshold();
        editor.suggest.aim (1);
        b.check ("  the slider moves it", editor.suggest.threshold() > low + 1);
    }
    exporting ([&] (const char* name, bool ok) { b.check (name, ok); }, { { { "style", 5 }, { "attack", 0 } }, { { "threshold", -20 }, { "ahead", 1 }, { "look", 2 } } });
    b.drawing (d);
    if (argc > 4) { p.show ("overlay", 1); argc = 4; }
    b.picture (editor, argc, argv);
    return b.result();
}
