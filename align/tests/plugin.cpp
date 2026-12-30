#include "Bench.h"
#include "Editor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <random>

using namespace openwork::align;

struct Wire
{
    juce::AudioBuffer<float> all { 4, 512 };
    juce::MidiBuffer midi;
    template <typename Spot, typename Main> void play (Base& p, long long from, int blocks, Spot&& spot, Main&& main)
    {
        p.setNonRealtime (true);
        for (int k = 0; k < blocks; ++k)
        {
            for (int i = 0; i < 512; ++i)
            {
                const long long n = from + 512LL * k + i;
                for (int c = 0; c < 2; ++c) { all.setSample (c, i, spot (n)); all.setSample (2 + c, i, main (n)); }
            }
            p.processBlock (all, midi);
        }
        p.setNonRealtime (false);
    }
};

static std::vector<float> load (const juce::String& path)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (juce::File (path)));
    std::vector<float> out;
    if (r == nullptr) return out;
    juce::AudioBuffer<float> b (2, (int) r->lengthInSamples);
    r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
    for (int i = 0; i < b.getNumSamples(); ++i) out.push_back (0.5f * (b.getSample (0, i) + b.getSample (1, i)));
    return out;
}

int main (int argc, char** argv)
{
    const juce::ScopedJuceInitialiser_GUI gui;
    Bench b (true);
    auto& p = dynamic_cast<AlignProcessor&> (b.p());
    auto buses = p.getBusesLayout();
    std::unique_ptr<juce::AudioProcessorEditor> window (p.createFrame());
    auto& e = dynamic_cast<AlignEditor&> (*window);
    if (argc > 1)
    {
        for (int i = 4; i < argc; ++i)
            if (const auto pair = juce::String (argv[i]); pair.contains ("=")) p.put (pair.upToFirstOccurrenceOf ("=", false, false), pair.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
        if (argc > 3)
        {
            const auto spot = load (argv[2]), main = load (argv[3]);
            buses.inputBuses.getReference (1) = juce::AudioChannelSet::stereo();
            p.setBusesLayout (buses);
            p.setRateAndBufferSizeDetails (44100, 512);
            p.prepareToPlay (44100, 512);
            Wire w;
            p.listen (true);
            const auto at = [] (const std::vector<float>& v, long long n) { return n < (long long) v.size() ? v[(size_t) n] : 0.0f; };
            w.play (p, 0, (int) juce::jmin (spot.size() / 512, (size_t) 200000), [&] (long long n) { return at (spot, n); }, [&] (long long n) { return at (main, n); });
            p.listen (false);
            if (std::getenv ("USE") != nullptr) p.use();
        }
        if (const char* s = std::getenv ("SIZE")) e.setSize (juce::String (s).getIntValue(), juce::String (s).fromFirstOccurrenceOf ("x", false, false).getIntValue());
        for (int i = 0; i < 40; ++i) e.tick();
        const juce::File file (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (e.createComponentSnapshot (e.getLocalBounds(), true, 1.5f), out);
        std::printf ("%.1f ms, %s\n", p.mark(), e.board.words().toRawUTF8());
        return 0;
    }
    b.common (e);
    p.put ("delay", 5);
    b.blind (e, "delay");
    b.fresh();
    p.tree.copyState();
    p.undo.clearUndoHistory();
    b.check ("the default leaves the sound as it is, without delay", p.total() == 0 && b.tone (8, 1000, -20) > -20.1f && p.getLatencySamples() == 0);

    buses.inputBuses.getReference (1) = juce::AudioChannelSet::stereo();
    b.check ("the main pair fits the sidechain", p.setBusesLayout (buses));
    p.setRateAndBufferSizeDetails (48000, 512);
    p.prepareToPlay (48000, 512);
    std::mt19937 dice (5);
    std::normal_distribution<float> hiss (0, 0.1f);
    std::vector<float> music (48000 * 62), other = music;
    for (size_t i = 0; i < music.size(); ++i)
    {
        const float loud = (float) std::pow (0.5 + 0.5 * std::sin ((double) i / 9000), 2);
        music[i] = loud * hiss (dice);
        other[i] = 0.3f * hiss (dice);
    }
    constexpr int late = 720;
    const auto spot = [&] (long long n) { return music[(size_t) n % music.size()] + 0.1f * other[(size_t) n % music.size()]; };
    const auto main = [&] (long long n) { return (n < late ? 0.0f : 0.6f * music[(size_t) (n - late) % music.size()]) + other[(size_t) n % music.size()]; };
    const int blocks = (int) music.size() / 512;
    const int longer = juce::jmax (blocks, 95 * 48000 / 512);
    Wire w;
    e.tick();
    b.check ("nothing heard, nothing to use", ! e.apply.isEnabled() && e.board.words().startsWith ("Nothing was heard"));
    e.ear.onClick();
    w.play (p, 0, 500, spot, [] (long long) { return 0.0f; });
    e.tick();
    b.check ("it says so when the main pair does not arrive", p.deaf() && e.board.words().startsWith ("Only this microphone"));
    e.ear.onClick();
    p.forget();
    e.ear.onClick();
    w.play (p, 0, longer, spot, main);
    e.ear.onClick();
    e.tick();
    std::printf ("     found %.2f ms, %d of %d: %s\n", p.mark(), agreeing (p.view()->answer, p.mark()), (int) p.view()->answer.passages.size(), e.board.words().toRawUTF8());
    b.check ("it finds 15 ms", std::abs (p.mark() - 15) < 0.15 && e.board.words().startsWith ("Clear.") && p.value ("delay") == 0);
    b.check ("the level against the main pair is right", std::abs (p.view()->level - 10 * std::log10 ((0.375 + 0.0009) / (0.36 * 0.375 + 0.09))) < 0.6);
    e.apply.onClick();
    e.tick();
    b.check ("the button sets the delay", std::abs (p.value ("delay") - 15) < 0.15 && p.inUse() && e.apply.getButtonText() == "In use");
    p.undo.undo();
    b.check ("one undo takes it back", p.value ("delay") == 0);
    p.undo.redo();
    p.put ("delay", 15);
    p.put ("later", 1);
    w.play (p, 0, 40, spot, main);
    float off = 0;
    for (int i = 0; i < 512; ++i) off = juce::jmax (off, std::abs (w.all.getSample (0, i) - spot (39 * 512 + i - 768)));
    b.check ("the sound arrives 16 ms later and is otherwise untouched", off < 1e-7f && p.getLatencySamples() == 0);
    p.put ("reverse", 1);
    w.play (p, 0, 40, spot, main);
    off = 0;
    for (int i = 0; i < 512; ++i) off = juce::jmax (off, std::abs (w.all.getSample (1, i) + spot (39 * 512 + i - 768)));
    b.check ("Reverse turns it upside down", off < 1e-7f);

    p.place (22);
    e.tick();
    b.check ("the line can be moved by hand", p.mark() == 22 && e.board.words().startsWith ("Not clear"));
    juce::MemoryBlock kept;
    p.getStateInformation (kept);
    {
        std::unique_ptr<juce::AudioProcessor> again (createPluginFilter());
        again->setStateInformation (kept.getData(), (int) kept.getSize());
        auto& q = dynamic_cast<AlignProcessor&> (*again);
        const bool moved = q.mark() == 22 && q.view()->answer.passages == p.view()->answer.passages;
        q.byFinder();
        b.check ("the project keeps what was heard and where the line is", moved && std::abs (q.mark() - 15) < 0.15 && std::abs (q.view()->level - p.view()->level) < 0.01);
        std::printf ("     %d kB in the project\n", (int) kept.getSize() / 1024);
        const char junk[] = "not a project";
        q.setStateInformation (junk, sizeof (junk));
        b.check ("a broken project does no harm", std::isfinite (q.mark()));
    }
    auto& h = e.hills;
    e.setSize (1240, 760);
    e.tick();
    h.refresh (0.03);
    h.mouseDown (Bench::at (h, { h.toX (30), 200 }, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier)));
    const bool dragged = std::abs (p.mark() - 30) < 0.2;
    h.mouseDoubleClick (Bench::at (h, { h.toX (30), 200 }, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier)));
    b.check ("dragging moves the line, a double-click brings it back", dragged && std::abs (p.mark() - 15) < 0.15);
    p.put ("tape", 2);
    for (int i = 0; i < 3000 && p.view()->tape != 2; ++i) juce::Thread::sleep (20);
    b.check ("with a tape distance it looks no further", p.mark() <= 2 / metre + 1.5);
    p.put ("tape", 0);
    for (int i = 0; i < 3000 && p.view()->tape != 0; ++i) juce::Thread::sleep (20);
    e.tick();
    e.forget.onClick();
    e.tick();
    b.check ("Forget keeps the delay", p.view()->answer.passages.empty() && std::abs (p.value ("delay") - 15) < 0.01f);
    b.fresh();
    {
        bool inside = true;
        p.listen (true);
        w.play (p, 0, longer, spot, main);
        p.listen (false);
        for (const auto& [wide, tall] : { std::pair { 1060, 600 }, std::pair { 1240, 760 }, std::pair { 1900, 1000 } })
        {
            e.setSize (wide, tall);
            e.tick();
            std::vector<juce::Component*> seen;
            for (auto* c : e.getChildren())
                if (c->isVisible() && ! c->getBounds().isEmpty())
                {
                    if (! e.getLocalBounds().contains (c->getBounds())) { inside = false; std::printf ("     %s is outside at %d x %d\n", c->getName().toRawUTF8(), wide, tall); }
                    if (dynamic_cast<juce::Button*> (c) == nullptr && dynamic_cast<juce::Slider*> (c) == nullptr) continue;
                    for (auto* o : seen) if (o->getBounds().intersects (c->getBounds())) { inside = false; std::printf ("     %s covers %s at %d x %d\n", c->getName().toRawUTF8(), o->getName().toRawUTF8(), wide, tall); }
                    seen.push_back (c);
                }
        }
        b.check ("everything fits at every size", inside);
    }
    e.setSize (1240, 760);
    e.tick();
    b.drawing (e.hills);
    b.shapes();
    return b.result();
}
