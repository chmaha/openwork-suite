#include "Bench.h"
#include "Editor.h"
#include <cmath>
#include <memory>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    Bench b (true);
    using P = MultibandProcessor;
    auto& p = dynamic_cast<P&> (b.p());
    const auto near = [] (double x, double y) { return std::abs (x / y - 1) < 0.012; };
    b.check ("an empty graph passes the sound", std::abs (b.tone (20, 1000, -10) + 10) < 0.01f && p.getLatencySamples() == 0);
    p.put (0, P::low, 300);
    p.put (0, P::high, 3000);
    p.put (0, P::used, 1);
    p.put (0, P::range, -20);
    p.put (0, P::ratio, 100);
    p.put (0, P::threshold, -30);
    b.check ("a loud band is turned down", b.tone (120, 1000, -10) < -24);
    b.check ("sound outside the band is not", std::abs (b.tone (120, 12000, -10) + 10) < 0.2f);
    p.put ("input", -10);
    b.check ("the input level works before the bands", std::abs (b.tone (120, 12000, -10) + 20) < 0.2f);
    p.put ("input", 0);
    p.put (0, P::on, 0);
    b.check ("a band switched off does nothing", std::abs (b.tone (60, 1000, -10) + 10) < 0.01f);
    p.put (0, P::on, 1);
    p.put (0, P::look, 4);
    b.tone (2, 1000, -10);
    p.refreshLatency();
    b.check ("4 ms of lookahead reports 5 ms of delay", p.getLatencySamples() == 240);
    p.put (0, P::look, 0);
    p.put ("phase", 2);
    b.tone (2, 1000, -10);
    p.refreshLatency();
    b.check ("linear phase reports 59 ms of delay", p.getLatencySamples() == 2816);
    p.put (0, P::solo, 1);
    b.check ("no loudness match while a band is alone", p.soloed());
    b.fresh();

    std::unique_ptr<juce::AudioProcessorEditor> window (p.createEditorIfNeeded());
    auto& editor = dynamic_cast<MultibandEditor&> (*window);
    auto& g = editor.graph;
    if (argc > 1 && juce::String (argv[1]) == "live") { editor.library.load (1); b.live (editor, g, juce::String (argv[2]).getFloatValue()); return 0; }

    // Graph

    const auto click = [&] (double hz, float y) { g.mouseDoubleClick (press (g, { g.toX (hz), y })); editor.tick(); };
    const auto low = [&] (int i) { return p.value (i, P::low); };
    const auto high = [&] (int i) { return p.value (i, P::high); };
    const auto drag = [&] (juce::Point<float> from, double hz) { pull (g, from, { g.toX (hz), from.y }); p.tree.copyState(); editor.tick(); };
    click (100, 200);
    b.check ("a double click adds a band", p.is (0, P::used) && g.chosen() == 0 && near (low (0) * high (0), 1e4));
    click (1000, 200);
    click (110, 200);
    b.check ("not on top of another one", p.is (1, P::used) && ! p.is (2, P::used));
    auto at = g.node (1);
    pull (g, at, at.translated (0, g.toY (6) - g.toY (0)));
    b.check ("dragging the round handle sets the level", std::abs (p.value (1, P::level) - 6) < 0.1f && near (low (1) * high (1), 1e6));
    at = g.rangeGrip (1);
    pull (g, at, at.translated (0, g.toY (-3) - g.toY (0)));
    b.check ("dragging the small handle sets the range", std::abs (p.value (1, P::range) + 12) < 0.1f);
    drag ({ g.toX (low (1)), 300 }, 400);
    b.check ("dragging an edge moves it", near (low (1), 400));
    drag ({ g.toX (low (1)), 300 }, 60);
    b.check ("an edge stops at its neighbour", low (1) == high (0));
    drag ({ g.toX (low (1)), 30 }, 300);
    b.check ("the joint handle moves both edges", near (low (1), 300) && low (1) == high (0));
    g.choose (1);
    drag ({ g.toX (low (1)), 300 }, 500);
    b.check ("the line below it moves the chosen band only", near (low (1), 500) && near (high (0), 300));
    drag ({ g.toX (low (1)), 300 }, 301);
    b.check ("edges snap together", low (1) == high (0));
    g.choose (0);
    drag ({ g.toX (high (0)), 300 }, 200);
    b.check ("the other band when that one is chosen", near (high (0), 200) && near (low (1), 300));
    drag ({ g.toX (high (0)), 300 }, 299);
    click (6000, 200);
    b.check ("a third band", p.is (2, P::used) && g.chosen() == 2);
    drag ({ g.toX (high (0)), 300 }, 220);
    b.check ("with neither chosen, a pull to the left moves the left band", near (high (0), 220) && near (low (1), 300) && g.chosen() == 0);
    drag ({ g.toX (high (0)), 300 }, 299);
    g.choose (2);
    drag ({ g.toX (high (0)), 300 }, 400);
    b.check ("and a pull to the right the right one", near (low (1), 400) && near (high (0), 300) && g.chosen() == 1);
    drag ({ g.toX (low (1)), 300 }, 301);
    drag ({ g.toX (low (1)), 30 }, 20000);
    b.check ("the joint handle never crushes a band", near (high (1) / low (1), 1.12));
    p.undo.undo();
    b.check ("undo puts both edges back", near (low (1), 300) && low (1) == high (0));
    g.split (1);
    b.check ("split cuts a band at its middle", p.is (3, P::used) && low (3) == high (1) && p.value (3, P::range) == p.value (1, P::range));
    while (g.room()) g.split (0);
    const int count = 6;
    int used = 0;
    for (int i = 0; i < count; ++i) used += p.is (i, P::used);
    b.check ("six at most", used == 6 && g.add (15000) == -1);
    for (int i = 0; i < count; ++i) { g.choose (i); editor.tick(); g.remove (i); editor.tick(); }
    used = 0;
    for (int i = 0; i < count; ++i) used += p.is (i, P::used);
    b.check ("all of them can go", used == 0 && g.chosen() == -1);

    click (1000, 200);
    const auto spot = g.node (0);
    const double width = high (0) / low (0);
    g.mouseDown (press (g, spot));
    g.mouseDrag (press (g, spot.translated (60, 0), juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::commandModifier));
    g.mouseUp (press (g, spot));
    b.check ("dragging with Ctrl makes a band wider, not higher", high (0) / low (0) > width * 1.2 && near (low (0) * high (0), 1e6) && p.value (0, P::level) == 0);
    p.show ("reach", 10);
    p.put (0, P::level, 5);
    editor.tick();
    const float five = g.toY (0) - g.node (0).y;
    p.show ("reach", 20);
    editor.tick();
    b.check ("the scale of the graph can be changed", std::abs (five / (g.toY (0) - g.node (0).y) - 2) < 0.01f);
    g.remove (0);
    editor.tick();

    // Curve

    click (1000, 200);
    auto& t = editor.transfer;
    const auto k = t.knee();
    const float before = p.value (0, P::threshold), ratio = p.value (0, P::ratio);
    const auto slide = [&] (juce::Point<float> from, juce::Point<float> by)
    {
        const auto when = juce::Time::getCurrentTime();
        const auto to = from + by;
        t.mouseDown (press (t, from));
        t.mouseDrag (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), to, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, &t, &t, when, from, when, 1, true));
        t.mouseUp (press (t, to));
    };
    slide (k, { 28, 0 });
    b.check ("dragging the curve's handle sets the threshold", std::abs (p.value (0, P::threshold) - before - 15) < 0.2f);
    slide ({ 20, 20 }, { 0, 40 });
    b.check ("dragging the curve down raises the ratio", p.value (0, P::ratio) > ratio + 1);
    editor.library.load (1);
    b.tone (60, 1000, -10);
    editor.tick();
    b.drawing (g);
    b.common (editor);
    b.extras ("mix", "threshold");
    if (argc > 5)
    {
        editor.library.load (juce::String (argv[4]).getIntValue());
        g.choose (juce::String (argv[5]).getIntValue());
        if (argc > 6) p.put (g.chosen(), P::ranged, 1);
    }
    b.picture (editor, juce::jmin (argc, 4), argv);
    return b.result();
}
