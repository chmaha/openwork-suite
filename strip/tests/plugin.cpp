#include "Bench.h"
#include "Surround.h"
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
    // Surround

    {
        using Set = juce::AudioChannelSet;
        bool all = true, tight = true;
        for (const auto& set : { Set::createLCR(), Set::quadraphonic(), Set::create5point0(), Set::create5point1(), Set::create7point1(), Set::create5point1point4(), Set::create7point1point4(), Set::create9point1point6() })
        {
            Surround s (set);
            const auto out = s.tones (30, std::vector<double> ((size_t) set.size(), -20));
            all = all && s.fits && std::all_of (out.begin(), out.end(), [] (double x) { return std::abs (x + 20) < 0.1; });
            Surround hit (set);
            juce::AudioBuffer<float> sound (hit.made->getTotalNumInputChannels(), 512);
            juce::MidiBuffer none;
            sound.clear();
            for (int c = 0; c < set.size(); ++c) sound.setSample (c, 100, 0.5f);
            hit.made->processBlock (sound, none);
            for (int c = 0; c < set.size(); ++c)
            {
                int top = 0;
                for (int i = 0; i < 512; ++i) if (std::abs (sound.getSample (c, i)) > std::abs (sound.getSample (c, top))) top = i;
                tight = tight && (hit.p().speakers().labels[c] == "LFE" ? top == 108 : std::abs (top - 108) <= 1);
            }
        }
        b.check ("every surround layout from LCR to 9.1.6 passes a tone at its level", all);
        b.check ("  and all speakers arrive together, the untouched LFE too", tight);

        const auto gate = [&] (float link, float centre, float lfe, float follows = 0, const char* loud = "L")
        {
            Surround s (Set::create7point1point4());
            for (const auto& [id, v] : std::vector<std::pair<const char*, float>> { { "gate", 1 }, { "console", 0 }, { "gatethreshold", -30 }, { "gaterange", 20 }, { "gateratio", 20 }, { "speakerlink", link }, { "centrejoins", centre }, { "centrefollows", follows }, { "lfe", lfe } }) s.p().put (id, v);
            std::vector<double> in (12, -40);
            in[(size_t) s.at (loud)] = -10;
            auto out = s.tones (200, in);
            for (size_t c = 0; c < out.size(); ++c) out[c] -= in[c];
            return std::array<double, 5> { out[(size_t) s.at ("L")], out[(size_t) s.at ("R")], out[(size_t) s.at ("C")], out[(size_t) s.at ("Tbl")], out[(size_t) s.at ("LFE")] };
        };
        const auto near = [] (std::array<double, 5> a, std::array<double, 5> w) { for (size_t i = 0; i < 5; ++i) if (std::abs (a[i] - w[i]) > 0.1) { std::printf ("     %.2f %.2f %.2f %.2f %.2f\n", a[0], a[1], a[2], a[3], a[4]); return false; } return true; };
        b.check ("gate, each alone: only the loud speaker opens", near (gate (0, 1, 0), { 0, -20, -20, -20, 0 }));
        b.check ("gate, pairs: left opens right", near (gate (50, 1, 0), { 0, 0, -20, -20, 0 }));
        b.check ("gate, all together: one opens every speaker", near (gate (100, 1, 0), { 0, 0, 0, 0, 0 }));
        b.check ("gate, a centre that stays out works alone", near (gate (100, 0, 0), { 0, 0, -20, 0, 0 }));
        for (const char* loud : { "L", "R", "C" }) b.check ("gate, the centre can open with left and right", near (gate (50, 0, 0, 1, loud), { 0, 0, 0, -20, 0 }));
        b.check ("gate, the LFE works when asked for", near (gate (100, 1, 1), { 0, 0, 0, 0, -20 }));

        const auto coloured = [] (Surround& s, float lfe) { for (const auto& [id, v] : std::vector<std::pair<const char*, float>> { { "drive", 24 }, { "iron", 50 }, { "stage", 3 }, { "push", 12 }, { "b3_gain", 6 }, { "b3_freq", 1000 }, { "lfe", lfe } }) s.p().put (id, v); };
        for (float asked : { 0.0f, 1.0f })
        {
            Surround s (Set::create5point1());
            coloured (s, asked);
            const auto out = s.tones (60, std::vector<double> (6, -20));
            std::printf ("     LFE %s: %.3f dB, left %.3f\n", asked > 0 ? "on" : "off", out[(size_t) s.at ("LFE")] + 20, out[0] + 20);
            b.check (asked > 0 ? "the LFE goes through the whole strip when asked for" : "the LFE is left alone by every section", asked > 0 ? out[(size_t) s.at ("LFE")] > -16 : std::abs (out[(size_t) s.at ("LFE")] + 20) < 0.02);
            if (asked > 0) continue;
            juce::Random random (5);
            std::vector<float> went, came;
            juce::AudioBuffer<float> sound (s.made->getTotalNumInputChannels(), 512);
            juce::MidiBuffer none;
            for (int k = 0; k < 20; ++k)
            {
                for (int c = 0; c < sound.getNumChannels(); ++c) for (int i = 0; i < 512; ++i) sound.setSample (c, i, random.nextFloat() - 0.5f);
                for (int i = 0; i < 512; ++i) went.push_back (sound.getSample (s.at ("LFE"), i));
                s.made->processBlock (sound, none);
                for (int i = 0; i < 512; ++i) came.push_back (sound.getSample (s.at ("LFE"), i));
            }
            bool exact = true;
            for (size_t i = 600; i < came.size(); ++i) exact = exact && std::abs (came[i] - went[i - 8]) < 1e-7f;
            b.check ("  sample for sample", exact);
        }
        {
            Surround s (Set::create5point1());
            s.p().put ("balance", 100);
            const auto out = s.tones (60, std::vector<double> (6, -20));
            b.check ("balance leaves the centre alone", out[(size_t) s.at ("L")] < -90 && out[(size_t) s.at ("Ls")] < -90 && std::abs (out[(size_t) s.at ("R")] + 20) < 0.1 && std::abs (out[(size_t) s.at ("C")] + 20) < 0.1);
            s.p().put ("balance", 0);
            std::vector<double> in (6, -60);
            in[(size_t) s.at ("Ls")] = -20;
            in[(size_t) s.at ("LFE")] = -3;
            s.tones (150, in);
            auto& strip = dynamic_cast<StripProcessor&> (s.p());
            const float l = strip.needle[0].load(), r = strip.needle[1].load();
            in[(size_t) s.at ("C")] = -26;
            s.tones (150, in);
            std::printf ("     needles %.1f %.1f, with the centre %.1f %.1f\n", l, r, strip.needle[0].load(), strip.needle[1].load());
            b.check ("each needle shows the loudest speaker on its side", std::abs (l + 2) < 0.2f && r < -35 && std::abs (strip.needle[0].load() + 2) < 0.2f && std::abs (strip.needle[1].load() + 8) < 0.2f);
        }
        {
            Surround s (Set::create7point1point4());
            for (const auto& [id, v] : std::vector<std::pair<const char*, float>> { { "hiss", 100 }, { "channel", 23 } }) s.p().put (id, v);
            juce::AudioBuffer<float> sound (s.made->getTotalNumInputChannels(), 512);
            juce::MidiBuffer none;
            std::vector<std::vector<double>> heard (12);
            for (int k = 0; k < 100; ++k)
            {
                sound.clear();
                s.made->processBlock (sound, none);
                for (int c = 0; c < 12 && k > 10; ++c) for (int i = 0; i < 512; ++i) heard[(size_t) c].push_back (sound.getSample (c, i));
            }
            double most = 0;
            for (size_t i = 0; i < 12; ++i)
                for (size_t j = i + 1; j < 12; ++j)
                {
                    double x = 0, y = 0, xy = 0;
                    for (size_t n = 0; n < heard[i].size(); ++n) { x += heard[i][n] * heard[i][n]; y += heard[j][n] * heard[j][n]; xy += heard[i][n] * heard[j][n]; }
                    if (x > 0 && y > 0) most = std::max (most, std::abs (xy) / std::sqrt (x * y));
                }
            std::printf ("     hiss of two speakers alike by %.3f at most\n", most);
            b.check ("every speaker has a hiss of its own", most > 0 && most < 0.05);
        }
        for (const bool live : { false, true })
        {
            Surround s (Set::create7point1point4());
            for (const auto& [id, v] : std::vector<std::pair<const char*, float>> { { "comp", 1 }, { "gate", 1 }, { "gatethreshold", -50 }, { "compthreshold", -30 }, { "drive", 12 } }) s.p().put (id, v);
            juce::AudioBuffer<float> sound (s.made->getTotalNumInputChannels(), 64);
            juce::MidiBuffer none;
            juce::int64 at = 0;
            std::array<double, 12> last {}, slope {};
            double jump = 0;
            bool sane = true;
            for (int k = 0; k < 3000; ++k)
            {
                if (live && k > 300 && k % 100 == 0)
                {
                    const int turn = k / 100;
                    s.p().put ("lfe", (float) (turn % 2));
                    if (turn % 3 == 0) s.p().put ("order", (float) (turn % 24));
                    if (turn % 5 == 0) s.p().put ("stage", (float) (turn % 7));
                    s.p().put ("comp", (float) (turn % 4 != 0));
                }
                for (int i = 0; i < 64; ++i, ++at) for (int c = 0; c < 12; ++c) sound.setSample (c, i, (float) (0.2 * std::sin (2 * juce::MathConstants<double>::pi * 100 * (double) at / 48000)));
                s.made->processBlock (sound, none);
                for (int c = 0; c < 12; ++c)
                    for (int i = 0; i < 64; ++i)
                    {
                        const double x = sound.getSample (c, i), now = x - last[(size_t) c];
                        sane = sane && std::isfinite (x) && std::abs (x) < 2;
                        if (k > 200) jump = std::max (jump, std::abs (now - slope[(size_t) c]));
                        slope[(size_t) c] = now;
                        last[(size_t) c] = x;
                    }
            }
            std::printf ("     sharpest bend %s: %.5f\n", live ? "while switching" : "at rest", jump);
            b.check (live ? "switching the LFE, the order and the stage in surround does not click" : "surround runs clean", sane && jump < (live ? 0.004 : 0.001));
        }
        surroundings (b, [] (Surround& s) { for (const auto& [id, v] : std::vector<std::pair<const char*, float>> { { "comp", 1 }, { "compthreshold", -30 }, { "compratio", 4 } }) s.p().put (id, v); });
    }
    editor.tick();
    b.check ("in stereo there is no speaker panel", ! editor.speakers()->door.isVisible());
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
