#include "Pace.h"
#include "Bench.h"
#include "Editor.h"
#include "Surround.h"
#include <juce_audio_formats/juce_audio_formats.h>

using namespace openwork::rider;
using Set = juce::AudioChannelSet;

struct Song : juce::AudioPlayHead
{
    juce::int64 at = 0;
    bool running = true, placed = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setIsPlaying (running);
        if (placed) p.setTimeInSamples (at);
        return p;
    }
};

static double music (double t, int c)
{
    const double loud = t > 40 && t < 50 ? 0.3 : 0.03, hit = t > 62 ? 0.8 * std::exp (-(t - 62) / 1.5) : 0;
    return loud * (1 + 0.2 * std::sin (t * 1.7)) * std::sin (juce::MathConstants<double>::twoPi * 440 * t + c) + hit * std::sin (juce::MathConstants<double>::twoPi * 200 * t);
}

int main (int argc, char** argv)
{
    const juce::ScopedJuceInitialiser_GUI gui;
    Bench b (false);
    auto& p = dynamic_cast<RiderProcessor&> (b.p());
    std::unique_ptr<juce::AudioProcessorEditor> window (p.createFrame());
    auto& e = dynamic_cast<RiderEditor&> (*window);
    const auto rest = [&] { for (int i = 0; i < 2000 && p.reading(); ++i) juce::Thread::sleep (5); p.settle(); e.tick(); };
    const auto name = [] (const juce::String& n) { return juce::File::getCurrentWorkingDirectory().getChildFile (n); };
    const auto shot = [&] (const juce::File& f)
    {
        for (int i = 0; i < 4; ++i) e.tick();
        f.deleteFile();
        juce::FileOutputStream out (f);
        juce::PNGImageFormat().writeImageToStream (e.createComponentSnapshot (e.getLocalBounds(), true, 1.0f), out);
    };
    if (argc > 2)
    {
        if (const char* s = std::getenv ("SIZE")) e.setSize (juce::String (s).getIntValue(), juce::String (s).fromFirstOccurrenceOf ("x", false, false).getIntValue());
        for (int i = 3; i < argc; ++i)
            if (const auto pair = juce::String (argv[i]); pair.contains ("=")) p.put (pair.upToFirstOccurrenceOf ("=", false, false), pair.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
        if (juce::String (argv[2]) != "-")
        {
            p.open (name (argv[2]));
            rest();
            if (std::getenv ("PLAY") != nullptr)
            {
                juce::AudioFormatManager formats;
                formats.registerBasicFormats();
                const std::unique_ptr<juce::AudioFormatReader> in (formats.createReaderFor (name (argv[2])));
                p.setRateAndBufferSizeDetails (in->sampleRate, 512);
                p.prepareToPlay (in->sampleRate, 512);
                juce::MidiBuffer none;
                for (juce::int64 at = 0; at < juce::jmin<juce::int64> (in->lengthInSamples, (juce::int64) (in->sampleRate * 300)); at += 512) { b.buffer.clear(); in->read (&b.buffer, 0, 512, at, true, true); p.processBlock (b.buffer, none); }
            }
        }
        if (std::getenv ("EDIT") != nullptr) p.mark ({ { { 17000, 3 } }, {} });
        rest();
        shot (name (argv[1]));
        return 0;
    }

    b.common (e, "ceiling");

    // A piece that starts at 1:40 in the song

    Song song;
    p.setPlayHead (&song);
    const double rate = 48000, begins = 100;
    const auto play = [&] (double from, double to, double gain, auto&& each)
    {
        for (auto i = (juce::int64) (from * rate); i < (juce::int64) (to * rate); i += 512)
        {
            song.at = i + (juce::int64) (begins * rate);
            for (int k = 0; k < 512; ++k) for (int c = 0; c < 2; ++c) b.buffer.setSample (c, k, (float) (gain * music ((double) (i + k) / rate, c)));
            p.processBlock (b.buffer, b.midi);
            each (i);
            if (i / 512 % 60 == 0) p.settle();
        }
    };
    const auto nothing = [] (juce::int64) {};
    const auto measured = [&] (double from, double to)
    {
        Recorder r;
        r.prepare (rate, { 1, 1 });
        Record heard;
        std::vector<double> x[2] { std::vector<double> (512), std::vector<double> (512) };
        play (from, to, 1, [&] (juce::int64 i)
        {
            for (size_t c = 0; c < 2; ++c) for (int k = 0; k < 512; ++k) x[c][(size_t) k] = b.buffer.getSample ((int) c, k);
            const double* q[] { x[0].data(), x[1].data() };
            r.process (q, 2, 512, i, [&] (const Level& l) { heard.add (l); });
        });
        return measure (heard);
    };
    const auto close = [] (double a, double c, double by) { return std::abs (a - c) <= by; };

    play (0, 1, 1, nothing);
    e.tick();
    b.check ("before anything was heard nothing changes", p.volume() == 0 && close (b.buffer.getSample (0, 100), music ((93 * 512 + 100) / rate, 0), 1e-5) && e.board.verdict().startsWith ("Nothing"));
    p.listen (true);
    play (0, 80, 1, nothing);
    e.tick();
    b.check ("listening changes nothing yet", p.listening() && close (p.volume(), 0, 1e-6) && e.board.verdict().startsWith ("Listening"));
    song.running = false;
    p.processBlock (b.buffer, b.midi);
    for (int i = 0; i < 200 && p.view()->seconds < 79.98; ++i) juce::Thread::sleep (10);
    song.running = true;
    b.check ("it stops listening when playback stops, and works it out", ! p.listening() && p.view()->fit.any && close (p.view()->from, begins, 0.02) && close (p.view()->seconds, 80, 0.05));

    const float goals[] { -23, -14, -11, -4 };
    bool reached = true;
    for (int mode = 0; mode < 2; ++mode)
        for (int a = 0; a < aims; ++a)
        {
            p.put ("mode", (float) mode);
            p.put ("aim", (float) a);
            p.put (RiderProcessor::targetId (a), goals[a]);
            p.settle();
            const auto f = p.view()->fit;
            const auto m = measured (0, 80);
            const double promised = f.after[(size_t) a];
            const bool ok = close (m[(size_t) a], promised, 0.03) && m[truePeak] < -0.95 && (mode == 0 || close (promised, goals[a], 0.03));
            std::printf ("     %s, %s: promised %.2f, came out %.2f, true peak %.2f\n", mode == 0 ? "one volume" : "ride", RiderProcessor::aimName (a), promised, m[(size_t) a], m[truePeak]);
            reached = reached && ok;
        }
    b.check ("what comes out is what was promised, in both modes and for all four", reached);
    b.check ("no delay", p.getLatencySamples() == 0);

    // Typing

    {
        e.tick();
        const auto type = [&] (const juce::String& id, const juce::String& text) { p.tree.getParameter (id)->setValueNotifyingHost (p.tree.getParameter (id)->getValueForText (text)); return p.value (id); };
        b.check ("an exact value can be typed", close (type ("wholegoal", "-23.45"), -23.45, 1e-4) && p.tree.getParameter ("wholegoal")->getCurrentValueAsText() == "-23.45 LUFS" && close (type ("wholegoal", "-18"), -18, 1e-4) && p.tree.getParameter ("wholegoal")->getCurrentValueAsText() == "-18.0 LUFS" && close (type ("wholegoal", "-16,5 LUFS"), -16.5, 1e-4) && close (type ("ceiling", "-1.25 dBTP"), -1.25, 1e-4));
        auto* dial = dynamic_cast<juce::Slider*> (&e.dial ("wholegoal"));
        bool typedIn = false;
        if (dial != nullptr)
            for (auto* c : dial->getChildren())
                if (auto* l = dynamic_cast<juce::Label*> (c))
                {
                    l->setText ("-19.37", juce::sendNotificationSync);
                    typedIn = l->isEditable() && close (p.value ("wholegoal"), -19.37, 1e-4) && l->getText() == "-19.37 LUFS";
                }
        b.check ("also into the number under the knob", typedIn);
        bool named = true;
        for (int a = 0; a < aims; ++a)
        {
            p.put ("aim", (float) a);
            e.tick();
            for (int k = 0; k < aims; ++k) named = named && e.dial (RiderProcessor::targetId (k)).isVisible() == (k == a);
        }
        b.check ("the target knob is the one for the chosen reading", named && p.tree.getParameter ("ceiling")->getCurrentValueAsText().endsWith ("dBTP"));
        p.put ("ceiling", -1);
        p.put ("aim", 0);
    }

    // The ride

    {
        p.put ("mode", 1);
        p.put ("wholegoal", -12);
        p.settle();
        e.tick();
        const auto plain = p.view()->fit;
        std::printf ("     %zu peaks. %s\n", plain.above.size(), e.board.verdict().toRawUTF8());
        b.check ("the hit is on the list", plain.above.size() == 1 && close (plain.above[0].slot / 100.0, begins + 62, 0.3));
        if (plain.above.empty()) return 1;
        const auto played = measured (0, 80);
        std::printf ("     quick dips at %d steps, came out %.2f LUFS, %.2f dBTP\n", (int) std::count_if (plain.quick.begin(), plain.quick.end(), [] (float q) { return q > 0.05f; }), played[integrated], played[truePeak]);
        b.check ("a quick dip lands at its place while playing", ! plain.quick.empty() && close (played[integrated], -12, 0.03) && close (played[truePeak], -1, 0.03));
        const auto press = [&] (juce::Component& c, juce::Point<float> to, juce::Point<float> from, int clicks = 1) { const auto now = juce::Time::getCurrentTime(); return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), to, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, &c, &c, now, from, now, clicks, to != from); };
        const auto middle = e.hits.chip (0).getCentre().toFloat();
        e.hits.mouseDown (press (e.hits, middle, middle));
        p.settle();
        e.tick();
        const bool left = p.view()->fit.above[0].done == 0 && ! e.board.reached();
        p.undo.undo();
        p.settle();
        b.check ("a click leaves a peak alone, and can be undone", left && p.view()->fit.above[0].done > 0);
        const auto at = e.map.spot (begins + 20);
        const double was = openwork::rider::at (p.view()->fit.curve, 200) - p.view()->fit.gain;
        e.map.mouseDown (press (e.map, at, at));
        e.map.mouseDrag (press (e.map, at.translated (0, 20), at));
        e.map.mouseUp (press (e.map, at.translated (0, 20), at));
        p.settle();
        const double now = openwork::rider::at (p.view()->fit.curve, 200) - p.view()->fit.gain;
        const auto made = p.marks();
        std::printf ("     dragged by %.2f dB\n", now - was);
        b.check ("dragging changes the plan there", made.edits.size() == 1 && close (made.edits[0].slot / 100.0, begins + 20, 0.3) && now < was - 1 && close (now - was, made.edits[0].by, 0.05));
        juce::MemoryBlock kept;
        p.getStateInformation (kept);
        std::unique_ptr<juce::AudioProcessor> made2 (createPluginFilter());
        auto& q = dynamic_cast<RiderProcessor&> (*made2);
        q.setStateInformation (kept.getData(), (int) kept.getSize());
        double off = 0;
        for (int i = 0; i < 800; ++i) off = juce::jmax (off, std::abs (openwork::rider::at (q.view()->fit.curve, i) - openwork::rider::at (p.view()->fit.curve, i)));
        std::printf ("     saved in %d KB, off by %.3f dB\n", (int) kept.getSize() / 1024, off);
        b.check ("a project brings back what was heard and the plan", off < 0.02 && q.marks() == made && close (q.view()->from, begins, 0.02));
        const auto spot = e.map.spot (begins + 20);
        e.map.mouseDoubleClick (press (e.map, spot, spot, 2));
        b.check ("a double-click takes the change out", p.marks().edits.empty());
        p.settle();
        double jump = 0;
        float last = 0;
        play (30, 31, 0, nothing);
        for (double s : { 30.0, 45.0, 10.0, 62.0 })
        {
            song.at = (juce::int64) ((begins + s) * rate);
            for (int i = 0; i < 512; ++i) for (int c = 0; c < 2; ++c) b.buffer.setSample (c, i, 0.1f);
            p.processBlock (b.buffer, b.midi);
            for (int i = 0; i < 512; ++i) { const float x = b.buffer.getSample (0, i); if (last > 0) jump = juce::jmax (jump, (double) std::abs (x - last) / last); last = x; }
        }
        std::printf ("     biggest step %.4f\n", jump);
        b.check ("jumping in the song does not click", jump < 0.01);
        p.setNonRealtime (true);
        p.prepareToPlay (rate, 512);
        p.put ("wholegoal", -20);
        const auto m = measured (0, 80);
        p.setNonRealtime (false);
        b.check ("an export follows the last settings from its first sample", close (m[integrated], -20, 0.03));
        song.placed = false;
        play (0, 2, 1, nothing);
        e.tick();
        b.check ("without a song position it says so and uses one volume", close (p.volume(), p.view()->fit.gain, 0.01) && e.board.verdict().startsWith ("This host"));
        song.placed = true;
        play (0, 12, 0.4, nothing);
        juce::Thread::sleep (120);
        const bool noticed = p.strange();
        play (0, 12, 1, nothing);
        juce::Thread::sleep (120);
        b.check ("it notices when the sound no longer fits, and when it fits again", noticed && ! p.strange());
    }

    // Live

    {
        p.put ("mode", 2);
        p.put ("wholegoal", -20);
        p.prepareToPlay (rate, 512);
        p.restartMeters();
        const auto tone = [&] (double level, int seconds) { return b.play (seconds * 94, [&] (int i, int) { return std::pow (10, level / 20) * std::sin (juce::MathConstants<double>::twoPi * 1000 * (i % 48000) / 48000); }); };
        song.running = false;
        tone (-26, 90);
        const double up = p.volume();
        tone (-10, 100);
        const double down = p.volume();
        tone (-90, 30);
        e.tick();
        std::printf ("     %.2f, %.2f, %.2f dB. %s\n", up, down, p.volume(), e.board.verdict().toRawUTF8());
        b.check ("live levelling follows, also while the song stands still", close (up, 6, 0.05) && close (down, -10, 0.05) && close (p.volume(), down, 0.01) && p.lived() > 2000);
        b.check ("and reads the peaks", close (p.liveBefore()[truePeak], -10, 0.05));
        song.running = true;
    }

    // Files

    {
        p.put ("mode", 0);
        const auto file = juce::File::createTempFile (".wav"), broken = juce::File::createTempFile (".wav");
        broken.replaceWithText ("not music");
        {
            juce::AudioBuffer<float> all (2, 80 * 48000);
            for (int i = 0; i < all.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) all.setSample (c, i, (float) music (i / rate, c));
            std::unique_ptr<juce::OutputStream> to = file.createOutputStream();
            juce::WavAudioFormat wav;
            const auto writer = wav.createWriterFor (to, juce::AudioFormatWriterOptions{}.withSampleRate (48000).withNumChannels (2).withBitsPerSample (32));
            writer->writeFromAudioSampleBuffer (all, 0, all.getNumSamples());
        }
        const auto before = p.view()->fit.before;
        e.filesDropped ({ file.getFullPathName() }, 0, 0);
        rest();
        double off = 0;
        for (size_t i = 0; i < aims; ++i) off = juce::jmax (off, std::abs (p.view()->fit.before[i] - before[i]));
        std::printf ("     off by %.3f\n", off);
        b.check ("a file gives the same readings as listening", off < 0.02 && p.view()->from == 0 && p.source() == file.getFileName() && e.story().contains (file.getFileName()));
        song.at = 7 * 48000;
        p.processBlock (b.buffer, b.midi);
        p.startHere();
        p.settle();
        b.check ("a file can be placed at the song position", close (p.view()->from, 7, 0.011));
        p.open (broken);
        rest();
        b.check ("a broken file changes nothing", p.view()->seconds > 79 && e.board.verdict().startsWith ("Could not"));
        p.forget();
        play (0, 1, 1, nothing);
        b.check ("Forget goes back to the start", p.view()->seconds == 0 && close (p.volume(), 0, 1e-3));
        file.deleteFile();
        broken.deleteFile();
    }

    // Listening again, and renders faster than real time

    {
        p.put ("mode", 0);
        p.put ("aim", 0);
        p.put ("wholegoal", -23);
        p.forget();
        const auto halt = [&]
        {
            song.running = false;
            p.processBlock (b.buffer, b.midi);
            song.running = true;
            for (int i = 0; i < 300 && p.listening(); ++i) juce::Thread::sleep (10);
            juce::Thread::sleep (150);
            p.settle();
            e.tick();
        };
        p.listen (true);
        play (0, 80, 1, nothing);
        halt();
        const auto whole = p.view()->fit.before;
        b.check ("a first listen leaves nothing older", p.older() < 0 && ! e.drop.isVisible());
        p.listen (true);
        play (60, 80, 0.5, nothing);
        halt();
        b.check ("listening again to the end replaces the end", p.older() < 0 && close (p.view()->seconds, 80, 0.05) && p.view()->fit.before[truePeak] < whole[truePeak] - 3);
        p.listen (true);
        play (55, 70, 1, nothing);
        halt();
        b.check ("when the end is older, it says from where", close (p.older(), begins + 70, 0.05) && e.drop.isVisible() && e.board.verdict().contains ("2:50") && close (p.view()->seconds, 80, 0.05));
        if (const char* f = std::getenv ("OLDER")) shot (name (f));
        e.drop.onClick();
        e.tick();
        b.check ("and removes it", p.older() < 0 && close (p.view()->seconds, 70, 0.05) && ! e.drop.isVisible());

        const auto render = [&] (double seconds, bool offline)
        {
            p.forget();
            p.listen (true);
            p.setNonRealtime (offline);
            p.prepareToPlay (rate, 512);
            for (auto i = (juce::int64) 0; i < (juce::int64) (seconds * rate); i += 512)
            {
                song.at = i + (juce::int64) (begins * rate);
                for (int k = 0; k < 512; ++k) for (int c = 0; c < 2; ++c) b.buffer.setSample (c, k, (float) music ((double) (i + k) / rate, c));
                p.processBlock (b.buffer, b.midi);
            }
        };
        const auto wait = [&] (int most) { const auto start = juce::Time::getMillisecondCounter(); while (p.listening() && (int) (juce::Time::getMillisecondCounter() - start) < most) juce::Thread::sleep (10); juce::Thread::sleep (150); p.settle(); return ! p.listening(); };
        const auto same = [&] { double off = 0; for (size_t i = 0; i < aims; ++i) off = juce::jmax (off, std::abs (p.view()->fit.before[i] - whole[i])); return off < 0.02 && close (p.view()->seconds, 80, 0.05); };
        render (80, true);
        p.setNonRealtime (false);
        b.check ("a fast render is heard whole, and its end is noticed", wait (1000) && same());
        render (80, false);
        b.check ("also from a host that does not say it renders and just stops", wait (8000) && same());
        p.forget();
        const auto start = juce::Time::getMillisecondCounterHiRes();
        render (1200, true);
        p.setNonRealtime (false);
        const double took = (juce::Time::getMillisecondCounterHiRes() - start) / 1000;
        const auto bare = juce::Time::getMillisecondCounterHiRes();
        render (1200, true);
        p.listen (false);
        p.setNonRealtime (false);
        std::printf ("     20 minutes render in %.1f and %.1f s\n", took, (juce::Time::getMillisecondCounterHiRes() - bare) / 1000);
        b.check ("20 minutes are heard in seconds", took < 30 * patience());
        p.forget();
    }

    // Layouts and presets

    {
        bool fits = true;
        for (const auto& set : { Set::mono(), Set::create5point1(), Set::create7point1point4(), Set::create9point1point6() })
        {
            Surround s (set);
            auto& q = dynamic_cast<RiderProcessor&> (s.p());
            q.listen (true);
            const std::vector<double> levels ((size_t) set.size(), -30);
            s.tones (700, levels);
            q.listen (false);
            s.tones (30, levels);
            const auto out = s.tones (20, levels);
            for (double v : out) fits = fits && close (v, -30 + q.view()->fit.gain, 0.05);
            fits = fits && s.fits && q.view()->fit.any && close (q.view()->fit.after[integrated], -23, 0.05);
        }
        b.check ("every speaker gets the same volume, from mono to 9.1.6", fits);
        bool loaded = true;
        const auto names = e.library.factory();
        for (int i = 0; i < names.size(); ++i) { e.library.load (i); e.tick(); loaded = loaded && e.library.name() == names[i] && ! e.library.edited(); }
        b.check ("presets load", loaded);
        e.library.load (0);
        b.check ("numbers are short", tidy (p));
    }
    if (argc > 1) shot (name (argv[1]));
    b.shapes();
    return b.result();
}
