#pragma once
#include "Frame.h"
#include "Tidy.h"
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <functional>
#include <memory>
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
    explicit Bench (bool keyed) : hasSide (keyed) { made.reset (createPluginFilter()); p().setRateAndBufferSizeDetails (48000, 512); p().prepareToPlay (48000, 512); }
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

    void common (Frame& frame)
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
        auto* output = p().tree.getParameter ("output");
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

    void drawing (juce::Component& stage)
    {
        juce::Image canvas (juce::Image::ARGB, stage.getWidth(), stage.getHeight(), true);
        const double began = juce::Time::getMillisecondCounterHiRes();
        for (int k = 0; k < 40; ++k) { juce::Graphics g (canvas); stage.paint (g); }
        const double cost = (juce::Time::getMillisecondCounterHiRes() - began) / 40;
        std::printf ("     display takes %.2f ms to draw\n", cost);
        check ("display draws within a 60 Hz frame", cost < 10);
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
        const auto image = frame.createComponentSnapshot (frame.getLocalBounds(), true, 1.5f);
        const auto file = here.getChildFile (argv[1]);
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (image, out);
    }

    int result() const { return good ? 0 : 1; }
    std::unique_ptr<juce::AudioProcessor> made;
    juce::AudioBuffer<float> buffer { 2, 512 };
    juce::MidiBuffer midi;
    int clock = 0;

private:
    bool good = true, hasSide;
};

inline juce::MouseEvent press (juce::Component& c, juce::Point<float> at, juce::ModifierKeys keys = juce::ModifierKeys::leftButtonModifier)
{
    const auto now = juce::Time::getCurrentTime();
    return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, keys, 0, 0, 0, 0, 0, &c, &c, now, at, now, 1, true);
}

template <typename Stage> void pull (Stage& s, juce::Point<float> from, juce::Point<float> to) { s.mouseDown (press (s, from)); s.mouseDrag (press (s, to)); s.mouseUp (press (s, to)); }
