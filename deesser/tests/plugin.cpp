#include "Bench.h"
#include "Editor.h"
#include <cmath>
#include <memory>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    Bench b (true);
    auto& p = b.p();
    b.check ("the lookahead is reported as delay", p.getLatencySamples() == 720);
    b.check ("a loud S is turned down", std::abs (b.tone (60, 9000, 0) + 8) < 0.2f);
    b.check ("a low tone passes", std::abs (b.tone (60, 200, 0)) < 0.05f);
    p.put ("input", 6);
    b.check ("turning up the input turns down more", b.tone (60, 9000, -24) < -19);
    const float driven = b.tone (60, 9000, -24);
    p.put ("input", 0);
    b.check ("the input level acts like a louder source", std::abs (driven - b.tone (60, 9000, -18)) < 0.05f);
    p.put ("range", 0);
    p.put ("inputbalance", 100);
    p.put ("outputbalance", -50);
    b.tone (60, 200, 0);
    b.check ("balances turn one side down", b.level (0) < -90 && std::abs (b.level (1) + 6.02f) < 0.05f);
    for (const char* id : { "range", "inputbalance", "outputbalance" }) p.tree.getParameter (id)->setValueNotifyingHost (p.tree.getParameter (id)->getDefaultValue());
    std::unique_ptr<juce::AudioProcessorEditor> window (p.createEditorIfNeeded());
    auto& editor = dynamic_cast<DeEsserEditor&> (*window);
    auto& d = editor.display;
    const float y = d.lower().getCentreY(), low = d.edge (0), high = d.edge (1);
    pull (d, { low, y }, { low + 20, y });
    b.check ("dragging an edge moves it", std::abs (d.edge (0) - low - 20) < 1.5f && std::abs (d.edge (1) - high) < 1.5f);
    pull (d, { (low + high) / 2 + 10, y }, { (low + high) / 2 - 30, y });
    b.check ("dragging the band moves both edges", std::abs (d.edge (0) - low + 20) < 1.5f && std::abs (d.edge (1) - high + 40) < 1.5f);
    p.put ("only", 100);
    editor.tick();
    b.check ("working on the middle only reaches the engine", dynamic_cast<DeEsserProcessor&> (p).settings().only == 1);
    p.put ("only", 0);
    p.put ("ahead", 0);
    b.tone (2, 1000, -20);
    p.refreshLatency();
    b.check ("without lookahead there is no delay", p.getLatencySamples() == 0);
    p.put ("cut", 1);
    b.tone (2, 1000, -20);
    p.refreshLatency();
    b.check ("only the highs, in linear phase, adds 4 ms", std::abs (p.getLatencySamples() - 176) < 2);
    b.fresh();
    p.put ("removed", 1);
    editor.tick();
    p.put ("caught", 1);
    b.check ("caught wins over removed", std::abs (b.tone (60, 9000, -10) + 10) < 0.1f);
    editor.setCompact (true);
    editor.tick();
    bool inside = ! d.isVisible();
    for (const auto& [id, box] : editor.spots()) inside = inside && editor.getLocalBounds().contains (box);
    b.check ("the compact window keeps every control inside", inside && editor.getHeight() < 400);
    editor.setCompact (false);
    b.common (editor);
    b.extras ("threshold");
    b.drawing (d);
    b.picture (editor, argc, argv);
    return b.result();
}
