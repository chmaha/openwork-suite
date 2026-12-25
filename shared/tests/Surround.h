#pragma once
#include "Bench.h"
#include <chrono>

// Runs a plugin in a layout with one level for each speaker and returns the levels coming out

struct Surround
{
    explicit Surround (juce::AudioChannelSet s) : set (s)
    {
        made.reset (createPluginFilter());
        juce::AudioProcessor::BusesLayout l = made->getBusesLayout();
        l.inputBuses.getReference (0) = l.outputBuses.getReference (0) = set;
        fits = made->setBusesLayout (l);
        for (auto* q : p().getParameters()) q->setValueNotifyingHost (q->getDefaultValue());
        made->setRateAndBufferSizeDetails (48000, 512);
        made->prepareToPlay (48000, 512);
    }
    Base& p() { return dynamic_cast<Base&> (*made); }
    int at (const char* name) { return p().speakers().labels.indexOf (name); }
    std::vector<double> play (int blocks, const std::function<double (int channel, juce::int64 clock)>& wave)
    {
        std::vector<double> sum ((size_t) set.size(), 0);
        juce::AudioBuffer<float> b (made->getTotalNumInputChannels(), 512);
        juce::MidiBuffer none;
        for (int k = 0; k < blocks; ++k)
        {
            b.clear();
            for (int i = 0; i < 512; ++i, ++clock)
                for (int c = 0; c < set.size(); ++c) b.setSample (c, i, (float) wave (c, clock));
            made->processBlock (b, none);
            if (k < blocks - 8) continue;
            for (int c = 0; c < set.size(); ++c)
                for (int i = 0; i < 512; ++i) sum[(size_t) c] += b.getSample (c, i) * (double) b.getSample (c, i) / (8 * 512);
        }
        for (auto& x : sum) x = 10 * std::log10 (2 * x + 1e-20);
        return sum;
    }
    std::vector<double> tones (int blocks, const std::vector<double>& levels) { return play (blocks, [&] (int c, juce::int64 t) { return std::pow (10, levels[(size_t) c] / 20) * std::sin (2 * juce::MathConstants<double>::pi * 1000 * (double) (t % 48000) / 48000); }); }

    void window (Bench& bench, const std::vector<double>& levels)
    {
        const std::unique_ptr<juce::AudioProcessorEditor> shown (p().createEditor());
        auto& frame = dynamic_cast<Frame&> (*shown);
        frame.tick();
        auto* a = frame.speakers();
        bench.check ("the speaker panel is offered in surround", a != nullptr && a->door.isVisible() && ! a->isVisible());
        if (a == nullptr) return;
        a->turn (true);
        tones (60, levels);
        for (int i = 0; i < 4; ++i) frame.tick();
        bool apart = true;
        const auto& pairs = p().speakers().pairs;
        std::vector<juce::Rectangle<float>> boxes;
        for (int i = 0; i < (int) pairs.size(); ++i) for (bool second : { false, true }) if (! second || ! pairs[(size_t) i].single()) boxes.push_back (a->box (i, second));
        for (size_t i = 0; i < boxes.size(); ++i)
        {
            apart = apart && a->getLocalBounds().toFloat().contains (boxes[i]);
            for (size_t k = i + 1; k < boxes.size(); ++k) apart = apart && ! boxes[i].intersects (boxes[k]);
        }
        bench.check ("  no two speakers cover each other", apart && (int) boxes.size() == set.size());
        const auto shoot = [&] (const char* ending)
        {
            const char* to = std::getenv ("SURROUND_PICTURE");
            if (to == nullptr) return;
            const auto file = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (to) + ending);
            file.deleteFile();
            juce::FileOutputStream out (file);
            juce::PNGImageFormat().writeImageToStream (frame.createComponentSnapshot (frame.getLocalBounds()), out);
        };
        shoot ("");
        frame.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
        bench.check ("  Escape closes it", ! a->isVisible());
        tones (20, levels);
        for (int i = 0; i < 4; ++i) frame.tick();
        shoot ("-bars.png");
    }

    juce::AudioChannelSet set;
    std::unique_ptr<juce::AudioProcessor> made;
    bool fits = false;
    juce::int64 clock = 0;
};

// What every plugin that turns loud sound down has to do in surround

template <typename Start> void surroundings (Bench& b, Start&& start)
{
    using Set = juce::AudioChannelSet;
    const bool guards = Surround (Set::create5point1()).p().guardsLfe();
    const auto run = [&] (float link, float centre, float lfe, float tops = 1, float follows = 0, const char* loud = "L")
    {
        Surround s (Set::create7point1point4());
        start (s);
        s.p().put ("speakerlink", link);
        if (s.p().tree.getParameter ("speakercalm") != nullptr) s.p().put ("speakercalm", link);
        s.p().put ("centrejoins", centre);
        s.p().put ("lfe", lfe);
        s.p().put ("topsjoin", tops);
        s.p().put ("centrefollows", follows);
        std::vector<double> in (12, -60);
        in[(size_t) s.at (loud)] = in[(size_t) s.at ("LFE")] = -6;
        auto out = s.tones (200, in);
        for (size_t c = 0; c < out.size(); ++c) out[c] -= in[c];
        const auto of = [&] (const char* n) { return out[(size_t) s.at (n)]; };
        std::printf ("     link %3.0f: L %.2f R %.2f C %.2f Tbl %.2f LFE %.2f dB\n", link, of ("L"), of ("R"), of ("C"), of ("Tbl"), of ("LFE"));
        return std::array<double, 5> { of ("L"), of ("R"), of ("C"), of ("Tbl"), of ("LFE") };
    };
    const auto works = [] (std::array<double, 5> d, std::array<bool, 5> which)
    {
        for (size_t i = 0; i < 5; ++i) if (which[i] ? d[i] > -2 : std::abs (d[i]) > 0.05) return false;
        return true;
    };
    b.check ("surround, each alone: only the loud speaker is turned down", works (run (0, 1, 0), { true, false, false, false, guards }));
    b.check ("surround, pairs: left takes right along", works (run (50, 1, 0), { true, true, false, false, guards }));
    const auto all = run (100, 1, 0);
    b.check ("surround, all together: every speaker by the same amount", works (all, { true, true, true, true, guards }) && std::abs (all[0] - all[1]) < 0.05 && std::abs (all[0] - all[2]) < 0.05 && std::abs (all[0] - all[3]) < 0.05);
    b.check ("surround, the centre can stay out", works (run (100, 0, 0), { true, true, false, true, guards }));
    for (const char* loud : { "L", "R", "C" })
    {
        const auto trio = run (50, 0, 0, 1, 1, loud);
        b.check ("surround, the centre can work with left and right", works (trio, { true, true, true, false, guards }) && std::abs (trio[0] - trio[1]) < 0.05 && std::abs (trio[0] - trio[2]) < 0.05);
    }
    b.check ("surround, with each alone the centre is alone too", works (run (0, 1, 0, 1, 1), { true, false, false, false, guards }));
    b.check ("surround, the tops can stay out", works (run (100, 1, 0, 0), { true, true, true, false, guards }));
    b.check ("surround, the LFE works when asked for", works (run (0, 1, 1), { true, false, false, false, true }));
    if (guards)
    {
        const auto along = [&] (float joins)
        {
            Surround s (Set::create7point1point4());
            start (s);
            s.p().put ("speakerlink", 100);
            s.p().put ("speakercalm", 100);
            s.p().put ("lfe", joins);
            std::vector<double> in (12, -60);
            in[(size_t) s.at ("L")] = -6;
            return s.tones (200, in)[(size_t) s.at ("LFE")] + 60;
        };
        const double alone = along (0), joined = along (1), gain = run (0, 1, 0)[2];
        std::printf ("     a quiet LFE beside a loud speaker: alone %.2f, joined %.2f dB\n", alone, joined);
        b.check ("surround, a quiet LFE is left alone until it joins in", std::abs (alone - gain) < 0.05 && joined < alone - 2);
    }
    Surround many (Set::create5point1()), two (Set::stereo());
    for (auto* s : { &many, &two }) start (*s);
    const auto wave = [] (int c, juce::int64 i) { return c > 1 ? 0.0 : 0.5 * std::sin (0.13 * (double) i * (c + 1)) * (i / 9000 % 2 == 0 ? 1 : 0.05); };
    const auto x = many.play (150, wave), y = two.play (150, wave);
    std::printf ("     5.1 front %.6f %.6f, stereo %.6f %.6f dB\n", x[0], x[1], y[0], y[1]);
    b.check ("the front pair in 5.1 sounds as in stereo", std::abs (x[0] - y[0]) < 1e-6 && std::abs (x[1] - y[1]) < 1e-6);
    for (const auto& set : { Set::stereo(), Set::create7point1point4(), Set::create9point1point6() })
    {
        Surround busy (set);
        start (busy);
        const auto noise = [state = 1u] (int, juce::int64) mutable { state = state * 1664525u + 1013904223u; return 0.3 * ((double) state / 2147483648.0 - 1); };
        const auto before = std::chrono::steady_clock::now();
        busy.play (200, noise);
        std::printf ("     %d speakers use %.1f %% of one core\n", set.size(), std::chrono::duration<double> (std::chrono::steady_clock::now() - before).count() * 100 * 48000 / (200 * 512));
    }
    Surround shown (Set::create7point1point4());
    start (shown);
    shown.window (b, std::vector<double> (12, -12));
}
