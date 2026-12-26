#include "Bench.h"
#include "Editor.h"
#include <cmath>
#include <memory>

int main (int argc, char** argv)
{
    using namespace openwork::strip;
    juce::ScopedJuceInitialiser_GUI gui;
    Bench b (true);
    auto& p = dynamic_cast<StripProcessor&> (b.p());
    b.check ("a tone passes at its own level", std::abs (b.tone (60, 1000, -20) + 20) < 0.1f);
    b.check ("the delay is reported", p.getLatencySamples() == 8);
    p.put ("b3_gain", 6);
    p.put ("b3_freq", 1000);
    b.check ("the equaliser boosts", std::abs (b.tone (60, 1000, -20) + 14) < 0.15f);
    p.put ("eq", 0);
    b.check ("and can be switched off", std::abs (b.tone (60, 1000, -20) + 20) < 0.1f);
    b.fresh();
    p.put ("comp", 1);
    p.put ("compthreshold", -30);
    p.show ("needles", 1);
    b.check ("the compressor turns down", std::abs (b.tone (200, 1000, -10) + 25) < 0.8f);
    b.fresh();
    p.put ("gate", 1);
    b.check ("the gate closes", b.tone (300, 1000, -60) < -95);
    b.fresh();
    p.put ("flip", 1);
    p.put ("console", 0);
    b.tone (60, 1000, -20);
    b.check ("the needle rests at the level of the tone", std::abs (p.needle[0].load() + 2) < 0.1f);
    b.fresh();
    p.put ("balance", 100);
    b.check ("balance turns down the left", b.tone (60, 1000, -20) < 0 && b.level (0) < -90 && b.level (1) > -21);
    b.fresh();

    p.put ("stage", 3);
    p.put ("push", 24);
    b.check ("the output stage keeps the volume", std::abs (b.tone (100, 1000, -20) + 20) < 0.5f && p.getLatencySamples() == 8);
    b.fresh();

    {
        const auto changes = [] (const std::function<float (double)>& level, double seconds)
        {
            Warmth w;
            juce::String was;
            int count = 0;
            for (double t = 0; t < seconds; t += 1.0 / 60) { const juce::String now (w.follow (level (t), 1.0 / 60)); if (t > 3 && now != was) ++count; was = now; }
            return std::pair { count, was };
        };
        const auto beats = [] (float loud, float quiet, double every) { return [=] (double t) { return loud + (quiet - loud) * (float) (std::fmod (t, every) / every); }; };
        int most = 0;
        for (float at = -30; at < 6; at += 1)
            for (double every : { 0.1, 0.25, 0.5, 1.0 }) most = juce::jmax (most, changes (beats (at, at - 14, every), 20).first);
        std::printf ("     the word changes %d times at most in 17 seconds of steady beats\n", most);
        b.check ("the word under Drive does not flicker", most <= 1);
        b.check ("  but follows a real change", changes ([] (double t) { return t < 6 ? -25.0f : 0.0f; }, 8).second == "Hot" && changes ([] (double t) { return t < 6 ? 0.0f : -25.0f; }, 14).second == "Clean" && changes ([] (double t) { return t < 6 ? 0.0f : -100.0f; }, 14).second.isEmpty());
    }

    std::unique_ptr<juce::AudioProcessorEditor> window (p.createEditorIfNeeded());
    auto& editor = dynamic_cast<StripEditor&> (*window);
    editor.tick();
    {
        p.put ("comp", 1);
        p.put ("compthreshold", -30);
        b.tone (200, 1000, -10);
        for (int i = 0; i < 11; ++i) { b.tone (3, 1000, -10); editor.tick(); }
        const float shown = editor.needles.reading (1);
        for (int i = 0; i < 100; ++i) editor.tick();
        std::printf ("     reduction needle %.1f dB, after the sound stops %.1f\n", shown, editor.needles.reading (1));
        b.check ("the needle holds the reduction between blocks and lets go in silence", std::abs (shown - 15) < 0.5f && editor.needles.reading (1) < 0.5f);
        b.fresh();
        p.show ("needles", 0);
    }
    {
        const auto was = p.order();
        auto& path = editor.path;
        const auto a = path.row (3).getCentre(), to = path.row (0).getCentre();
        pull (path, a.withX (60), to.withX (60));
        editor.tick();
        b.check ("dragging a block in the path moves the section", p.order() == Order { Module::comp, Module::console, Module::gate, Module::eq } && editor.section (3).getX() < editor.section (0).getX());
        p.undo.undo();
        editor.tick();
        b.check ("moving a section can be undone", p.order() == was);
        const juce::Point<float> lamp (path.row (1).getRight() - 13, path.row (1).getCentreY());
        pull (path, lamp, lamp);
        b.check ("a lamp in the path switches its section", p.on ("gate") && p.order() == was);
        p.put ("gate", 0);
        auto& head = editor.heads[0];
        const juce::Point<float> start (20, 10);
        pull (head, start, start.translated ((float) (editor.section (2).getCentreX() - head.getX()), 0));
        editor.tick();
        b.check ("dragging a section by its name moves it", p.order() == Order { Module::gate, Module::eq, Module::console, Module::comp });
        p.arrange (was);
        editor.tick();
    }
    {
        auto& d = editor.curve;
        const auto k = d.grip (4);
        pull (d, k, k.translated (40, -30));
        b.check ("dragging a dot sets frequency and gain", p.value ("b3_gain") > 3 && p.value ("b3_freq") > 1300 && d.grip (4).getDistanceFrom (k.translated (40, -30)) < 1.5f);
        b.fresh();
    }
    {
        bool inside = true, clear = true;
        for (auto size : { juce::Point<int> (1240, 744), { 1360, 812 }, { 2200, 1300 } })
        {
            editor.setSize (size.x, size.y);
            editor.tick();
            const auto all = editor.spots();
            for (size_t i = 0; i < all.size(); ++i)
            {
                inside = inside && editor.getLocalBounds().contains (all[i].second);
                for (size_t j = i + 1; j < all.size(); ++j)
                    if (all[i].second.reduced (2).intersects (all[j].second.reduced (2))) { clear = false; std::printf ("     %s covers %s at %d\n", all[i].first.toRawUTF8(), all[j].first.toRawUTF8(), size.x); }
            }
        }
        b.check ("every control is inside the window at any size", inside);
        b.check ("no control covers another", clear);
        editor.setSize (1360, 812);
    }
    b.common (editor);
    b.extras ("drive");
    b.drawing (editor.curve);
    if (argc > 1)
    {
        for (const auto& [id, v] : std::vector<std::pair<const char*, float>> { { "drive", 9 }, { "iron", 35 }, { "channel", 8 }, { "gate", 1 }, { "gatethreshold", -34 }, { "desk", 2 }, { "lowon", 1 }, { "lowcut", 73 }, { "peak", 25 }, { "vintage", 1 }, { "b1_gain", 2 }, { "b2_gain", -4 }, { "b4_gain", 3 }, { "b5_gain", 4 }, { "comp", 1 }, { "compthreshold", -24 }, { "compmakeup", 10 }, { "stage", 6 }, { "push", 6 } }) p.put (id, v);
        editor.setSize (1360, 812);
    }
    b.picture (editor, argc, argv);
    if (argc > 1)
        for (int small = 0; small < 2; ++small)
        {
            p.show ("needles", 1);
            if (small == 0) p.arrange ({ Module::gate, Module::eq, Module::comp, Module::console });
            else editor.setSize (1240, 744);
            editor.tick();
            const juce::File file (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (argv[1]).replace (".png", small == 0 ? "_order.png" : "_small.png")));
            file.deleteFile();
            juce::FileOutputStream stream (file);
            juce::PNGImageFormat().writeImageToStream (editor.createComponentSnapshot (editor.getLocalBounds()), stream);
        }
    return b.result();
}
