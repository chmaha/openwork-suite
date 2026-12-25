#include "Bench.h"
#include "Surround.h"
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
    b.check ("the moving display shows the sound after the input level", std::abs (juce::Decibels::gainToDecibels (p.trace.at (p.trace.written() - 1).in) + 18) < 0.1f);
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
    p.put ("mode", 1);
    p.put ("shaping", 100);
    p.put ("threshold", -30);
    b.tone (60, 7937, -10);
    auto& own = dynamic_cast<DeEsserProcessor&> (p);
    b.check ("the graph hears the band that sticks out", std::abs (own.bandLevel[5] + 10) < 0.5f && own.bandCut[5] > 7.9f && own.bandCut[1] < 1);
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
    surroundings (b, [] (Surround& s) { s.p().put ("mode", 1); s.p().put ("low", 500); s.p().put ("high", 20000); s.p().put ("threshold", -50); s.p().put ("range", 12); s.p().put ("shaping", 30); });
    surroundings (b, [] (Surround& s) { s.p().put ("low", 500); s.p().put ("mode", 1); s.p().put ("threshold", -50); s.p().put ("range", 12); s.p().put ("link", 100); });
    b.common (editor);
    b.extras ("threshold");
    {
        juce::Random random (3);
        b.fresh();
        double z1 = 0, z2 = 0;
        b.suggest (editor.suggest, editor, [&] (std::vector<float>& s, double rate)
        {
            for (size_t i = 0; i < s.size() / 2; ++i)
            {
                const double t = (double) i / rate, beat = std::fmod (t, 0.8);
                const double y = random.nextDouble() - 0.5 + 1.0466 * z1 - 0.7396 * z2;
                z2 = std::exchange (z1, y);
                double v = 0.0002 * y;
                for (int h = 1; beat < 0.55 && h < 12; ++h) v += 0.12 / h * std::sin (942.5 * h * t);
                if (beat > 0.6 && beat < 0.72) v += y * 0.12 * std::pow (0.7, (int) (t / 0.8) % 5);
                s[2 * i] = s[2 * i + 1] = (float) v;
            }
        });
        const auto& found = editor.suggest.result();
        b.check ("  it finds every S and the band around 7 kHz", std::abs ((int) found.hits.size() - 15) <= 1 && found.low > 3000 && found.low < 7000 && found.high > 7000 && found.high < 14000);
        editor.suggest.aim (1);
        const int all = found.reached (editor.suggest.threshold());
        editor.suggest.aim (0);
        b.check ("  the slider goes from the loudest to every S", all == (int) found.sorted.size() && found.reached (editor.suggest.threshold()) <= 4);
    }
    b.drawing (d);
    b.picture (editor, argc, argv);
    return b.result();
}
