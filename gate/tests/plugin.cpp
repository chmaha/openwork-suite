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
    {
        b.fresh();
        p.put ("hears1", 37);
        p.put ("hears2", 11);
        editor.tick();
        juce::Slider* knob = nullptr;
        for (auto* c : editor.getChildren()) if (auto* s = dynamic_cast<juce::Slider*> (c); s != nullptr && std::abs (s->getValue() - 37) < 0.01) knob = s;
        const auto keys = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::altModifier), before = juce::ModifierKeys::currentModifiers;
        juce::ModifierKeys::currentModifiers = keys;
        if (knob != nullptr)
        {
            knob->mouseDown (press (*knob, { 20, 20 }, keys));
            const float held = p.value ("hears1");
            knob->mouseDrag (press (*knob, { 20, 0 }, keys));
            knob->mouseUp (press (*knob, { 20, 0 }, keys));
            b.check ("holding Alt first keeps the knob where it was", std::abs (held - 37) < 0.01f);
        }
        for (auto* c : editor.getChildren())
            if (auto* s = dynamic_cast<juce::Slider*> (c); s != nullptr && s->getTitle() == "Input")
            {
                p.put ("input", 3);
                p.put ("output", -1);
                s->mouseDown (press (*s, { 20, 20 }, keys));
                s->mouseDrag (press (*s, { 20, 0 }, keys));
                s->mouseUp (press (*s, { 20, 0 }, keys));
                std::printf ("     input %.2f, output %.2f dB\n", p.value ("input"), p.value ("output"));
                b.check ("Alt trades input for output", p.value ("input") > 3.3f && std::abs (p.value ("input") + p.value ("output") - 2) < 0.15f);
                p.put ("input", 0);
                p.put ("output", 0);
            }
        juce::ModifierKeys::currentModifiers = before;
        std::printf ("     both turned with Alt: %.1f and %.1f\n", p.value ("hears1"), p.value ("hears2"));
        b.check ("Alt turns both trigger mixes", knob != nullptr && p.value ("hears1") > 38 && std::abs (p.value ("hears1") + p.value ("hears2")) < 0.1f);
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
        d.type (0);
        d.entry->setText ("300 Hz", false);
        d.entry->onReturnKey();
        const float typed = p.value (one);
        d.type (0);
        d.entry->setText ("19000", false);
        d.entry->onReturnKey();
        b.check ("a value can be typed on a handle, up to the other one", std::abs (typed - 300) < 1 && std::abs (p.value (one) - p.value (two)) < 1);
        p.put (one, 200);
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
    {
        using Set = juce::AudioChannelSet;
        bool all = true;
        for (const auto& set : { Set::createLCR(), Set::quadraphonic(), Set::create5point0(), Set::create5point1(), Set::create7point1(), Set::create5point1point4(), Set::create7point1point2(), Set::create7point1point4(), Set::create9point1point6() })
        {
            Surround s (set);
            const auto out = s.tones (30, std::vector<double> ((size_t) set.size(), -12));
            all = all && s.fits && s.p().speakers().count == set.size() && std::all_of (out.begin(), out.end(), [] (double x) { return std::abs (x + 12) < 0.01; });
        }
        b.check ("every surround layout from LCR to 9.1.6 passes loud sound unchanged", all);
        const auto run = [&] (float link, float centre, float lfe, double loudCentre, float follows = 0, const char* loud = "L")
        {
            Surround s (Set::create7point1point4());
            s.p().put ("threshold", -30);
            s.p().put ("range", 20);
            s.p().put ("speakerlink", link);
            s.p().put ("centrejoins", centre);
            s.p().put ("centrefollows", follows);
            s.p().put ("lfe", lfe);
            std::vector<double> in (12, -40);
            in[(size_t) s.at ("C")] = loudCentre;
            in[(size_t) s.at (loud)] = -10;
            auto out = s.tones (200, in);
            for (size_t c = 0; c < out.size(); ++c) out[c] -= in[c];
            return std::array<double, 5> { out[(size_t) s.at ("L")], out[(size_t) s.at ("R")], out[(size_t) s.at ("C")], out[(size_t) s.at ("Tbl")], out[(size_t) s.at ("LFE")] };
        };
        const auto near = [] (std::array<double, 5> a, std::array<double, 5> w) { for (size_t i = 0; i < 5; ++i) if (std::abs (a[i] - w[i]) > 0.1) { std::printf ("     %.2f %.2f %.2f %.2f %.2f\n", a[0], a[1], a[2], a[3], a[4]); return false; } return true; };
        b.check ("each alone: only the loud speaker opens", near (run (0, 1, 0, -40), { 0, -20, -20, -20, 0 }));
        b.check ("pairs: left opens right", near (run (50, 1, 0, -40), { 0, 0, -20, -20, 0 }));
        b.check ("all together: one opens every speaker", near (run (100, 1, 0, -40), { 0, 0, 0, 0, 0 }));
        b.check ("a centre that stays out works alone", near (run (100, 0, 0, -40), { 0, 0, -20, 0, 0 }));
        for (const char* loud : { "L", "R", "C" }) b.check ("the centre can open with left and right", near (run (50, 0, 0, -40, 1, loud), { 0, 0, 0, -20, 0 }));
        b.check ("with each alone the centre opens alone too", near (run (0, 1, 0, -40, 1), { 0, -20, -20, -20, 0 }));
        b.check ("the LFE is left alone until it is asked for", near (run (100, 1, 1, -40), { 0, 0, 0, 0, -20 }));
        {
            Surround u (Set::create5point1());
            const auto lean = [&] (int target, const char* id, float v)
            {
                u.p().put ("target", (float) target);
                u.p().put (id, v);
                const auto got = u.play (60, [&] (int c, juce::int64 n) { return (c == u.at ("R") || c == u.at ("Rs") ? 0.15 : 0.3) * std::sin (0.13 * (double) n); });
                u.p().put (id, 0);
                return std::array<double, 3> { got[(size_t) u.at ("Ls")] + 10.46, got[(size_t) u.at ("Rs")] + 16.48, got[(size_t) u.at ("C")] + 10.46 };
            };
            const auto level = [] (double x) { return std::abs (x) < 0.1; };
            const auto right = lean (0, "wetbalance", 100), middle = lean (3, "wetbalance", -100), leaving = lean (3, "outputbalance", -100), entering = lean (3, "inputbalance", -100);
            std::printf ("     balance: right %.2f %.2f %.2f, middle %.2f %.2f %.2f dB\n", right[0], right[1], right[2], middle[0], middle[1], middle[2]);
            b.check ("balance leaves the centre alone", right[0] < -80 && level (right[1]) && level (right[2]));
            for (const auto& m : { middle, leaving, entering }) b.check ("with mid and sides apart, balance weighs middle against sides", level (m[0] + 2.5) && level (m[1] - 3.52) && level (m[2]));
            Surround s (Set::create9point1point6());
            s.p().put ("threshold", -30);
            s.p().put ("speakerlink", 75);
            std::vector<double> in (16, -34);
            for (const char* loud : { "L", "R", "C", "Ls" }) in[(size_t) s.at (loud)] = -8;
            s.window (b, in);
        }
        dynamic_cast<Frame&> (editor).tick();
        b.check ("in stereo there is no speaker panel", ! editor.speakers()->door.isVisible());
        Surround a (Set::create5point1()), t (Set::stereo());
        for (auto* s : { &a, &t }) { s->p().put ("ahead", 1); s->p().put ("over", 2); s->p().put ("threshold", -20); }
        const auto wave = [] (int c, juce::int64 i) { return c > 1 ? 0.0 : 0.3 * std::sin (0.05 * (double) i * (c + 1)) * (i / 9000 % 2 == 0 ? 1 : 0.02); };
        const auto x = a.play (150, wave), y = t.play (150, wave);
        std::printf ("     5.1 front %.6f %.6f, stereo %.6f %.6f dB\n", x[0], x[1], y[0], y[1]);
        b.check ("the front pair in 5.1 sounds as in stereo", std::abs (x[0] - y[0]) < 1e-6 && std::abs (x[1] - y[1]) < 1e-6);
    }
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
