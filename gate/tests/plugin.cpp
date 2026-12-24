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
    p.put ("look", 2);
    b.tone (2, 1000, -10);
    p.refreshLatency();
    b.check ("lookahead is reported as delay", p.getLatencySamples() == 480);
    b.fresh();
    p.put ("threshold", -60);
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
    for (const auto& [id, box] : editor.spots()) ratios += id == "upratio" || id == "uprange" ? 1 : id == "ratio" || id == "range" ? 10 : 0;
    b.check ("the upward style has its own ratio and range", ratios == 2);
    editor.setCompact (true);
    editor.tick();
    bool inside = ! d.isVisible();
    for (const auto& [id, box] : editor.spots()) inside = inside && editor.getLocalBounds().contains (box);
    b.check ("the compact window keeps every control inside", inside && editor.getHeight() < 400);
    editor.setCompact (false);
    b.common (editor);
    b.extras ("threshold");
    b.drawing (d);
    if (argc > 4) { p.show ("overlay", 1); argc = 4; }
    b.picture (editor, argc, argv);
    return b.result();
}
