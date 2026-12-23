#include "Bench.h"
#include "Editor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    Bench b (false);
    auto& p = dynamic_cast<ReverbProcessor&> (b.p());
    using P = ReverbProcessor;
    b.check ("no delay", p.getLatencySamples() == 0);
    p.put ("mix", 0);
    b.tone (20, 1000, -20);
    b.check ("mix at zero leaves the sound alone", std::abs (b.tone (20, 1000, -20) + 20) < 0.01f);
    b.fresh();
    p.put ("mix", 100);
    const float wet = b.play (100, [&] (int i, int) { return i % 7 == 0 ? 0.2 : -0.03; });
    b.check ("the reverb is heard", wet > -40 && wet < 0);
    const float ring = b.play (20, [] (int, int) { return 0.0; });
    b.check ("and rings on", ring > -60);
    b.fresh();

    std::unique_ptr<juce::AudioProcessorEditor> window (p.createEditorIfNeeded());
    auto& editor = dynamic_cast<ReverbEditor&> (*window);
    auto& c = editor.curves;
    for (int graph = 0; graph < 2; ++graph)
    {
        p.show ("graph", graph);
        p.put (graph, 0, P::on, 0);
        editor.tick();
        const auto at = juce::Point<float> (500, 150);
        const int made = c.add (at);
        editor.tick();
        b.check ("a new point lands where it was put", made == 0 && c.handle (0).getDistanceFrom (at) < 2);
        pull (c, c.handle (0), { 620, 230 });
        b.check ("a point follows the mouse", c.handle (0).getDistanceFrom ({ 620, 230 }) < 2);
        p.put (graph, 0, P::shape, 2);
        pull (c, c.handle (0), { 700, 160 });
        b.check ("a shelf follows the mouse", c.handle (0).getDistanceFrom ({ 700, 160 }) < 8);
        for (int i = 1; i < P::bands; ++i) c.add ({ 100.0f + 150 * (float) i, 200 });
        b.check ("there is room for six points", c.add ({ 60, 200 }) == -1);
        c.remove (0);
        b.check ("a point can be removed", p.value (graph, 0, P::on) < 0.5f);
    }
    b.fresh();
    b.check ("it opens as a hall of 2.6 seconds", std::abs (p.value ("decay") - 2.6f) < 0.01f && editor.library.name() == "Large Hall");
    p.put ("mix", 77);
    p.show ("lockmix", 1);
    editor.tick();
    editor.library.load (0);
    b.check ("a locked mix stays when a preset is loaded", std::abs (p.value ("mix") - 77) < 0.1f);
    p.show ("lockmix", 0);
    p.show ("graph", 0);
    editor.tick();
    b.tone (4, 1000, -20);
    editor.tick();
    b.check ("the meter shows the level", editor.slim.shown() > -30);
    {
        p.show ("tail", 0);
        editor.tick();
        juce::Image canvas (juce::Image::ARGB, c.getWidth(), c.getHeight(), true);
        juce::Graphics g (canvas);
        c.paint (g);
        const auto at = c.handle (0);
        int found = 0;
        for (int x : { 900, 1000, 1100 })
        {
            float top = 0;
            for (int y = (int) at.y - 60; y < (int) at.y + 200; ++y) top = juce::jmax (top, canvas.getPixelAt (x, y).getBrightness());
            found += top > 0.8f;
        }
        b.check ("the curve is drawn", found == 3);
        p.show ("tail", 1);
    }
    b.common (editor);
    b.drawing (c);
    if (argc > 4)
    {
        const int look = juce::String (argv[4]).getIntValue();
        const auto point = [&] (int g, int i, float shape, float hz, float amount, float q) { p.put (g, i, P::shape, shape); p.put (g, i, P::frequency, hz); p.put (g, i, P::amount, amount); p.put (g, i, P::q, q); p.put (g, i, P::on, 1); };
        if (look > 0)
        {
            point (0, 0, 1, 110, 145, 0.7f);
            point (0, 1, 0, 480, 68, 0.55f);
            point (0, 2, 2, 5200, 55, 0.7f);
            point (1, 0, 3, 90, 0, 0.7f);
            point (1, 1, 0, 2600, -3.5f, 0.6f);
            point (1, 2, 2, 9000, 3, 0.7f);
            c.choose (1);
        }
        if (argc > 6) editor.setSize (juce::String (argv[5]).getIntValue(), juce::String (argv[6]).getIntValue());
        p.show ("graph", look == 2 ? 1 : 0);
        if (look == 2) p.put ("sync", 1);
        argc = 4;
    }
    b.picture (editor, argc, argv);
    return b.result();
}
