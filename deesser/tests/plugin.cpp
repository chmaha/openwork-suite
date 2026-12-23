#include "Bench.h"
#include "Editor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    Bench b (true);
    auto& p = b.p();
    b.check ("the lookahead is reported as delay", p.getLatencySamples() == 480);
    b.check ("a loud S is turned down", std::abs (b.tone (60, 9000, 0) + 8) < 0.2f);
    b.check ("a low tone passes", std::abs (b.tone (60, 200, 0)) < 0.05f);
    std::unique_ptr<juce::AudioProcessorEditor> window (p.createEditorIfNeeded());
    auto& editor = dynamic_cast<DeEsserEditor&> (*window);
    auto& d = editor.display;
    const float y = d.lower().getCentreY(), low = d.edge (0), high = d.edge (1);
    pull (d, { low, y }, { low + 20, y });
    b.check ("dragging an edge moves it", std::abs (d.edge (0) - low - 20) < 1.5f && std::abs (d.edge (1) - high) < 1.5f);
    pull (d, { (low + high) / 2 + 10, y }, { (low + high) / 2 - 30, y });
    b.check ("dragging the band moves both edges", std::abs (d.edge (0) - low + 20) < 1.5f && std::abs (d.edge (1) - high + 40) < 1.5f);
    b.common (editor);
    b.drawing (d);
    b.picture (editor, argc, argv);
    return b.result();
}
