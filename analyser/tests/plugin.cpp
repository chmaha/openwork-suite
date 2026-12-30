#include <juce_audio_formats/juce_audio_formats.h>
#include "Bench.h"
#include "Surround.h"
#include "Editor.h"
#include <chrono>

using namespace openwork::analyser;

static double seconds (const std::function<void()>& run)
{
    const auto from = std::chrono::steady_clock::now();
    run();
    return std::chrono::duration<double> (std::chrono::steady_clock::now() - from).count();
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    Bench b (false);
    auto& p = dynamic_cast<AnalyserProcessor&> (b.p());
    const double pi = juce::MathConstants<double>::pi;
    juce::Random random (4);
    std::array<double, 2> air {};
    const auto music = [&] (int i, int c)
    {
        const double t = i / 48000.0, beat = std::fmod (t * 2, 1.0), hat = std::fmod (t * 4, 1.0);
        double v = 0.42 * std::exp (-beat * 5) * std::sin (2 * pi * (52 * beat + 6 * (1 - std::exp (-beat * 18))));
        int k = 0;
        for (double f : { 98.0, 196.0, 247.0, 294.0, 392.0, 587.0, 784.0, 1568.0 }) { v += 0.05 * (1 + (c == 0 ? -0.6 : 0.6) * std::sin (k * 2.1)) * std::sin (2 * pi * f * t + k + c * 0.4 * std::sin (k * 1.7)) * (0.7 + 0.3 * std::sin (t * 0.9 + k)); ++k; }
        auto& a = air[(size_t) c];
        a += 0.6 * (random.nextDouble() - 0.5 - a);
        return v + 0.12 * std::exp (-hat * 14) * (random.nextDouble() - 0.5 - a) + 0.004 * a;
    };

    // Sound

    bool same = true;
    {
        juce::AudioBuffer<float> buffer (2, 512);
        juce::MidiBuffer none;
        p.keep (Plan::read (AnalyserEditor::ready()[6].plan.toStdString()));
        for (int k = 0; k < 400; ++k)
        {
            for (int i = 0; i < 512; ++i) for (int c = 0; c < 2; ++c) buffer.setSample (c, i, (float) (random.nextDouble() * 2.4 - 1.2));
            const juce::AudioBuffer<float> before (buffer);
            p.processBlock (buffer, none);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) same = same && juce::exactlyEqual (before.getSample (c, i), buffer.getSample (c, i));
        }
    }
    b.check ("the sound passes unchanged, without delay, with all modules on", same && p.getLatencySamples() == 0);
    double all = 1e9, few = 1e9;
    for (int k = 0; k < 24; ++k)
    {
        p.keep (Plan::read (AnalyserEditor::ready()[6].plan.toStdString()));
        all = std::min (all, seconds ([&] { b.play (47, music); }) / 0.5);
        p.keep (Plan::read ("spec"));
        few = std::min (few, seconds ([&] { b.play (47, music); }) / 0.5);
    }
    std::printf ("     audio: %.2f %% of a core with everything, %.2f %% with the spectrum alone\n", 100 * all, 100 * few);
    b.check ("hidden modules use no processor time", few < all * 0.8);

    // Settings

    bool fits = true;
    for (size_t i = 0; i < options().size(); ++i)
    {
        const auto& o = options()[i];
        bool usual = o.flag();
        for (const auto& item : o.items) usual = usual || item.value == o.start;
        fits = fits && usual && juce::String (o.key).startsWith (juce::String (kinds[o.module]) == "corr" ? "corr" : juce::String (kinds[o.module]).substring (0, 3));
        if (! fits) { std::printf ("     %s\n", o.key); break; }
    }
    b.check ("every setting belongs to its module and starts at a value it offers", fits);
    p.show ("spec_size", 77);
    p.refer();
    b.check ("a broken setting falls back to the usual one", p.get (specSize) == 8192);
    p.keep (Plan::read (AnalyserProcessor::start));

    bool inside = true;
    for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
        for (int size : { 2048, 4096, 8192, 16384, 32768 })
        {
            std::vector<double> power ((size_t) size, 1e15);
            std::fill (power.begin(), power.begin() + size / 2 + 1, 1.0);
            power.resize ((size_t) size / 2 + 1);
            Reader reader;
            reader.set (480, 20, 22000, rate, size, 0);
            std::vector<float> read;
            reader.read (power, read);
            const float top = *std::max_element (read.begin(), read.end());
            if (top > 7) std::printf ("     %.0f Hz, %d samples: top %.1f dB\n", rate, size, top);
            inside = inside && top < 7;
        }
    b.check ("a spectrum is never read past its end", inside);

    std::unique_ptr<juce::AudioProcessorEditor> window (p.createFrame());
    auto& editor = dynamic_cast<AnalyserEditor&> (*window);
    auto& board = editor.board;
    const auto run = [&] (double time, auto&& wave) { for (int k = 0; k < (int) (time * 48000 / 1024); ++k) { b.play (2, wave); editor.tick (1024 / 48000.0); } };
    const auto picture = [&] (const juce::String& name)
    {
        const auto image = editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.5f);
        if (argc < 2) return image;
        const auto shot = juce::File::getCurrentWorkingDirectory().getChildFile (name + ".png");
        shot.deleteFile();
        juce::FileOutputStream out (shot);
        juce::PNGImageFormat().writeImageToStream (image, out);
        return image;
    };
    const auto show = [&] (const char* plan) { p.keep (Plan::read (plan)); editor.tick (0); picture ("warm"); };

    // Readings

    const auto tone = [&] (double hz, double l, double r, double turn = 0) { return [=] (int i, int c) { return (c == 0 ? std::pow (10, l / 20) * std::sin (2 * pi * hz * i / 48000) : std::pow (10, r / 20) * std::sin (2 * pi * hz * i / 48000 + turn)); }; };
    const auto rgb = [&] (const juce::Image& i, int module, float x, float y)
    {
        for (const auto& c : board.cells())
            if (c.module == module) return i.getPixelAt ((int) (1.5 * (board.getX() + c.box.x + 1 + x * (c.box.w - 2))), (int) (1.5 * (board.getY() + c.box.y + Board::title + y * (c.box.h - Board::title - 2))));
        return juce::Colour();
    };
    if (argc > 2)
    {
        juce::MemoryBlock song;
        juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]).loadFileAsData (song);
        const auto* from = static_cast<const float*> (song.getData());
        const auto frames = song.getSize() / sizeof (float) / 2;
        size_t at = 0;
        const auto play = [&] (double time) { double worst = 0; for (int k = 0; k < (int) (time * 48000 / 1024); ++k, at += 1024) { b.play (2, [&] (int i, int c) { return (double) from[2 * ((at + (size_t) (i % 1024)) % frames) + (size_t) c]; }); worst = juce::jmax (worst, seconds ([&] { editor.tick (1024 / 48000.0); })); } return worst; };
        show (argc > 3 ? argv[3] : "h(field:400,v(gram,spec):700)");
        for (int i = 4; i + 1 < argc; i += 2) p.tree.state.setProperty (argv[i], juce::String (argv[i + 1]).getIntValue(), nullptr), p.show (argv[i], juce::String (argv[i + 1]).getFloatValue());
        p.refer();
        play (12);
        for (int i = 0; i < 3; ++i) { std::printf ("     slowest step %.1f ms\n", 1000 * play (0.4)); picture (juce::String (argv[1]) + juce::String (i)); }
        return 0;
    }
    show ("h(tune,vu,needle)");
    run (4.5, tone (441, -18, -24));
    b.check ("tuner says A4 and 3.9 cents sharp", juce::String (board.pane (tuner).reads(), 2) == "441.00");
    b.check ("0 VU at -18 dBFS, and 6 below on the right", std::abs (board.pane (vu).reads (0)) < 0.1 && std::abs (board.pane (vu).reads (1) + 6) < 0.1);
    b.check ("TEST at -18 dBFS, and 6 below on the right", std::abs (board.pane (needle).reads (0)) < 0.15 && std::abs (board.pane (needle).reads (1) + 6) < 0.15);
    picture ("tone");
    std::printf ("     needles: %.2f %.2f\n", board.pane (needle).reads (0), board.pane (needle).reads (1));
    p.choose (needleStyle, 4);
    run (6, tone (1000, -18, -18));
    b.check ("BBC M/S: mono is all middle", std::abs (board.pane (needle).reads (0)) < 0.15 && board.pane (needle).reads (1) < -40);
    p.choose (needleSide, 1);
    run (6, tone (1000, -18, -18, pi));
    b.check ("BBC M/S: turned over is all sides, 20 dB up", std::abs (board.pane (needle).reads (1) - 20) < 0.15 && board.pane (needle).reads (0) < -40);
    for (const auto& [style, above, mark] : { std::tuple { 0, 0.0, 0.5 }, { 0, 12.0, 0.915 }, { 1, 0.0, 0.5 }, { 2, 9.0, 0.813 }, { 3, 0.0, 0.75 }, { 3, 12.0, 1.0 }, { -1, 0.0, 0.708 }, { -1, 3.0, 1.0 } })
        b.check ("the scale puts its marks where the original has them", std::abs (Pane::turn (style, above) - mark) < 0.002);

    b.fresh();
    show ("h(loud,true,k,bit)");
    run (1, tone (997, -20, -20));
    p.restartMeters();
    run (6, tone (997, -20, -20));
    b.check ("loudness: -20 dBFS on both sides reads -20 LUFS", std::abs (p.loudIn.whole + 20) < 0.1 && std::abs (p.moment (p.moments() - 1).recent + 20) < 0.1);
    std::printf ("     true peak %.3f, K-meter %.3f\n", level (p.highest[0]), board.pane (kMeter).reads (0));
    float most = -100;
    for (int k = 0; k < 40; ++k)
    {
        p.restartMeters();
        b.play (3, tone (997, -20, -20));
        most = juce::jmax (most, (float) level (p.highest[0]), p.highestPeak());
    }
    std::printf ("     true peak after 40 restarts in the tone: %.3f\n", most);
    b.check ("Restart in the middle of a tone makes no false true peak", std::abs (most + 20) < 0.02f);
    run (6, tone (997, -20, -20));
    b.check ("true peak and K-meter agree with the tone", std::abs (level (p.highest[0]) + 20) < 0.05 && std::abs (board.pane (kMeter).reads (0) + 20) < 0.1);
    p.restartMeters();
    run (0.5, tone (12000, 0, 0, pi / 4));
    b.check ("true peak sees between the samples", std::abs (level (p.highest[1])) < 0.1);
    b.check ("sample peak sees only the samples", std::abs (level (p.sampled[1]) + 3.01) < 0.05);
    run (0.1, tone (997, -10, -10));
    p.restartMeters();
    run (4, tone (997, -10, -10));
    b.check ("loudness: the true peak of a steady tone is exact", std::abs (board.pane (loud).reads (2) + 10) < 0.02);
    run (4, tone (997, -30, -30));
    std::printf ("     highest: %.2f %.2f %.2f %.2f\n", board.pane (loud).reads (0), board.pane (loud).reads (1), board.pane (loud).reads (2), board.pane (loud).reads (3));
    b.check ("loudness: the highest short-term and momentary values stay", std::abs (board.pane (loud).reads (0) + 10) < 0.2 && std::abs (board.pane (loud).reads (1) + 10) < 0.2 && std::abs (board.pane (loud).reads (3) + 10) < 0.05 && board.pane (loud).reads (2) > -10.05 && board.pane (loud).reads (2) < -8.8);
    picture ("graph");
    const auto sixteen = [&] (int i, int) { return std::round (0.3 * std::sin (i * 0.05) * 32768) / 32768; };
    p.restartMeters();
    run (1, sixteen);
    b.check ("16-bit sound shows 16 bits", Bits::used (p.look().now[0]) == 16);

    show ("v(phase,h(gonio,corr))");
    run (3, tone (1000, -12, -12));
    b.check ("correlation: the same on both sides reads 1", board.pane (phase).reads() > 0.999);
    run (3, tone (1000, -12, -12, pi));
    b.check ("correlation: turned over reads -1", board.pane (phase).reads() < -0.999);
    p.restartMeters();
    run (3, tone (1000, -12, -24, pi / 3));
    b.check ("correlation: 60 degrees apart reads 0.5, whatever the levels", std::abs (board.pane (phase).reads() - 0.5) < 0.005);
    show ("h(phase:120,v(osc,gonio):880)");
    run (1, music);
    picture ("phase-upright");
    show ("v(phase:140,h(osc,gonio):860)");
    run (2, music);
    picture ("phase-flat");
    show ("h(gonio,wheel,field,corr)");
    p.choose (wheelBands, 0);
    run (1.5, tone (1000, -12, -12, pi / 2));
    auto image = picture ("ninety");
    const auto& w = board.pane (wheel);
    const float far = (juce::jmin (w.w, w.h) / 2 - 18) * pen::across (1000, 1);
    b.check ("wheel: right ahead by 90 degrees points right", rgb (image, wheel, 0.5f + far / w.w, 0.5f).getBrightness() > 0.6f && rgb (image, wheel, 0.5f - far / w.w, 0.5f).getBrightness() < 0.4f);
    const auto& f = board.pane (field);
    juce::Image cloudy;
    const auto dye = [&] (float x, double hz) { return rgb (cloudy, field, x, 1 - (20 + pen::across (hz, f.h - 28)) / f.h); };
    const auto seen = [&] (float x) { return dye (x, 1000).getBrightness(); };
    run (2, tone (1000, -12, -90));
    cloudy = picture ("cloud-left");
    b.check ("cloud: left only reaches from the centre to the left", seen (0.1f) > 0.35f && seen (0.27f) > 0.35f && seen (0.49f) > 0.35f && seen (0.6f) < 0.3f && seen (0.93f) < 0.3f);
    p.restartMeters();
    run (2, tone (1000, -12, -18));
    cloudy = picture ("cloud-six");
    b.check ("cloud: 6 dB more on the left reaches to 6 dB and not much further", seen (0.32f) > 0.3f && seen (0.12f) < 0.3f && seen (0.65f) < 0.3f);
    p.restartMeters();
    run (2, tone (1000, -12, -12));
    cloudy = picture ("cloud-middle");
    b.check ("cloud: the same on both sides stays in the middle", seen (0.49f) > 0.5f && seen (0.4f) < 0.3f && seen (0.6f) < 0.3f);
    p.restartMeters();
    run (3, [&] (int i, int side) { return tone (200, -70, -70) (i, side) + tone (9000, -12, -12) (i, side); });
    cloudy = picture ("cloud-level");
    b.check ("cloud by level: a loud high is red, a quiet low is blue", dye (0.49f, 9000).getRed() > 2 * dye (0.49f, 9000).getBlue() && dye (0.49f, 200).getBlue() > 1.5 * dye (0.49f, 200).getRed());
    p.choose (fieldColour, 1);
    p.restartMeters();
    run (2, tone (1000, -90, -12));
    cloudy = picture ("cloud-side");
    b.check ("cloud by side: right is red", dye (0.75f, 1000).getRed() > 1.5 * dye (0.75f, 1000).getBlue());
    const auto spread = [&] (int i, int side)
    {
        double v = 0;
        for (int k = 0; k < 40; ++k)
        {
            const double hz = 45 * std::pow (2.0, k * 0.21), lean = 0.8 * std::sin (k * 0.9), t = i / 48000.0;
            v += 0.12 * std::pow (hz / 45, -0.6) * (1 + (side ? lean : -lean)) * (1 + std::sin (t * (1 + k % 5))) * std::sin (2 * pi * hz * t + (side ? k * 0.3 : 0));
        }
        return v + 0.004 * (random.nextDouble() * 2 - 1);
    };
    p.choose (fieldColour, 0);
    p.choose (gonioColour, 5);
    p.choose (wheelBands, 24);
    run (4, spread);
    picture ("spread");
    show ("gram");
    p.choose (gramColour, 5);
    const auto two = [&] (int i, int side) { return tone (60, -12, -12) (i, side) + tone (8000, -12, -12) (i, side); };
    const auto& s = board.pane (spectrogram);
    for (int way : { 0, 1, 2 })
    {
        p.choose (gramWay, way);
        p.restartMeters();
        run (5, two);
        image = picture ("gram-way" + juce::String (way));
        const auto place = [&] (float q, float ago) { const float tall = (s.h - 16) / s.h; return way == 0 ? rgb (image, spectrogram, 1 - ago, 1 - q) : rgb (image, spectrogram, q, (way == 1 ? ago : 1 - ago) * tall); };
        const auto spot = [&] (double hz, float ago)
        {
            juce::Colour best;
            for (int k = -8; k <= 8; ++k) if (const auto c = place (pen::across (hz, 1) + (float) k * 0.0008f, ago); c.getBrightness() > best.getBrightness()) best = c;
            return best;
        };
        for (const auto c : { spot (60, 0.1f), spot (8000, 0.1f), spot (60, 0.8f), spot (700, 0.1f) }) std::printf ("     direction %d: %d %d %d\n", way, c.getRed(), c.getGreen(), c.getBlue());
        b.check ("spectrogram: lows are red, highs blue, the newest where it says now", spot (60, 0.1f).getRed() > 150 && spot (60, 0.1f).getRed() > 2 * spot (60, 0.1f).getBlue() && spot (8000, 0.1f).getBlue() > 120 && spot (8000, 0.1f).getBlue() > 1.5 * spot (8000, 0.1f).getRed() && spot (60, 0.8f).getBrightness() < 0.2f && spot (700, 0.1f).getBrightness() < 0.3f);
    }
    p.choose (gramWay, 1);
    run (12, spread);
    picture ("gram-up");
    for (Set o : { gramWay, gramColour, gonioColour }) p.choose (o, 0);
    show ("h(gonio,wheel,field,corr)");

    // Every module in every way

    bool sound = true;
    int looks = 0;
    double slowest = 0;
    juce::String slow;
    for (int m = 0; m < modules; ++m)
    {
        p.keep (Plan::read (kinds[m]));
        for (size_t i = 0; i < options().size(); ++i)
        {
            const auto& o = options()[i];
            if (o.module != m) continue;
            const int was = p.get ((Set) i);
            std::vector<int> values;
            if (o.flag()) values = { 0, 1 };
            else if (o.items.size() > 30) values = { o.items.front().value, o.items.back().value };
            else for (const auto& item : o.items) values.push_back (item.value);
            for (int v : values)
            {
                p.choose ((Set) i, v);
                run (0.12, music);
                b.play (2, music);
                const double cost = seconds ([&] { editor.tick (1 / 60.0); });
                if (cost > slowest) { slowest = cost; slow = juce::String (o.key) + " " + juce::String (v); }
                const auto shown = [&]
                {
                    const auto shot = board.createComponentSnapshot (board.getLocalBounds());
                    int n = 0;
                    for (int y = 40; y < shot.getHeight(); y += 7) for (int x = 10; x < shot.getWidth(); x += 7) n += shot.getPixelAt (x, y).getBrightness() > 0.2f ? 1 : 0;
                    return n;
                };
                int lit = shown();
                for (int again = 0; lit < 5 && again < 10; ++again)
                {
                    std::printf ("     waits for a beat: %s %d\n", o.key, v);
                    run (0.12, music);
                    lit = shown();
                }
                if (lit < 5) { sound = false; std::printf ("     empty: %s %d\n", o.key, v); }
                ++looks;
            }
            p.choose ((Set) i, was);
        }
        editor.tick();
        const double drawing = seconds ([&] { for (int k = 0; k < 3; ++k) board.createComponentSnapshot (board.getLocalBounds()); }) / 3;
        std::printf ("     %s: %.1f ms to draw at full size\n", titles[m], drawing * 1000);
    }
    std::printf ("     %d settings drawn, slowest preparation %.1f ms (%s)\n", looks, slowest * 1000, slow.toRawUTF8());
    b.check ("every module draws with every setting", sound);

    // Scenes

    p.keep (Plan::read ("sight"));
    for (int i = 0; i < (int) Sight::scenes.size(); ++i)
    {
        p.choose (sightScene, i);
        p.choose (sightPalette, i % 12);
        run (2.5, music);
        double cost = 0;
        for (int k = 0; k < 10; ++k) { b.play (2, music); cost += seconds ([&] { editor.tick (1 / 48.0); }) / 10; }
        std::printf ("     %s: %.1f ms\n", Sight::scenes[(size_t) i], cost * 1000);
        if (argc < 2) continue;
        const auto shot = juce::File::getCurrentWorkingDirectory().getChildFile ("scene" + juce::String (i) + ".png");
        shot.deleteFile();
        juce::FileOutputStream out (shot);
        juce::PNGImageFormat().writeImageToStream (board.createComponentSnapshot (board.getLocalBounds(), true, 0.5f), out);
    }
    p.choose (sightScene, 7);
    p.choose (sightPalette, 0);

    // Layouts

    p.restartMeters();
    for (size_t i = 0; i < AnalyserEditor::ready().size(); ++i)
    {
        const auto& l = AnalyserEditor::ready()[i];
        editor.load (l);
        editor.tick();
        picture ("warm");
        const auto swell = [&] (int n, int c) { const double t = n / 48000.0; return music (n, c) * (0.45 + 0.35 * std::sin (t * 0.11) + 0.2 * std::sin (t * 0.37)); };
        run (i == 0 ? 135 : 5, swell);
        double cost = 0;
        for (int k = 0; k < 20; ++k) { b.play (2, music); cost += seconds ([&] { editor.tick (1 / 60.0); }) / 20; }
        const double drawing = seconds ([&] { picture (l.name.replaceCharacter (' ', '-').toLowerCase()); });
        std::printf ("     %s: %.1f ms to prepare, %.0f ms to draw without a graphics card\n", l.name.toRawUTF8(), cost * 1000, drawing * 1000);
        b.check ("a ready-made layout loads as written", Plan::read (l.plan.toStdString()) == p.plan() && (int) board.cells().size() == (int) p.plan().all().size());
    }

    // Mouse

    const auto now = juce::Time::getCurrentTime();
    const auto event = [&] (juce::Point<float> at, juce::Point<float> from, int clicks = 1, int buttons = juce::ModifierKeys::leftButtonModifier) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (buttons), 0, 0, 0, 0, 0, &board, &board, now, from, now, clicks, at != from); };
    const auto drag = [&] (juce::Point<float> from, juce::Point<float> to) { board.mouseMove (event (from, from)); board.mouseDown (event (from, from)); board.mouseDrag (event ((from + to) / 2, from)); board.mouseDrag (event (to, from)); };
    const auto drop = [&] (juce::Point<float> from, juce::Point<float> to) { board.mouseUp (event (to, from)); editor.tick(); };
    const auto cell = [&] (int m) { for (const auto& c : board.cells()) if (c.module == m) return juce::Rectangle<double> (c.box.x, c.box.y, c.box.w, c.box.h).toFloat(); return juce::Rectangle<float>(); };
    const auto name = [&] (int m) { return cell (m).getTopLeft().translated (30, 12); };
    editor.load (AnalyserEditor::ready()[0]);
    editor.tick();
    auto a = cell (loud), c = cell (gonio);
    drag (name (loud), c.getCentre());
    picture ("moving");
    drop (name (loud), c.getCentre());
    b.check ("dropped in the middle, two modules trade places", cell (gonio) == a && cell (loud) == c);
    drag (name (truePeak), cell (spectrum).getCentre().withX (cell (spectrum).getX() + 20));
    drop (name (truePeak), cell (spectrum).getCentre().withX (cell (spectrum).getX() + 20));
    b.check ("dropped near an edge, it goes beside", cell (truePeak).getRight() < cell (spectrum).getX() && std::abs (cell (truePeak).getY() - cell (spectrum).getY()) < 0.1f && p.plan().all().size() == 7);
    for (const auto& bar : board.bars())
        if (bar.across)
        {
            const juce::Point<float> at ((float) (bar.box.x + bar.box.w / 2), (float) (bar.box.y + bar.box.h / 2));
            const float was = cell (spectrum).getWidth();
            drag (at, at.translated (60, 0));
            drop (at, at.translated (60, 0));
            b.check ("dragging the space between modules resizes them", std::abs (cell (spectrum).getWidth() - was) > 5);
            break;
        }
    const auto press = [&] (juce::Point<float> at) { board.mouseMove (event (at, at)); board.mouseDown (event (at, at)); board.mouseUp (event (at, at)); editor.tick(); };
    press (cell (spectrum).getTopRight().translated (-14, 12));
    b.check ("the cross hides", ! p.plan().has (spectrum) && ! p.works (spectrum));
    editor.toggle (spectrum);
    b.check ("the menu brings it back", p.plan().has (spectrum));
    int spot = 0;
    for (int x = 0; x < (int) cell (loud).getWidth(); x += 4)
        for (int y = 26; y < (int) cell (loud).getHeight() && spot == 0; y += 4)
            if (board.pane (loud).button ({ (float) x, (float) y - 25 }) == 0) spot = x * 10000 + y;
    const auto flip = cell (loud).getTopLeft().translated ((float) (spot / 10000), (float) (spot % 10000));
    press (flip);
    b.check ("the switch shows the radar", spot > 0 && p.get (loudView) == 0);
    picture ("radar");
    board.mouseDoubleClick (event (flip, flip, 2));
    b.check ("a double-click on the switch does not fill the window", board.cells().size() == 7);
    press (flip);
    b.check ("and the moving graph again", p.get (loudView) == 1);
    board.mouseDoubleClick (event (name (loud), name (loud), 2));
    b.check ("double-click fills the window", board.cells().size() == 1 && board.cells()[0].module == loud);
    picture ("filled");
    board.mouseDoubleClick (event (name (loud), name (loud), 2));
    b.check ("and again brings all back", board.cells().size() == 7);
    board.mouseDoubleClick (event (cell (gonio).getCentre(), cell (gonio).getCentre(), 2));
    b.check ("so does a double-click on the picture", board.cells().size() == 1 && board.cells()[0].module == gonio && board.getWantsKeyboardFocus());
    editor.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
    b.check ("Escape brings all back", board.cells().size() == 7 && ! board.getWantsKeyboardFocus());
    int asked = 0;
    board.open = [&] (juce::PopupMenu& m, juce::PopupMenu::Options) { for (juce::PopupMenu::MenuItemIterator i (m, true); i.next();) ++asked; };
    press (cell (loud).getTopRight().translated (-60, 12));
    b.check ("the dots open the settings", asked > 20);
    b.check ("the menus are filled", editor.moduleMenu().getNumItems() >= 15 && editor.layoutMenu().getNumItems() >= 8);

    // Reports

    {
        p.restartMeters();
        run (16, tone (1000, -20, -20));
        juce::Thread::sleep (100);
        const auto live = p.piece ("What was played");
        const auto r = editor.report ({ live }, "Session");
        const auto text = r.asText(), page = r.asPage();
        std::printf ("     %.2f LUFS, peak %.2f, %.1f s, correlation %.2f\n", live.whole, live.peak, live.seconds, live.picture.images[3].correlation);
        b.check ("report: what was played, loudness, length and peak", std::abs (live.whole + 20) < 0.1 && std::abs (live.peak + 20) < 0.7 && std::abs (live.seconds - 16) < 0.2 && live.picture.ready);
        bool views = false;
        for (const char* w : { "usual", "Usual", "denser", "livelier", "the goal", "Goal:", "id=\"views\"" }) views = views || text.contains (w) || page.contains (w);
        b.check ("report: only measurements, and it names this plugin", ! views && text.contains ("Openwork Analyser") && ! text.contains ("Loudness and Balance Meter") && r.asPdf().getSize() > 40000);
        juce::File opened;
        editor.press.browse = [&] (const juce::File& f) { opened = f; return true; };
        editor.press.save (Paperwork::page, false);
        b.check ("report: the web page opens at once", opened.loadFileAsString().contains ("id=\"save\""));
        picture ("told");
        if (argc > 1) { opened.copyFileTo (juce::File::getCurrentWorkingDirectory().getChildFile ("report.html")); r.write (Paperwork::pdf, juce::File::getCurrentWorkingDirectory().getChildFile ("report.pdf")); }
        opened.deleteFile();
        const auto file = juce::File::createTempFile (".wav");
        {
            juce::AudioBuffer<float> part (2, 48000 * 12);
            for (int i = 0; i < part.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) part.setSample (c, i, (float) (0.1 * std::sin (2 * pi * 1000 * i / 48000)));
            std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
            juce::WavAudioFormat wav;
            wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (48000).withNumChannels (2).withBitsPerSample (24))->writeFromAudioSampleBuffer (part, 0, part.getNumSamples());
        }
        const auto before = p.plan().text();
        editor.press.desk.start ({ file.getFullPathName() });
        for (int k = 0; k < 6000 && ! editor.press.desk.ready(); ++k) juce::Thread::sleep (10);
        juce::StringArray failed;
        const auto all = editor.press.desk.collect (failed);
        b.check ("report: a file is measured beside the music", all.size() == 1 && failed.isEmpty() && std::abs (all[0].whole + 20) < 0.1 && std::abs (all[0].seconds - 12) < 0.001 && p.plan().text() == before);
        file.deleteFile();
    }

    // Mix check, dynamics, DC offset and a kept spectrum

    {
        const auto was = p.plan();
        show ("h(check,loud,bit)");
        p.choose (bitMore, 1);
        auto& check = board.pane (mixCheck);
        p.restartMeters();
        run (12, tone (1000, -20, -26));
        std::printf ("     balance %.2f, loss %.2f, overall %.2f %.2f\n", check.reads (0), check.reads (1), check.reads (2), check.reads (3));
        b.check ("left 6 dB louder, and what mono loses then", std::abs (check.reads (0) + 6) < 0.05 && std::abs (check.reads (2) + 6) < 0.05 && std::abs (check.reads (1) - 10 * std::log10 (2 * std::pow ((1 + std::pow (10, -0.3)) / 2, 2) / (1 + std::pow (10, -0.6)))) < 0.05);
        p.restartMeters();
        run (12, [&] (int i, int c) { return 0.1 * std::sin (2 * pi * (c == 0 ? 1000 : 1500) * i / 48000); });
        b.check ("unrelated sides lose 3 dB in mono", std::abs (check.reads (1) + 3.01) < 0.05 && std::abs (check.reads (0)) < 0.05);
        p.restartMeters();
        run (12, tone (1000, -20, -20, pi));
        b.check ("turned over, mono loses everything", check.reads (1) < -50);
        p.restartMeters();
        run (12, [&] (int i, int c) { const double t = std::fmod (i / 48000.0, 3.0); return 0.01 + (t > 1 && t < 1.02 && c == 1 ? 1.2 : 0.1) * std::sin (2 * pi * 1000 * i / 48000); });
        const auto piece = p.piece ("x");
        std::printf ("     %d over, the report says %d, dynamics %.2f %.2f, offset %.4f\n", p.overs(), piece.trip.overs, board.pane (loud).reads (4), board.pane (loud).reads (5), board.pane (bits).reads (0));
        b.check ("peaks over are counted as in the report, with their height", p.overs() == piece.trip.overs && p.overs() >= 3 && p.overs() <= 5 && std::abs (level (p.over (0).top) - level (1.21)) < 0.3 && p.over (1).time - p.over (0).time > 2.85f && p.over (1).time - p.over (0).time < 3.15f);
        b.check ("dynamics is the true peak over the loudness", std::abs (board.pane (loud).reads (4) - (piece.peak - piece.whole)) < 0.05);
        b.check ("DC offset of 1 %", std::abs (board.pane (bits).reads (0) - 0.01) < 0.0003);
        picture ("check");
        p.choose (bitMore, 0);

        show ("h(spec)");
        auto& spec = board.pane (spectrum);
        const auto chord = [&] (double high) { return [&, high] (int i, int c) { double v = 0; for (double f : { 100.0, 200.0, 400.0, 800.0, 1600.0, 3200.0, 6400.0 }) v += (f > 3000 ? high : 1) * 0.03 * std::sin (2 * pi * f * i / 48000 + c * f); return v; }; };
        p.restartMeters();
        run (3, chord (1));
        spec.press (0);
        picture ("keeping");
        run (3, [&] (int i, int c) { return 0.5 * chord (1) (i, c); });
        b.check ("the same sound more softly is no difference", p.kept() != nullptr && spec.reads (400) > -900 && std::abs (spec.reads (400)) < 0.3 && std::abs (spec.reads (3200)) < 0.3);
        p.restartMeters();
        run (3, chord (2));
        std::printf ("     difference %.2f %.2f\n", spec.reads (400), spec.reads (3200));
        b.check ("louder highs show as a difference of 6 dB", std::abs (spec.reads (3200) - spec.reads (400) - 6.02) < 0.3);
        picture ("compared");
        juce::MemoryBlock state;
        const auto name = p.kept()->text();
        p.getStateInformation (state);
        spec.press (1);
        run (0.1, chord (2));
        b.check ("and can be forgotten", p.kept() == nullptr && spec.reads (400) < -900);
        p.setStateInformation (state.getData(), (int) state.getSize());
        b.check ("the kept spectrum is saved with the session", p.kept() != nullptr && p.kept()->text() == name);
        const auto file = juce::File::createTempFile (".wav");
        {
            juce::AudioBuffer<float> part (2, 44100 * 5);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < part.getNumSamples(); ++i) part.setSample (c, i, (float) chord (1) (juce::roundToInt (i * 48000.0 / 44100), c));
            std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
            juce::WavAudioFormat wav;
            wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (44100).withNumChannels (2).withBitsPerSample (24))->writeFromAudioSampleBuffer (part, 0, part.getNumSamples());
        }
        p.hold (nullptr);
        spec.hear (file);
        for (int k = 0; k < 6000 && p.kept() == nullptr; ++k) juce::Thread::sleep (10);
        run (0.5, chord (2));
        std::printf ("     against the file %.2f %.2f\n", spec.reads (400), spec.reads (3200));
        const bool compared = p.kept() != nullptr && std::abs (spec.reads (3200) - spec.reads (400) - 6.02) < 0.5;
        b.check ("a file can be the one to compare with", compared);
        const auto tell = [&] (const char* what)
        {
            const auto k = p.kept();
            if (k == nullptr) { std::printf ("     %s: nothing kept\n", what); return; }
            const auto& v = k->levels[0];
            int odd = 0;
            float top = -1000;
            for (float x : v) { odd += ! std::isfinite (x); if (x > top) top = x; }
            const auto at = [&] (double hz) { return v[(size_t) juce::roundToInt (pen::across (hz, (float) v.size() - 1))]; };
            std::printf ("     %s: %d points, %d not finite, first %.1f, top %.1f, 400 Hz %.1f, 3200 Hz %.1f\n", what, (int) v.size(), odd, v[0], top, at (400), at (3200));
        };
        if (! compared)
        {
            tell ("the file");
            spec.press (0);
            picture ("failed");
            tell ("the sound");
        }
        file.deleteFile();
        p.restartMeters();
        run (6, music);
        spec.press (0);
        picture ("kept");
        const auto& clean = p.kept()->levels[0];
        const auto around = [&] (double hz) { return clean[(size_t) juce::roundToInt (pen::across (hz, 479.0f))]; };
        b.check ("nothing from before Restart is in the average", std::abs (around (6400) - around (6000)) < 6);
        std::array<double, 2> before {};
        run (6, [&] (int i, int c) { const double v = 0.7 * music (i, c), up = v - before[(size_t) c]; before[(size_t) c] = v; return v + 0.8 * up; });
        picture ("reference");
        p.hold (nullptr);
        p.keep (was);
        editor.tick();
    }

    // Freeze, sessions and own layouts

    run (2, music);
    p.frozen = true;
    board.mouseExit (event ({ 5, 5 }, { 5, 5 }));
    editor.tick();
    const auto still = board.createComponentSnapshot (board.getLocalBounds());
    run (1, music);
    const auto later = board.createComponentSnapshot (board.getLocalBounds());
    int moved = 0;
    for (int y = 0; y < still.getHeight(); y += 2) for (int x = 0; x < still.getWidth(); x += 2) moved += still.getPixelAt (x, y) == later.getPixelAt (x, y) ? 0 : 1;
    std::printf ("     %d points moved while frozen\n", moved);
    b.check ("Freeze stops everything", moved == 0);
    p.frozen = false;
    editor.save ("Mine");
    p.choose (specSlope, 30);
    juce::MemoryBlock kept;
    p.getStateInformation (kept);
    const auto text = p.plan().text();
    editor.load (AnalyserEditor::ready()[3]);
    p.choose (specSlope, 60);
    p.setStateInformation (kept.getData(), (int) kept.getSize());
    editor.tick();
    b.check ("a session remembers layout and settings", p.plan().text() == text && p.get (specSlope) == 30 && p.layoutName() == "Mine");
    editor.load (AnalyserEditor::ready()[3]);
    b.check ("an own layout is kept", editor.own().size() == 1);
    editor.load (editor.own()[0]);
    b.check ("and loads", p.plan().text() == text);
    p.startLikeThis();
    {
        const std::unique_ptr<juce::AudioProcessor> next (createPluginFilter());
        const auto& q = dynamic_cast<AnalyserProcessor&> (*next);
        b.check ("new ones can start like this", q.plan().text() == text && q.get (specSlope) == 30);
    }
    p.startUsual();
    editor.forget ("Mine");
    b.check ("and an own layout can go", editor.own().empty());

    // Sizes

    bool whole = true;
    for (const auto& size : { juce::Point<int> (760, 460), { 1040, 620 }, { 2400, 1300 } })
        for (const auto& l : AnalyserEditor::ready())
        {
            editor.setSize (size.x, size.y);
            editor.load (l);
            editor.tick();
            board.createComponentSnapshot (board.getLocalBounds());
            run (0.1, music);
            for (const auto& q : board.cells()) whole = whole && board.pane (q.module).w > 24 && board.pane (q.module).h > board.pane (q.module).least();
            if (l.name == "Everything" || l.name == "Overview") picture (l.name.toLowerCase() + juce::String (size.x));
        }
    b.check ("every layout fits small and large windows", whole);
    b.check ("numbers are short", tidy (p));

    // Speakers

    for (const auto& set : { juce::AudioChannelSet::mono(), juce::AudioChannelSet::create5point1(), juce::AudioChannelSet::create9point1point6() })
    {
        Surround s (set);
        auto& q = dynamic_cast<AnalyserProcessor&> (s.p());
        q.keep (Plan::read (AnalyserEditor::ready()[6].plan.toStdString()));
        std::vector<double> levels;
        for (int i = 0; i < set.size(); ++i) levels.push_back (-20 - i);
        const auto out = s.tones (100, levels);
        bool right = s.fits;
        for (int i = 0; i < set.size(); ++i) right = right && std::abs (out[(size_t) i] - levels[(size_t) i]) < 0.01 && std::abs (level (q.highest[(size_t) i]) - levels[(size_t) i]) < 0.05;
        b.check ("each speaker passes unchanged and has its own true peak", right);
        const std::unique_ptr<juce::AudioProcessorEditor> shown (q.createFrame());
        auto& frame = dynamic_cast<AnalyserEditor&> (*shown);
        frame.tick();
        frame.board.createComponentSnapshot (frame.board.getLocalBounds());
        for (int k = 0; k < 30; ++k) { s.tones (2, levels); frame.tick(); }
        const auto shot = frame.createComponentSnapshot (frame.getLocalBounds(), true, 1.5f);
        if (argc > 1)
        {
            const auto file = juce::File::getCurrentWorkingDirectory().getChildFile ("speakers" + juce::String (set.size()) + ".png");
            file.deleteFile();
            juce::FileOutputStream stream (file);
            juce::PNGImageFormat().writeImageToStream (shot, stream);
        }
        if (set.size() > 2) s.window (b, levels);
    }
    window.reset();
    b.shapes();
    return b.result();
}
