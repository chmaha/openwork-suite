#pragma once
#include "Pace.h"
#include "Aside.h"
#include "Adviser.h"
#include "Frame.h"
#include "Tidy.h"
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <thread>
#include <vector>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

struct Host : juce::AudioPlayHead
{
    double beat = 0, tempo = 120;
    bool running = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setBpm (tempo);
        p.setPpqPosition (beat);
        p.setIsPlaying (running);
        return p;
    }
};

class Bench
{
public:
    explicit Bench (bool keyed) : hasSide (keyed) { std::setvbuf (stdout, nullptr, _IONBF, 0); made.reset (createPluginFilter()); p().setRateAndBufferSizeDetails (48000, 512); p().prepareToPlay (48000, 512); }
    Base& p() { return dynamic_cast<Base&> (*made); }
    void check (const char* name, bool ok) { good = good && ok; std::printf ("%-4s %s\n", ok ? "ok" : "FAIL", name); }
    void fresh() { for (auto* q : p().getParameters()) q->setValueNotifyingHost (q->getDefaultValue()); }

    template <typename Wave> float play (int blocks, Wave&& wave)
    {
        for (int k = 0; k < blocks; ++k)
        {
            for (int i = 0; i < 512; ++i, ++clock)
                for (int c = 0; c < 2; ++c) buffer.setSample (c, i, (float) wave (clock, c));
            p().processBlock (buffer, midi);
            midi.clear();
        }
        return juce::Decibels::gainToDecibels (buffer.getMagnitude (0, 512));
    }

    float tone (int blocks, double hz, double level) { return play (blocks, [&] (int i, int) { return std::pow (10, level / 20) * std::sin (2 * juce::MathConstants<double>::pi * hz * (i % 48000) / 48000); }); }

    juce::MidiBuffer midi;
    float level (int channel) const { return juce::Decibels::gainToDecibels (buffer.getMagnitude (channel, 0, 512)); }

    void common (Frame& frame, const char* knob = "output")
    {
        check ("numbers are short", tidy (p()));
        fresh();
        tone (4, 1000, -20);
        p().refreshLatency();
        const int late = p().getLatencySamples();
        p().put ("bypass", 1);
        tone (10, 1000, -20);
        std::vector<float> in;
        juce::Random random (5);
        while ((int) in.size() < late + 1024)
        {
            for (int i = 0; i < 512; ++i) { const float v = random.nextFloat() - 0.5f; in.push_back (v); buffer.setSample (0, i, v); buffer.setSample (1, i, v); }
            p().processBlock (buffer, midi);
        }
        float off = 0;
        for (int i = 0; i < 512; ++i) off = juce::jmax (off, std::abs (buffer.getSample (0, i) - in[in.size() - 512 + (size_t) i - (size_t) late]));
        check ("bypass passes the input unchanged, only delayed", off == 0);
        fresh();

        if (p().tree.getParameter ("output") != nullptr)
        {
            const auto turned = [&] (float output, double level)
            {
                fresh();
                p().put ("output", output);
                tone (400, 1000, level);
                const float on = p().loudOut.recent;
                p().put ("bypass", 1);
                const float first = tone (20, 1000, level), later = tone (400, 1000, level);
                return std::array<float, 4> { on, p().loudOut.recent, first, later };
            };
            const auto plainly = turned (-6, -20);
            p().bypassEvenly (true);
            const auto down = turned (-6, -20), up = turned (6, -20), loud = turned (12, -2);
            std::printf ("     bypass at equal loudness: %.2f to %.2f, %.2f to %.2f, peak near full scale %.2f dB\n", down[0], down[1], up[0], up[1], loud[2]);
            check ("normal bypass ignores loudness", std::abs (plainly[2] + 20) < 0.01f);
            check ("bypass at equal loudness matches and holds still", std::abs (down[0] - down[1]) < 0.1f && std::abs (up[0] - up[1]) < 0.1f && std::abs (down[2] - down[3]) < 0.001f && std::abs (up[2] - up[3]) < 0.001f);
            check ("bypass at equal loudness never clips", loud[2] <= 0.01f);
            juce::MemoryBlock kept;
            p().getStateInformation (kept);
            p().bypassEvenly (false);
            p().setStateInformation (kept.getData(), (int) kept.getSize());
            check ("the session remembers how to bypass", p().bypassesEvenly());
            p().bypassEvenly (false);
            fresh();
        }

        for (auto* c : frame.getChildren())
            if (auto* t = dynamic_cast<Tool*> (c); t != nullptr && t->getTitle() == "Bypass")
            {
                bool asked = false;
                const auto menu = std::exchange (t->onMenu, [&asked] { asked = true; });
                const auto now = juce::Time::getCurrentTime();
                const auto press = [&] (int button) { const juce::Point<float> at (5, 5); return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (button), 0, 0, 0, 0, 0, t, t, now, at, now, 1, false); };
                t->mouseDown (press (juce::ModifierKeys::rightButtonModifier));
                t->mouseUp (press (juce::ModifierKeys::rightButtonModifier));
                check ("right-click on bypass opens its menu and does not bypass", menu != nullptr && asked && ! p().on ("bypass"));
                t->onMenu = menu;
            }

        const auto names = frame.library.factory();
        bool loaded = true;
        for (int i = 0; i < names.size(); ++i)
        {
            frame.library.load (i);
            loaded = loaded && frame.library.name() == names[i] && ! frame.library.edited();
            const float peak = play (60, [&] (int, int) { return random.nextFloat() - 0.5f; });
            loaded = loaded && std::isfinite (peak) && peak < 24;
            frame.tick();
            if (! loaded) { std::printf ("     %s: %.1f dB\n", names[i].toRawUTF8(), peak); break; }
        }
        check ("presets load and play", loaded);
        frame.library.load (0);
        auto* output = p().tree.getParameter (knob);
        output->setValueNotifyingHost (0.3f);
        check ("a changed preset is marked as edited", frame.library.edited());

        p().chooseSide (1);
        output->setValueNotifyingHost (0.7f);
        p().chooseSide (0);
        check ("A and B keep their own settings", std::abs (output->getValue() - 0.3f) < 0.001f);
        p().undo.undo();
        const bool other = p().side() == 1 && std::abs (output->getValue() - 0.7f) < 0.001f;
        p().undo.redo();
        check ("switching between A and B can be undone", other && p().side() == 0 && std::abs (output->getValue() - 0.3f) < 0.001f);

        {
            const auto kept = juce::File::createTempFile ("openwork");
            frame.library.save (kept);
            const auto called = frame.library.name();
            frame.library.load (1);
            const float other = output->getValue();
            frame.library.load (kept);
            const bool opened = std::abs (output->getValue() - 0.3f) < 0.001f && frame.library.name() == called && ! frame.library.edited();
            p().undo.undo();
            const bool back = std::abs (output->getValue() - other) < 0.001f && frame.library.name() == frame.library.factory()[1] && ! frame.library.edited();
            p().undo.undo();
            check ("opening a saved preset can be undone, name and all", opened && back && std::abs (output->getValue() - 0.3f) < 0.001f && frame.library.name() == called);
            kept.deleteFile();
        }

        juce::Random dice (11);
        bool sound = true;
        for (int round = 0; round < 40; ++round)
        {
            for (auto* q : p().getParameters()) if (q != p().getBypassParameter() && q != output) q->setValueNotifyingHost (dice.nextFloat());
            const float peak = play (12, [&] (int, int) { return dice.nextFloat() - 0.5f; });
            if (! std::isfinite (peak) || peak > 60) { sound = false; std::printf ("     round %d: %.1f dB\n", round, peak); }
        }
        check ("random settings never blow up", sound);

        const auto settled = [] (juce::AudioProcessorParameter* q) { return q->isBoolean() ? std::round (q->getValue()) : q->getValue(); };
        std::vector<float> values;
        for (auto* q : p().getParameters()) values.push_back (settled (q));
        juce::MemoryBlock state;
        p().getStateInformation (state);
        std::unique_ptr<juce::AudioProcessor> again (createPluginFilter());
        again->setStateInformation (state.getData(), (int) state.getSize());
        float worst = 0;
        for (int i = 0; i < again->getParameters().size(); ++i) worst = juce::jmax (worst, std::abs (settled (again->getParameters()[i]) - values[(size_t) i]));
        check ("settings survive saving and loading", worst < 0.001f);
        for (auto* q : again->getParameters()) q->setValueNotifyingHost (q->getDefaultValue());
        auto layout = again->getBusesLayout();
        if (hasSide)
        {
            layout.inputBuses.getReference (1) = juce::AudioChannelSet::stereo();
            check ("a stereo sidechain fits", again->setBusesLayout (layout));
            again->prepareToPlay (48000, 512);
            juce::AudioBuffer<float> four (4, 512);
            four.clear();
            again->processBlock (four, midi);
            layout.inputBuses.getReference (1) = juce::AudioChannelSet::disabled();
        }
        layout.inputBuses.getReference (0) = layout.outputBuses.getReference (0) = juce::AudioChannelSet::mono();
        check ("mono works", again->setBusesLayout (layout));
        again->prepareToPlay (44100, 64);
        juce::AudioBuffer<float> one (1, 200);
        one.clear();
        again->processBlock (one, midi);
        check ("silence stays silent, in blocks longer than promised", one.getMagnitude (0, 200) == 0);
        fresh();
    }

    void suggest (Adviser& a, juce::AudioProcessorEditor& window, const std::function<void (std::vector<float>&, double rate)>& play)
    {
        auto& frame = dynamic_cast<Frame&> (window);
        const auto state = [this] { juce::String s; for (auto* q : p().getParameters()) s << q->getValue() << "/"; return s; };
        const auto finish = [&] { for (int i = 0; i < 12000 && (i < 3 || a.working()); ++i) { juce::Thread::sleep (10); a.advance(); } };
        a.turn (true);
        check ("suggest opens without changing anything", a.open() && ! a.ready());
        const auto before = state();
        a.listen (true);
        a.listen (false);
        finish();
        check ("  too short a part gives no suggestion", ! a.ready());
        a.hear (std::vector<float> (2 * 48000 * 8, 0.0f), {}, 48000);
        finish();
        check ("  nor does silence", ! a.ready());
        std::vector<float> sound (2 * 48000 * 12);
        play (sound, 48000);
        a.listen (true);
        for (size_t at = 0; at + 1024 <= sound.size(); at += 1024)
        {
            for (int i = 0; i < 512; ++i) for (int c = 0; c < 2; ++c) buffer.setSample (c, i, sound[at + (size_t) (2 * i + c)]);
            p().processBlock (buffer, midi);
        }
        a.listen (false);
        finish();
        check ("  listening gives a suggestion and changes nothing", a.ready() && state() == before);
        juce::Image image (juce::Image::RGB, juce::jmax (1, a.getWidth()), juce::jmax (1, a.getHeight()), true);
        { juce::Graphics g (image); a.paintEntireComponent (g, true); }
        if (const char* to = std::getenv ("SUGGEST_PICTURE"))
        {
            const juce::File file (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (to)));
            file.deleteFile();
            juce::FileOutputStream out (file);
            juce::PNGImageFormat().writeImageToStream (image, out);
        }
        p().tree.copyState();
        a.use();
        const bool set = state() != before && ! a.open();
        p().undo.undo();
        check ("  the button sets it and one undo takes it back", set && state() == before);
        frame.tick();
    }

    void blind (Frame& frame, const char* knob)
    {
        auto& trial = *frame.blind();
        auto& r = p().replay;
        const auto start = p().tree.getParameter (knob)->getValue();
        if (p().tree.getParameter ("output") != nullptr) p().put ("output", -3);
        std::vector<float> piece ((size_t) (2 * 6 * 48000));
        juce::Random dice (3);
        for (size_t i = 0; i < piece.size() / 2; ++i)
        {
            const double t = (double) i / 48000, beat = std::fmod (t, 0.5), e = std::exp (-6 * beat);
            for (size_t c = 0; c < 2; ++c) piece[2 * i + c] = (float) (e * (0.2 * std::sin (6.283185 * 220 * t) + 0.12 * std::sin (6.283185 * (c == 0 ? 1760 : 2093) * t) + 0.08 * (dice.nextDouble() - 0.5)) + 0.002);
        }
        int from = 0;
        std::vector<float> out;
        const auto run = [&] (int blocks)
        {
            out.clear();
            for (int k = 0; k < blocks; ++k)
            {
                for (int i = 0; i < 512; ++i, from = (from + 1) % (6 * 48000))
                    for (int c = 0; c < 2; ++c) buffer.setSample (c, i, piece[(size_t) (2 * from + c)]);
                p().processBlock (buffer, midi);
                for (int i = 0; i < 512; ++i) out.push_back (buffer.getSample (0, i));
            }
        };
        const auto ready = [&]
        {
            from = 0;
            run (6 * 48000 / 512 + 2);
            for (int i = 0; i < 6000 && r.state() != Replay::ready && r.state() != Replay::failed; ++i) { trial.advance(); juce::Thread::sleep (10); }
            trial.advance();
            return trial.step() == Trial::test;
        };
        p().prepareToPlay (48000, 512);
        trial.turn (true);
        frame.tick();
        bool covered = trial.open();
        for (int i = frame.getIndexOfChildComponent (&trial) + 1; i < frame.getNumChildComponents(); ++i)
            if (const auto* c = frame.getChildComponent (i); c->isVisible() && dynamic_cast<const juce::ResizableCornerComponent*> (c) == nullptr) covered = covered && ! c->getBounds().intersects (trial.getBounds());
        check ("the blind test covers the whole window below the title", covered);
        trial.begin();
        const bool made = ready();
        if (! made) std::printf ("     blind test: %s\n", r.trouble());
        check ("a blind test records a passage and makes both versions", made);
        if (made)
        {
            float off = 0;
            for (size_t i = 0; i < piece.size(); ++i) off = juce::jmax (off, std::abs (r.sound (1)[i] - piece[i]));
            check ("  without the plugin is the untouched sound", off < 1e-6f);

            openwork::Loudness a, b;
            for (auto* m : { &a, &b }) m->prepare (48000);
            for (size_t i = 0; i < piece.size() / 2; ++i)
            {
                double one[2], two[2];
                for (size_t c = 0; c < 2; ++c) { one[c] = r.sound (0)[2 * i + c] * r.gain (0); two[c] = r.sound (1)[2 * i + c] * r.gain (1); }
                const double *x[] { one, one + 1 }, *y[] { two, two + 1 };
                a.process (x, 2, 1);
                b.process (y, 2, 1);
            }
            check ("  both are equally loud", std::abs (a.whole - b.whole) < 0.06f);

            run (20);
            check ("  nothing sounds until a version is chosen", buffer.getMagnitude (0, 512) == 0);
            trial.choose (Trial::switching, 0);
            trial.listen (0);
            run (100);
            float worst = 0;
            for (size_t i = 400; i < out.size(); ++i) worst = juce::jmax (worst, std::abs (out[i] - r.gain (0) * r.sound (0)[2 * i]));
            std::printf ("     blind test: %.1f dB apart in loudness, playback off by %.6f\n", r.apart(), worst);
            check ("  the chosen version plays from the start", worst < 1e-5f);
            r.stop();
            run (4);
            const float still = buffer.getMagnitude (0, 512);
            p().setNonRealtime (true);
            run (20);
            const float exported = buffer.getMagnitude (0, 512);
            p().setNonRealtime (false);
            check ("  an export never contains the test", still == 0 && exported > 0);

            p().prepareToPlay (48000, 512);
            check ("  starting again keeps the passage", r.state() == Replay::ready);
            trial.turn (false);
            p().prepareToPlay (48000, 512);
            from = 0;
            const int late = p().getLatencySamples();
            run (3 * 6 * 48000 / 512 + late / 512 + 2);
            const auto live = out;
            trial.turn (true);
            trial.begin();
            double wrong = 0, whole = 1e-12;
            if (ready())
                for (size_t i = 0; i < 6 * 48000; ++i)
                {
                    const double x = live[i + (size_t) (2 * 6 * 48000 + late)], y = r.sound (0)[2 * i];
                    wrong += (x - y) * (x - y);
                    whole += x * x;
                }
            const double apart = 10 * std::log10 (wrong / whole + 1e-20);
            std::printf ("     blind test: the copy against the plugin itself %.1f dB\n", apart);
            check ("  with the plugin is what the plugin plays", apart < -30);

            for (int i = 0; i < 10; ++i) { trial.listen (2); run (2); trial.answer (trial.hidden()); }
            check ("  ten right answers are recognised", trial.step() == Trial::result && trial.score() == "10 of 10 right" && trial.verdict().startsWith ("You hear"));

            const auto with = r.sound (0);
            p().chooseSide (1);
            for (auto* q : p().getParameters()) if (q != p().getBypassParameter()) q->setValueNotifyingHost (q->getDefaultValue());
            p().chooseSide (0);
            trial.turn (false);
            trial.turn (true);
            trial.choose (Trial::compare, 1);
            trial.choose (Trial::question, 1);
            trial.begin();
            const bool sided = ready();
            float shift = 0;
            if (sided) for (size_t i = 0; i < with.size(); ++i) shift = juce::jmax (shift, std::abs (with[i] - r.sound (0)[i]));
            check ("  A and B are compared as they are set", sided && shift < 1e-6f && p().side() == 0);
            for (int i = 0; i < 10 && sided; ++i) { trial.listen (0); trial.listen (1); run (2); trial.answer (i == 4 ? trial.hidden() : 1 - trial.hidden()); }
            check ("  a clear favourite is recognised", trial.score() == "A: 9 of 10" || trial.score() == "B: 9 of 10");
            std::printf ("     blind test: %s, %s\n", trial.score().toRawUTF8(), trial.verdict().toRawUTF8());
            p().copySide();
        }
        trial.choose (Trial::compare, 0);
        trial.choose (Trial::question, 0);
        trial.turn (false);
        p().prepareToPlay (48000, 512);
        fresh();
        p().tree.getParameter (knob)->setValueNotifyingHost (start);
        p().tree.copyState();
        p().undo.clearUndoHistory();
    }

    void shapes()
    {
        const auto shell = [] (juce::AudioProcessor& q) { return std::unique_ptr<Shell> (dynamic_cast<Shell*> (dynamic_cast<Base&> (q).createEditor())); };
        const std::unique_ptr<juce::AudioProcessorEditor> plain (p().createFrame());
        const auto& usual = dynamic_cast<Frame&> (*plain);
        auto one = shell (p());
        check ("the window opens at its usual size", std::abs (one->getWidth() - usual.getWidth() * usual.scaling()) <= 1 && std::abs (one->getHeight() - usual.getHeight() * usual.scaling()) <= 1 && usual.scaling() >= 0.7);
        const auto ratio = [] (const Shell& s) { return s.getWidth() / (double) s.getHeight(); };
        const auto covers = [] (const Shell& s) { const auto b = s.getLocalArea (&s.inside(), s.inside().getLocalBounds().toFloat()); return std::abs (b.getX()) < 2 && std::abs (b.getY()) < 2 && std::abs (b.getRight() - (float) s.getWidth()) < 3 && std::abs (b.getBottom() - (float) s.getHeight()) < 3; };
        const int wide = one->getWidth(), tall = one->getHeight();
        const auto inner = one->inside().getLocalBounds();
        const double before = one->inside().scaling();
        const bool free = one->inside().isLoose();
        if (free)
        {
            one->setSize (wide + 100, tall + 40);
            check ("a layout of your own takes any shape", covers (*one) && one->inside().getWidth() > inner.getWidth() && std::abs (one->inside().scaling() - before) < 1e-6);
        }
        else
        {
            const auto shaped = [&] { return std::abs (ratio (*one) - wide / (double) tall) < 0.005 && covers (*one) && one->inside().getLocalBounds() == inner; };
            one->setSize (wide * 4 / 5, tall * 4 / 5);
            check ("a smaller window shows everything smaller", shaped() && std::abs (one->inside().scaling() / before - 0.8) < 0.005);
            one->setSize (wide, tall * 4 / 5);
            const auto held = one->getLocalArea (&one->inside(), one->inside().getLocalBounds().toFloat());
            check ("while its shape is wrong everything stays in view, centred", one->inside().getLocalBounds() == inner && std::abs (held.getHeight() - (float) (tall * 4 / 5)) < 3 && std::abs (held.getCentreX() - (float) wide / 2) < 3);
            one->settle();
            check ("then the window takes its shape again", shaped());
            one->inside().rescale (before);
            one->setSize (wide * 4 / 5, tall);
            one->settle();
            check ("pulling one edge moves the other", shaped() && std::abs (one->getWidth() - wide * 4 / 5) <= 1);
            one->setSize (wide * 4 / 5, tall);
            one->settle();
            check ("a host that insists on its size keeps it", one->getHeight() == tall && one->inside().getLocalBounds() == inner);
            one->setSize (wide * 4 / 5, tall * 4 / 5);
        }
        const auto kept = one->getBounds();
        one.reset();
        const std::unique_ptr<juce::AudioProcessor> other (createPluginFilter());
        auto again = shell (p()), fresher = shell (*other);
        const auto near = [&] (const Shell& s) { return std::abs (s.getWidth() - kept.getWidth()) <= 2 && std::abs (s.getHeight() - kept.getHeight()) <= 2; };
        check ("the window size is remembered, also for new instances", near (*again) && near (*fresher));
        for (int k = 0; k < 5; ++k) { again->setSize (again->getWidth(), again->getHeight() + 1); again->setSize (again->getWidth(), again->getHeight() - 1); again.reset(); again = shell (p()); }
        check ("opening again and again changes nothing", near (*again));
        const int logical = again->inside().getWidth();
        again->inside().rescale (1.5);
        check ("the size menu scales the window", std::abs (again->getWidth() - logical * 1.5) <= 1 && again->inside().getWidth() == logical && covers (*again));
        again->setScaleFactor (2);
        check ("scaling adds to the scale of the host", std::abs (juce::Component::getApproximateScaleFactorForComponent (&again->inside()) - 3) < 0.01);
        again->setScaleFactor (1);
        again->inside().rescale (1);
        if (! free) { again->inside().setCompact (true); const bool small = again->inside().compact(), fits = covers (*again); again->inside().setCompact (false); if (small) check ("the compact window keeps a shape of its own", fits && covers (*again)); }
        const auto first = [] (int across, int down, int w, int h) { return Frame::startScale ({ 0, 0, across, down }, w, h); };
        check ("a window that would fill a laptop screen opens smaller", first (1280, 752, 1240, 700) < 1 && first (1280, 752, 1360, 820) < 1 && first (1920, 1040, 1360, 820) == 1 && first (0, 0, 1240, 700) == 1);
    }

    void extras (const char* knob, const char* bandKnob = nullptr)
    {
        fresh();
        p().undo.clearUndoHistory();
        std::unique_ptr<juce::AudioProcessorEditor> window (p().createFrame());
        auto& frame = dynamic_cast<Frame&> (*window);
        auto& library = p().library;
        auto* q = p().tree.getParameter (knob);
        const auto near = [] (float a, float b) { return std::abs (a - b) < 0.001f; };
        const auto controller = [&] (int number, int v) { midi.addEvent (juce::MidiMessage::controllerEvent (1, number, v), 3); tone (1, 1000, -30); p().refreshLatency(); };

        q->setValueNotifyingHost (0.3f);
        { std::unique_ptr<juce::AudioProcessor> other (createPluginFilter()); check ("A and B start out the same", dynamic_cast<Base&> (*other).sidesMatch()); }
        p().chooseSide (1);
        q->setValueNotifyingHost (0.8f);
        const bool apart = ! p().sidesMatch();
        p().copySide();
        const bool joined = p().sidesMatch();
        p().chooseSide (0);
        check ("one side copies to the other", apart && joined && near (q->getValue(), 0.8f));

        if (p().canBlind()) blind (frame, knob);

        const auto text = library.copied();
        q->setValueNotifyingHost (0.1f);
        const bool pasted = library.canPaste (text) && library.paste (text) && near (q->getValue(), 0.8f);
        check ("settings copy and paste", pasted && ! library.canPaste ("hello") && ! library.paste ("<Other/>"));
        p().tree.copyState();
        p().undo.undo();
        check ("pasting can be undone", near (q->getValue(), 0.1f));

        {
            q->setValueNotifyingHost (0.6f);
            library.saveStart();
            std::unique_ptr<juce::AudioProcessor> other (createPluginFilter());
            auto& o = dynamic_cast<Base&> (*other);
            check ("a new instance opens with the saved default", near (o.tree.getParameter (knob)->getValue(), 0.6f) && ! o.undo.canUndo());
            library.clearStart();
            std::unique_ptr<juce::AudioProcessor> third (createPluginFilter());
            auto& t = dynamic_cast<Base&> (*third);
            check ("without one it opens with the first preset", near (t.tree.getParameter (knob)->getValue(), q->getDefaultValue()) && ! t.library.edited());
        }

        const auto file = library.folder().getChildFile ("Mine/Warm room." + library.ending());
        library.save (file);
        auto& browser = frame.browser;
        browser.open ({ 0, 0, 900, 460 }, true);
        const int all = browser.shown();
        browser.search ("warm mine");
        const bool one = browser.shown() == 1 && browser.entry (0).own();
        browser.choose (0);
        library.describe (browser.entry (0), { "Someone", "dusty, wide", "For slow songs" });
        browser.refresh();
        browser.search ("dusty");
        const bool tagged = browser.shown() == 1 && browser.entry (0).info.author == "Someone" && browser.entry (0).info.notes == "For slow songs";
        browser.star (0);
        browser.search ("");
        browser.group (1);
        const bool liked = browser.shown() == 1 && browser.entry (0).name == "Warm room";
        if (! one || ! tagged) std::printf ("     %d in all, one %d, tagged %d\n", all, one, tagged);
        check ("presets are found by folder, name and tag", all == (int) library.factory().size() + 1 && one && tagged);
        check ("favourites have their own list", liked);
        q->setValueNotifyingHost (0.9f);
        const bool changed = library.edited();
        browser.over.onClick();
        const bool asks = library.edited();
        browser.over.onClick();
        q->setValueNotifyingHost (0.2f);
        library.load (file);
        browser.refresh();
        if (! changed || ! asks) std::printf ("     changed %d asks %d value %.2f tags %s\n", changed, asks, q->getValue(), browser.entry (0).info.tags.toRawUTF8());
        check ("saving over asks first and keeps the notes", changed && asks && near (q->getValue(), 0.9f) && browser.entry (0).info.tags == "dusty, wide");
        {
            const auto old = browser.entry (0);
            const bool named = library.rename (old, "Cold room") && ! old.file.existsAsFile() && library.name() == "Cold room";
            browser.refresh();
            const bool still = browser.shown() == 1 && browser.entry (0).name == "Cold room" && library.favourite (browser.entry (0)) && library.current() >= 0;
            library.rename (browser.entry (0), "Warm room");
            browser.refresh();
            check ("a preset can be renamed and stays a favourite", named && still && browser.entry (0).name == "Warm room" && ! library.rename (library.entries()[0], "Other"));
            const int was = p().view ("tuning", 440);
            p().show ("tuning", 415);
            p().show ("page", 0);
            std::unique_ptr<juce::AudioProcessor> other (createPluginFilter());
            check ("display choices carry over to new instances", dynamic_cast<Base&> (*other).view ("tuning", 440) == 415);
            p().show ("tuning", was);
        }
        browser.group (0);
        browser.choose (0);
        browser.press (juce::KeyPress (juce::KeyPress::downKey));
        const bool stepped = library.current() == 1 && library.name() == library.factory()[1];
        browser.press (juce::KeyPress (juce::KeyPress::escapeKey));
        check ("the arrows step through presets and Escape closes", stepped && ! browser.isVisible());

        p().usePrograms (true);
        midi.addEvent (juce::MidiMessage::programChange (1, 1), 0);
        tone (1, 1000, -30);
        library.load (0);
        midi.addEvent (juce::MidiMessage::programChange (1, 1), 0);
        tone (1, 1000, -30);
        p().refreshLatency();
        const bool chosen = library.name() == library.factory()[1];
        p().usePrograms (false);
        library.load (0);
        midi.addEvent (juce::MidiMessage::programChange (1, 1), 0);
        tone (1, 1000, -30);
        p().refreshLatency();
        check ("program changes choose presets, only when asked to", chosen && library.name() == library.factory()[0]);

        fresh();
        p().tree.copyState();
        p().undo.clearUndoHistory();
        frame.learn (true);
        p().wait (knob);
        controller (21, 0);
        frame.learn (false);
        controller (21, 127);
        const bool top = near (q->getValue(), 1);
        controller (21, 0);
        p().tree.copyState();
        check ("a controller moves the knob it was linked to", top && near (q->getValue(), 0) && p().controller (knob) == 21);
        check ("controller moves stay out of undo", ! p().undo.canUndo());
        std::thread ([&] { q->setValueNotifyingHost (0.45f); }).join();
        p().refreshLatency();
        p().tree.copyState();
        check ("automation stays out of undo", ! p().undo.canUndo() && near (q->getValue(), 0.45f));
        {
            juce::MemoryBlock state;
            p().getStateInformation (state);
            std::unique_ptr<juce::AudioProcessor> other (createPluginFilter());
            auto& o = dynamic_cast<Base&> (*other);
            const bool blank = o.controller (knob) < 0;
            o.setStateInformation (state.getData(), (int) state.getSize());
            p().keepLinks();
            std::unique_ptr<juce::AudioProcessor> third (createPluginFilter());
            check ("links are kept in the session, and in new instances when asked", blank && o.controller (knob) == 21 && dynamic_cast<Base&> (*third).controller (knob) == 21);
        }
        {
            const auto all = p().linked();
            check ("the menu lists every link by name", all.size() == 1 && all[0].number == 21 && all[0].id == knob && all[0].name == q->getName (64));
            q->setValueNotifyingHost (0.5f);
            p().useMidi (false);
            controller (21, 127);
            const float off = q->getValue();
            p().useMidi (true);
            controller (21, 127);
            check ("MIDI control can be switched off", near (off, 0.5f) && near (q->getValue(), 1));
        }
        if (const auto lock = p().lock(); ! lock.ids.isEmpty())
        {
            auto* held = p().tree.getParameter (lock.ids[0]);
            const auto other = [&] (float v) { return v < 0.5f ? 1.0f : 0.0f; };
            library.load (0);
            const float mine = other (held->getValue());
            held->setValueNotifyingHost (mine);
            p().keepLocked (true);
            library.load (1);
            const bool kept = near (held->getValue(), mine);
            p().keepLocked (false);
            library.load (0);
            check ("a lock keeps its settings while presets change", kept && ! near (held->getValue(), mine));
        }
        library.load (1);
        const bool stays = p().controller (knob) == 21;
        p().unlink (knob);
        check ("presets leave the links alone, and a link can be removed", stays && p().controller (knob) < 0);
        if (bandKnob != nullptr)
        {
            const juce::String id (bandKnob);
            p().wait ("*" + id);
            controller (22, 64);
            auto* first = p().tree.getParameter ("b1_" + id);
            auto* second = p().tree.getParameter ("b2_" + id);
            const bool one = std::abs (first->getValue() - 64.0f / 127) < 0.02f;
            p().chosen = 1;
            controller (22, 127);
            check ("a link to a band knob follows the band you choose", one && near (second->getValue(), 1) && std::abs (first->getValue() - 64.0f / 127) < 0.02f && p().controller ("*" + id) == 22);
            p().wait ("b1_" + id);
            controller (23, 32);
            check ("  and a link to one band stays with it", near (second->getValue(), 1) && std::abs (first->getValue() - 32.0f / 127) < 0.02f && p().controller ("b1_" + id) == 23);
            p().chosen = 0;
        }
        p().unlinkAll();
        {
            frame.learn (true);
            const auto places = frame.spots();
            bool real = places.size() > 1;
            for (const auto& [name, area] : places) real = real && p().tree.getParameter (frame.oneBand (name)) != nullptr && ! area.isEmpty();
            std::printf ("     %d controls can be linked here\n", (int) places.size());
            check ("every place offered for a link belongs to a setting", real);
            frame.learn (false);
        }

        fresh();
        p().restartMeters();
        tone (30, 1000, -6);
        const float peak = juce::Decibels::gainToDecibels (p().highest.load());
        check ("the highest peak is kept until it is reset", std::isfinite (peak) && peak > -60);
        p().restartMeters();
        check ("and then starts again", p().highest < 0.0001f);

        window.reset();
        shapes();

        juce::ModifierKeys plain (juce::ModifierKeys::leftButtonModifier), shift (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier), command (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::commandModifier);
        Dial dial;
        dial.setBounds (0, 0, 80, 100);
        dial.setRange (0, 1);
        dial.setDoubleClickReturnValue (true, 0.25);
        const auto drag = [&] (juce::ModifierKeys keys) { dial.setValue (0.5); dial.mouseDown (at (dial, { 40, 60 }, plain)); dial.mouseDrag (at (dial, { 40, 38 }, keys)); dial.mouseUp (at (dial, { 40, 38 }, keys)); return dial.getValue() - 0.5; };
        const double quick = drag (plain), slow = drag (shift);
        dial.mouseDown (at (dial, { 40, 60 }, command));
        check ("Shift makes knobs ten times finer and Ctrl-click resets", quick > 0.05 && std::abs (quick / slow - 10) < 0.5 && std::abs (dial.getValue() - 0.25) < 1e-6);
    }

    static juce::MouseEvent at (juce::Component& c, juce::Point<float> spot, juce::ModifierKeys keys)
    {
        const auto now = juce::Time::getCurrentTime();
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), spot, keys, 0, 0, 0, 0, 0, &c, &c, now, spot, now, 1, true);
    }

    void drawing (juce::Component& stage)
    {
        juce::Image canvas (juce::Image::ARGB, stage.getWidth(), stage.getHeight(), true, juce::SoftwareImageType());
        const double began = juce::Time::getMillisecondCounterHiRes();
        for (int k = 0; k < 40; ++k) { juce::Graphics g (canvas); stage.paint (g); }
        const double cost = (juce::Time::getMillisecondCounterHiRes() - began) / 40;
        std::printf ("     display takes %.2f ms to draw\n", cost);
        check ("display draws within a 60 Hz frame", cost < 10 * patience());
    }

    void live (Frame& frame, Stage& stage, float scale)
    {
        frame.setTransform (juce::AffineTransform::scale (scale));
        frame.setVisible (true);
        frame.addToDesktop (juce::ComponentPeer::windowHasTitleBar);
        struct Pump : juce::Timer { std::function<void()> go; void timerCallback() override { go(); } } pump;
        const double began = juce::Time::getMillisecondCounterHiRes();
        double done = 0, since = 0;
        int from = -1;
        juce::Random dice (3);
        pump.go = [&]
        {
            const double now = (juce::Time::getMillisecondCounterHiRes() - began) / 1000;
            for (; done < now; done += 512.0 / 48000) play (1, [&] (int i, int) { return (dice.nextFloat() - 0.5f) * std::exp (-(float) (i % 24000) / 3000.0f); });
            if (from < 0 && done > 2) { from = stage.frames(); since = now; }
            if (done < 5) return;
            std::printf ("%.0f frames a second at scale %.1f, %.1f ms of work each, own thread %d\n", (stage.frames() - from) / (now - since), scale, stage.busy(), stage.ownThread());
            pump.stopTimer();
            juce::MessageManager::getInstance()->stopDispatchLoop();
        };
        pump.startTimer (4);
        juce::MessageManager::getInstance()->runDispatchLoop();
        frame.removeFromDesktop();
    }

    void picture (Frame& frame, int argc, char** argv)
    {
        if (argc < 3) return;
        const auto here = juce::File::getCurrentWorkingDirectory();
        juce::MemoryBlock song;
        here.getChildFile (argv[2]).loadFileAsData (song);
        const auto* from = static_cast<const float*> (song.getData());
        p().prepareToPlay (48000, 512);
        p().restartMeters();
        if (argc > 3) frame.turnTo (juce::String (argv[3]).getIntValue());
        for (size_t at = 0; at + 1024 <= song.getSize() / sizeof (float); at += 1024)
        {
            for (int i = 0; i < 512; ++i)
                for (int c = 0; c < 2; ++c) buffer.setSample (c, i, from[at + (size_t) (2 * i + c)]);
            p().processBlock (buffer, midi);
            frame.tick (512.0 / 48000);
        }
        if (const char* step = std::getenv ("BLIND"); step != nullptr && frame.blind() != nullptr)
        {
            const juce::String s (step);
            auto& t = *frame.blind();
            if (p().tree.getParameter ("output") != nullptr) p().put ("output", -3);
            t.turn (true);
            if (s != "setup")
            {
                t.begin();
                for (size_t at = 0, end = song.getSize() / sizeof (float) - 1024; t.step() == Trial::record; at = (at + 1024) % end / 1024 * 1024)
                {
                    for (int i = 0; i < 512; ++i)
                        for (int c = 0; c < 2; ++c) buffer.setSample (c, i, from[at + (size_t) (2 * i + c)]);
                    p().processBlock (buffer, midi);
                    if (s == "record" && p().replay.progress() > 0.4) break;
                    if (p().replay.state() == Replay::making) juce::Thread::sleep (10);
                    t.advance();
                }
                if (s == "test") { t.listen (2); for (int i = 0; i < 200; ++i) p().processBlock (buffer, midi); t.advance(); }
                if (s == "result") for (int i = 0; i < 10; ++i) { t.listen (2); t.answer (i == 3 ? 1 - t.hidden() : t.hidden()); }
            }
        }
        const auto image = frame.createComponentSnapshot (frame.getLocalBounds(), true, 1.5f);
        const auto file = here.getChildFile (argv[1]);
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (image, out);
    }

    int result() const { return good ? 0 : 1; }
    Aside aside;
    std::unique_ptr<juce::AudioProcessor> made;
    juce::AudioBuffer<float> buffer { 2, 512 };
    int clock = 0;

private:
    bool good = true, hasSide;
};

// Exporting at the highest rate, and bypass at equal loudness

using Report = std::function<void (const char*, bool)>;
using Setup = std::vector<std::pair<const char*, float>>;

struct Take
{
    explicit Take (const Setup& setup) : made (createPluginFilter())
    {
        for (const auto& [id, v] : setup) p().put (id, v);
    }
    Base& p() { return dynamic_cast<Base&> (*made); }
    void start() { p().prepareToPlay (48000, 512); }
    void run (int blocks)
    {
        juce::MidiBuffer midi;
        juce::AudioBuffer<double> buffer (2, 512);
        for (int k = 0; k < blocks; ++k)
        {
            for (int i = 0; i < 512; ++i, ++clock)
                for (int c = 0; c < 2; ++c) buffer.setSample (c, i, (dice.nextDouble() - 0.5) * (clock % 9000 < 3000 ? 1.6 : 0.1));
            p().processBlock (buffer, midi);
            for (int i = 0; i < 512; ++i) out.push_back (buffer.getSample (0, i));
        }
        p().refreshLatency();
    }
    int late() { return p().getLatencySamples(); }
    std::unique_ptr<juce::AudioProcessor> made;
    juce::Random dice { 9 };
    std::vector<double> out;
    int clock = 0;
};

inline void exporting (const Report& check, const std::vector<Setup>& setups)
{
    const auto apart = [] (const Take& a, const Take& b, int shift)
    {
        double worst = 0;
        for (size_t i = 0; i + (size_t) shift < a.out.size(); ++i) worst = std::max (worst, std::abs (b.out[i + (size_t) shift] - a.out[i]));
        return worst;
    };
    bool holds = true, best = true, same = true, inside = true, flips = true, heard = false;
    for (const auto& setup : setups)
    {
        const int rates = dynamic_cast<juce::AudioParameterChoice*> (Take (setup).p().tree.getParameter ("over"))->choices.size();
        for (int rate = 0; rate < rates; ++rate)
        {
            const auto take = [&] (int over, bool finely, bool offline)
            {
                auto t = std::make_unique<Take> (setup);
                t->p().put ("over", (float) over);
                t->p().exportFinely (finely);
                t->p().setNonRealtime (offline);
                t->start();
                t->run (60);
                return t;
            };
            const auto plain = take (rate, false, false), usual = take (rate, false, true), live = take (rate, true, false), file = take (rate, true, true), top = take (rates - 1, false, false);
            const int late = live->late();
            holds = holds && late == file->late() && late == std::max (plain->late(), top->late());
            same = same && apart (*plain, *live, late - plain->late()) == 0 && apart (*plain, *usual, 0) == 0;
            best = best && apart (*top, *file, late - top->late()) == 0;
            heard = heard || apart (*plain, *top, 0) > 1e-3;
            Take turned (setup);
            turned.p().put ("over", (float) rate);
            turned.p().exportFinely (true);
            turned.start();
            turned.run (20);
            turned.out.clear();
            turned.clock = 0;
            turned.dice.setSeed (9);
            turned.p().setNonRealtime (true);
            turned.run (60);
            double off = 0, early = 0;
            for (size_t i = 0; i < turned.out.size(); ++i) (i < 2048 + (size_t) late ? early : off) = std::max (i < 2048 + (size_t) late ? early : off, std::abs (turned.out[i] - file->out[i]));
            flips = flips && turned.late() == late && (early < 0.05 || rate == rates - 1);
            if (early >= 0.05 && rate < rates - 1) std::printf ("     %s %.0f, rate %d, late %d: switched while running, %.4f off at the start, %.4f later\n", setup.empty() ? "default" : setup[0].first, setup.empty() ? 0.0f : setup[0].second, rate, late, early, off);
            live->p().put ("bypass", 1);
            live->run (20);
            inside = inside && live->late() == late;
        }
    }
    check ("the highest rate when exporting: the delay stays the same", holds && inside);
    check ("  the export equals the highest rate, sample for sample", best && heard);
    check ("  live playback only gets the delay, and nothing changes when it is off", same);
    check ("  a host that switches without a new start loses nothing at the front", flips);
    Take kept ({}), other ({});
    kept.p().exportFinely (true);
    juce::MemoryBlock state;
    kept.p().getStateInformation (state);
    other.p().setStateInformation (state.getData(), (int) state.getSize());
    check ("  the session remembers it", other.p().exportsFinely());
    Take shown ({});
    std::unique_ptr<juce::AudioProcessorEditor> window (shown.p().createFrame());
    bool offered = false;
    for (auto* c : window->getChildren())
        if (auto* box = dynamic_cast<Choice*> (c); box != nullptr && box->more != nullptr)
        {
            juce::PopupMenu m;
            box->more (m);
            for (juce::PopupMenu::MenuItemIterator i (m); i.next();)
                if (i.getItem().action != nullptr) { i.getItem().action(); offered = i.getItem().text == "Highest when exporting" && ! i.getItem().isTicked && shown.p().exportsFinely(); }
        }
    check ("  the Oversampling menu offers it", offered);
}

inline void evenly (const Report& check, const Setup& setup)
{
    Take t (setup);
    t.start();
    juce::AudioBuffer<float> buffer (2, 512);
    juce::MidiBuffer midi;
    int clock = 0;
    const auto tone = [&] (int blocks, double level)
    {
        for (int k = 0; k < blocks; ++k)
        {
            for (int i = 0; i < 512; ++i, ++clock)
                for (int c = 0; c < 2; ++c) buffer.setSample (c, i, (float) (std::pow (10, level / 20) * std::sin (2 * juce::MathConstants<double>::pi * 1000 * (clock % 48000) / 48000)));
            t.p().processBlock (buffer, midi);
        }
        return juce::Decibels::gainToDecibels (buffer.getMagnitude (0, 0, 512));
    };
    const auto turned = [&] (float output, double level, bool even)
    {
        t.p().put ("bypass", 0);
        t.p().put ("output", output);
        t.p().bypassEvenly (even);
        const float on = tone (400, level);
        t.p().put ("bypass", 1);
        return std::array<float, 2> { on, tone (400, level) };
    };
    const auto plain = turned (-6, -20, false), down = turned (-6, -20, true), up = turned (6, -20, true), loud = turned (12, -2, true);
    std::printf ("     bypass at equal loudness: %.2f to %.2f, %.2f to %.2f, peak near full scale %.2f dB\n", down[0], down[1], up[0], up[1], loud[1]);
    check ("bypass at equal loudness matches, normal bypass does not", std::abs (plain[1] + 20) < 0.01f && std::abs (down[0] - down[1]) < 0.1f && std::abs (up[0] - up[1]) < 0.1f && std::abs (down[1] + 20) > 1);
    check ("bypass at equal loudness never clips", loud[1] <= 0.01f);
}

inline juce::MouseEvent press (juce::Component& c, juce::Point<float> at, juce::ModifierKeys keys = juce::ModifierKeys::leftButtonModifier)
{
    const auto now = juce::Time::getCurrentTime();
    return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, keys, 0, 0, 0, 0, 0, &c, &c, now, at, now, 1, true);
}

template <typename Stage> void pull (Stage& s, juce::Point<float> from, juce::Point<float> to) { s.mouseDown (press (s, from)); s.mouseDrag (press (s, to)); s.mouseUp (press (s, to)); }
