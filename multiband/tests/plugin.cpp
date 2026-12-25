#include "Bench.h"
#include "Surround.h"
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
    {
        Surround t (juce::AudioChannelSet::create5point1());
        const auto levels = [&] (const char* id, float v)
        {
            t.p().put (id, v);
            const auto got = t.play (40, [&] (int c, juce::int64 n) { const auto side = c == t.at ("L") || c == t.at ("Ls") ? 1.0 : c == t.at ("R") || c == t.at ("Rs") ? 0.5 : 1.0; return 0.1 * side * std::sin (0.13 * (double) n); });
            t.p().put (id, 0);
            return std::array<double, 3> { got[(size_t) t.at ("Ls")] + 20, got[(size_t) t.at ("Rs")] + 26.02, got[(size_t) t.at ("C")] + 20 };
        };
        const auto rest = levels ("inputbalance", 0), right = levels ("inputbalance", 100), left = levels ("outputbalance", -100), middle = levels ("outputsides", -100), sides = levels ("inputsides", 100);
        const auto level = [] (double x) { return std::abs (x) < 0.05; };
        b.check ("balance at rest changes nothing", level (rest[0]) && level (rest[1]) && level (rest[2]));
        b.check ("balance turns down one side of every pair, not the centre", right[0] < -80 && level (right[1]) && level (right[2]) && left[1] < -80 && level (left[0]) && level (left[2]));
        b.check ("only the middle, or only the sides, can be kept", level (middle[0] + 2.5) && level (middle[1] - 3.52) && level (middle[2]) && level (sides[0] + 12.04) && level (sides[1] + 6.02) && level (sides[2]));
    }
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

    const auto twice = [&] (juce::Point<float> at) { const auto when = juce::Time::getCurrentTime(); g.mouseDown (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, &g, &g, when, at, when, 2, false)); g.mouseUp (press (g, at)); editor.tick(); };
    const auto click = [&] (double hz, float y) { twice ({ g.toX (hz), y }); };
    const auto tap = [&] (juce::Point<float> at, int keys = 0) { const juce::ModifierKeys m (juce::ModifierKeys::leftButtonModifier | keys); g.mouseDown (press (g, at, m)); g.mouseUp (press (g, at, m)); editor.tick(); };
    const auto say = [&] (const char* text) { for (const char* c = text; *c != 0; ++c) g.keyPressed (juce::KeyPress (*c, 0, (juce::juce_wchar) *c)); };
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

    // Several bands

    const auto lay = [&] (std::initializer_list<std::pair<float, float>> all)
    {
        for (int i = 0; i < 6; ++i) p.put (i, P::used, 0);
        int i = 0;
        b.fresh();
        for (const auto& [a, c] : all) { p.put (i, P::low, a); p.put (i, P::high, c); p.put (i++, P::used, 1); }
        g.choose (0);
        editor.tick();
        p.tree.copyState();
    };
    lay ({ { 100, 200 }, { 300, 600 }, { 600, 1200 } });
    b.check ("one click on an empty spot chooses nothing", (tap ({ g.toX (5000), 400 }), g.chosen() == -1 && ! p.is (3, P::used)));
    tap ({ g.toX (150), 380 });
    tap ({ g.toX (400), 380 }, juce::ModifierKeys::commandModifier);
    b.check ("Ctrl-click adds a band to the choice", g.chosen() == 1 && g.picked() == 2 && g.inGroup (0));
    tap ({ g.toX (400), 380 }, juce::ModifierKeys::commandModifier);
    b.check ("and takes it out again", g.picked() == 1 && g.inGroup (0));
    tap ({ g.toX (900), 380 }, juce::ModifierKeys::shiftModifier);
    b.check ("Shift-click chooses all bands between", g.picked() == 3);
    pull (g, { g.toX (250), 380 }, { g.toX (700), 300 });
    b.check ("a box chooses the bands it touches", g.picked() == 2 && g.inGroup (1) && g.inGroup (2));
    p.put (1, P::threshold, -20);
    p.put (2, P::threshold, -40);
    g.chooseGroup (1, { false, true, true });
    editor.tick();
    auto& knob = p.parameter (1, P::threshold);
    knob.beginChangeGesture();
    p.put (1, P::threshold, -25);
    knob.endChangeGesture();
    b.check ("a knob moves every chosen band", std::abs (p.value (2, P::threshold) + 45) < 0.1f && std::abs (p.value (0, P::threshold) + 24) < 0.1f);
    p.put (1, P::threshold, -30);
    b.check ("automation moves only its own", std::abs (p.value (2, P::threshold) + 45) < 0.1f);
    pull (g, g.node (1), g.node (1).translated (0, g.toY (4) - g.toY (0)));
    b.check ("dragging a handle moves the level of all", std::abs (p.value (1, P::level) - 4) < 0.1f && std::abs (p.value (2, P::level) - 4) < 0.1f && p.value (0, P::level) == 0 && near (low (1), 300));
    g.apply (P::highSlope, 0);
    g.listenTogether();
    b.check ("chosen bands can listen to their whole range", p.is (1, P::ranged) && p.is (2, P::ranged) && ! p.is (0, P::ranged) && p.value (1, P::sideLow) == low (1) && p.value (2, P::sideLow) == low (1) && p.value (1, P::sideHigh) == high (2) && p.value (2, P::sideHigh) == high (2));
    b.check ("a menu sets all", p.band (1).highSlope == 1 && p.band (2).highSlope == 1 && p.band (0).highSlope == 4);
    g.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey));
    editor.tick();
    b.check ("Delete removes all chosen", p.is (0, P::used) && ! p.is (1, P::used) && ! p.is (2, P::used));

    lay ({ { 100, 200 }, { 300, 600 }, { 700, 1400 }, { 2000, 4000 } });
    at = g.node (0);
    pull (g, at, { at.x + g.toX (600) - g.toX (100), at.y + 9 });
    b.check ("a moved band keeps its width and level", near (low (0), 600) && near (high (0), 1200) && p.value (0, P::level) == 0);
    b.check ("bands in its way get narrower, then move along", low (1) >= high (0) * 0.999 && near (high (1) / low (1), 1.12) && low (2) >= high (1) * 0.999 && near (low (3), 2000) && near (high (3), 4000));
    p.tree.copyState();
    p.undo.undo();
    b.check ("one undo puts all of them back", near (low (0), 100) && near (high (1), 600) && near (low (2), 700));
    at = g.node (0);
    pull (g, at, { at.x + 3000, at.y });
    b.check ("pushing stops at the end of the graph", high (3) <= 20000.5f && near (high (3) / low (3), 1.12) && low (1) >= high (0) * 0.999 && near (high (0) / low (0), 2));
    p.tree.copyState();
    p.undo.undo();
    at = g.node (0);
    g.mouseDown (press (g, at));
    g.mouseDrag (press (g, { at.x + 60, at.y - 50 }, juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::altModifier));
    g.mouseUp (press (g, at));
    b.check ("Alt moves both ways at once", low (0) > 110 && p.value (0, P::level) > 1);

    lay ({ { 100, 500 }, { 500, 2500 } });
    tap ({ g.toX (500), 66 });
    b.check ("the button on a shared edge puts a band between", p.is (2, P::used) && g.chosen() == 2 && high (0) == low (2) && low (1) == high (2) && near (low (2) * high (2), 250000));
    p.tree.copyState();
    p.undo.undo();
    tap ({ g.toX (500), 90 });
    b.check ("the other one takes the edges apart", near (high (0), 500 / 1.08) && near (low (1), 540));
    g.choose (0);
    tap ({ g.node (0).x - 24, 36 });
    b.check ("S plays a band alone", p.is (0, P::solo));
    tap ({ g.node (1).x - 24, 36 }, juce::ModifierKeys::commandModifier);
    b.check ("with Ctrl only that one", p.is (1, P::solo) && ! p.is (0, P::solo));
    g.mouseDown (press (g, { g.node (1).x, 36 }));
    const bool quiet = p.is (1, P::mute);
    juce::Thread::sleep (430);
    g.mouseUp (press (g, { g.node (1).x, 36 }));
    b.check ("held down, M mutes only until you let go", quiet && ! p.is (1, P::mute));

    lay ({ { 100, 400 }, { 1000, 4000 } });
    twice (g.node (0));
    say ("3.5");
    g.keyPressed (juce::KeyPress (juce::KeyPress::tabKey));
    say ("300");
    g.keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
    b.check ("level and centre can be typed", std::abs (p.value (0, P::level) - 3.5f) < 0.06f && near (low (0), 150) && near (high (0), 600) && ! g.typing());
    twice ({ g.toX (high (0)), 300 });
    say ("5000");
    g.keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
    b.check ("a typed edge stops at the next band", high (0) == low (1));
    twice (g.node (0));
    say ("9");
    g.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
    b.check ("Escape leaves things alone", std::abs (p.value (0, P::level) - 3.5f) < 0.06f);

    p.put (0, P::ranged, 1);
    p.put (0, P::sideLow, 1000);
    p.put (0, P::sideHigh, 2000);
    g.choose (0);
    const float bar = (float) g.getHeight() - 36;
    pull (g, { g.toX (1400), bar }, { g.toX (2800), bar });
    b.check ("the listening range moves on the graph", near (p.value (0, P::sideLow), 2000) && near (p.value (0, P::sideHigh), 4000));
    drag ({ g.toX (4000), bar }, 8000);
    b.check ("and gets wider", near (p.value (0, P::sideLow), 2000) && near (p.value (0, P::sideHigh), 8000));

    const float ruler = (float) g.getHeight() - 10;
    const double held = g.toHz (400);
    pull (g, { 400, ruler }, { 400, ruler - 200 });
    b.check ("pulling the frequency scale up zooms in there", g.shown().second / g.shown().first < 6 && near (g.toHz (400), held));
    const double left = g.shown().first;
    pull (g, { 400, ruler }, { 200, ruler });
    b.check ("sideways it moves along", g.shown().first > left * 1.1);
    at = g.node (0);
    b.drawing (g);
    twice ({ 400, ruler });
    b.check ("a double click shows everything again", std::abs (g.shown().first - 20) < 0.01 && std::abs (g.shown().second - 22000) < 1);

    p.show ("reach", 10);
    editor.tick();
    at = g.node (0);
    pull (g, at, { at.x, at.y - 260 });
    b.check ("the scale grows when a band leaves it", p.view ("reach", 0) > 10 && p.value (0, P::level) > 9);
    p.show ("reach", 20);
    lay ({ { 100, 400 }, { 1000, 4000 }, { 5000, 9000 } });
    g.spread();
    b.check ("bands spread evenly", near (high (0), 200) && high (0) == low (1) && near (high (1), 2000) && high (2) > 19990);

    lay ({ { 100, 400 }, { 1000, 4000 }, { 6000, 9000 } });
    g.choose (0);
    g.chooseRun (1);
    editor.tick();
    std::vector<Value*> boxes;
    for (auto* c : editor.getChildren()) if (auto* v = dynamic_cast<Value*> (c)) boxes.push_back (v);
    if (boxes.size() > 2)
    {
        boxes[2]->showEditor();
        if (auto* t = boxes[2]->getCurrentTextEditor()) t->setText ("5");
        boxes[2]->hideEditor (false);
    }
    b.check ("a typed level reaches every chosen band", g.picked() == 2 && near (p.value (0, P::level), 5) && near (p.value (1, P::level), 5) && std::abs (p.value (2, P::level)) < 0.01f);
    lay ({ { 100, 400 }, { 1000, 4000 } });
    p.put (0, P::attack, 77);
    g.saveBand ("Slow one");
    g.saveUsual();
    g.choose (1);
    g.loadBand (Graph::shelf().getChildFile ("Slow one.xml"));
    b.check ("a band's settings can be saved and used for another", near (p.value (1, P::attack), 77) && near (low (1), 1000));
    const int extra = g.add (10000);
    b.check ("and for new bands", extra >= 0 && near (p.value (extra, P::attack), 77));
    Graph::usual().deleteFile();
    Graph::shelf().getChildFile ("Slow one.xml").deleteFile();
    for (int i = 0; i < 6; ++i) p.put (i, P::used, 0);
    b.fresh();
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
    surroundings (b, [] (Surround& s) { s.p().put ("b1_used", 1); s.p().put ("b1_low", 300); s.p().put ("b1_high", 4000); s.p().put ("b1_threshold", -40); s.p().put ("b1_range", -9); s.p().put ("b1_link", 100); });
    b.common (editor);
    {
        auto& listen = editor.listener();
        const int band = g.chosen();
        const auto letGo = [&] (int ms)
        {
            const auto start = juce::Time::getCurrentTime();
            const auto at = listen.getLocalBounds().getCentre().toFloat();
            editor.brief.mouseUp ({ juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys(), 0, 0, 0, 0, 0, &listen, &listen, start + juce::RelativeTime::milliseconds (ms), at, start, 1, false });
        };
        p.put (band, P::hear, 1);
        letGo (120);
        const bool stays = p.is (band, P::hear);
        letGo (900);
        b.check ("a click on Listen stays, holding it is only for a moment", band >= 0 && listen.getTriggeredOnMouseDown() && stays && ! p.is (band, P::hear));
    }
    b.extras ("mix", "threshold");
    {
        juce::Random random (3);
        b.fresh();
        for (int i = 0; i < P::bands; ++i) p.put (i, P::used, i < 3 ? 1 : 0);
        const float edges[] { 20, 300, 2000, 20000 };
        for (int i = 0; i < 3; ++i)
            for (const auto& [f, v] : { std::pair { P::low, edges[i] }, { P::high, edges[i + 1] } }) p.put (i, f, v);
        editor.suggest.lock (2);
        b.suggest (editor.suggest, editor, [&] (std::vector<float>& s, double rate)
        {
            for (size_t i = 0; i < s.size() / 2; ++i)
            {
                const double t = (double) i / rate, beat = std::fmod (t, 0.8);
                juce::ignoreUnused (beat);
                const double v = 0.1 * std::pow (10, 0.5 * std::sin (1.9 * t)) * std::sin (440 * t) + 0.02 * std::pow (10, 0.5 * std::sin (2.7 * t)) * std::sin (4400 * t) + 0.05 * random.nextDouble();
                s[2 * i] = s[2 * i + 1] = (float) v;
            }
        });
        const auto& found = editor.suggest.result();
        b.check ("  every band works equally often", std::abs (found.counts[0].above (found.at (0, 0.5)) - found.counts[1].above (found.at (1, 0.5))) < 0.06);
        const float mine = p.value (2, P::threshold), old = p.value (0, P::threshold);
        editor.suggest.turn (true);
        editor.suggest.use();
        b.check ("  a locked band is left alone", p.value (2, P::threshold) == mine && p.value (0, P::threshold) != old);
        editor.suggest.lock (2);
    }
    if (argc > 5)
    {
        editor.library.load (juce::String (argv[4]).getIntValue());
        g.choose (juce::String (argv[5]).getIntValue());
        if (argc > 6)
        {
            p.put (g.chosen(), P::ranged, 1);
            p.put (g.chosen(), P::sideLow, 1000);
            p.put (g.chosen(), P::sideHigh, 6000);
            const juce::String mode (argv[6]);
            g.chooseGroup (g.chosen(), { true, true });
            editor.tick();
            if (mode == "edge") g.mouseMove (press (g, { g.toX (p.value (0, P::high)), 90 }));
            if (mode == "band") g.mouseMove (press (g, { g.node (1).x, 36 }));
            if (mode == "type") g.type (Graph::Typed::centre, 1);
            if (mode == "zoom") g.zoom (200, 3000);
            if (mode == "mid") p.put (g.chosen(), P::place, 1);
        }
    }
    b.picture (editor, juce::jmin (argc, 4), argv);
    return b.result();
}
