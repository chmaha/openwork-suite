#include "Bench.h"
#include "Editor.h"

using namespace openwork::space;

int main (int argc, char** argv)
{
    const juce::ScopedJuceInitialiser_GUI gui;
    Bench b (false);
    auto& p = dynamic_cast<SpaceProcessor&> (b.p());
    if (argc > 2)
        for (int i = 3; i < argc; ++i)
            if (const auto pair = juce::String (argv[i]); pair.contains ("=")) p.put (pair.upToFirstOccurrenceOf ("=", false, false), pair.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
    std::unique_ptr<juce::AudioProcessorEditor> window (p.createFrame());
    auto& e = dynamic_cast<SpaceEditor&> (*window);
    if (argc > 2)
    {
        if (const char* s = std::getenv ("SIZE")) e.setSize (juce::String (s).getIntValue(), juce::String (s).fromFirstOccurrenceOf ("x", false, false).getIntValue());
        b.picture (e, juce::jmin (argc, 3), argv);
        return 0;
    }
    b.common (e);
    b.blind (e, "around");

    juce::Random dice (7);
    const auto noise = [&] (int, int) { return dice.nextFloat() * 0.4f - 0.2f; };
    b.fresh();
    b.play (4, noise);
    b.check ("a stereo track makes 5.1 and plays it on headphones", p.inFormat() == stereo && p.target() == fiveOne && p.heard() == phones);
    p.refreshLatency();
    b.check ("the host is told the delay", p.getLatencySamples() == 4096);
    p.put ("target", stereo + 1);
    b.play (4, noise);
    p.refreshLatency();
    b.check ("stereo to stereo loudspeakers has no delay", p.getLatencySamples() == 0 && p.heard() == aloud);

    using Set = juce::AudioChannelSet;
    const auto fit = [&] (SpaceProcessor& q, const Set& in, const Set& out)
    {
        auto l = q.getBusesLayout();
        l.inputBuses.getReference (0) = in;
        l.outputBuses.getReference (0) = out;
        const bool ok = q.setBusesLayout (l);
        if (ok) { q.setRateAndBufferSizeDetails (48000, 512); q.prepareToPlay (48000, 512); }
        return ok;
    };
    const auto run = [&] (SpaceProcessor& q, int channels, int loud, int blocks)
    {
        juce::AudioBuffer<float> a (channels, 512);
        juce::MidiBuffer none;
        for (int k = 0; k < blocks; ++k)
        {
            a.clear();
            for (int i = 0; i < 512; ++i)
            {
                const float both = dice.nextFloat() * 0.4f - 0.2f;
                for (int c = 0; c < channels; ++c) if (loud < 0 || c == loud) a.setSample (c, i, both + dice.nextFloat() * 0.4f - 0.2f);
            }
            q.processBlock (a, none);
        }
        std::vector<float> levels;
        for (int c = 0; c < channels; ++c) levels.push_back (a.getMagnitude (c, 0, 512));
        return levels;
    };
    std::unique_ptr<juce::AudioProcessor> other (createPluginFilter());
    auto& q = dynamic_cast<SpaceProcessor&> (*other);
    const std::pair<int, Set> tracks[] { { fiveOne, Set::create5point1() }, { sevenOne, Set::create7point1() }, { fiveOneFour, Set::create5point1point4() }, { sevenOneFour, Set::create7point1point4() }, { sevenOneSix, Set::create7point1point6() }, { nineOneSix, Set::create9point1point6() }, { lcrs, Set::createLCRS() }, { sixOne, Set::create6point1() }, { fiveFour, Set::create5point0point4() }, { nineSix, Set::create9point0point6() } };
    bool same = true, known = true;
    for (const auto& [format, set] : tracks)
    {
        known = known && fit (q, set, set) && SpaceProcessor::formatOf (set) == format;
        for (int c = 0; c < set.size(); ++c)
        {
            const auto l = run (q, set.size(), c, 3);
            for (int i = 0; i < set.size(); ++i) same = same && (i == c ? l[(size_t) i] > 0.1f : l[(size_t) i] == 0);
        }
        if (! known || ! same) { std::printf ("     %s\n", set.getDescription().toRawUTF8()); break; }
    }
    b.check ("every surround track is recognised", known);
    b.check ("a surround track passes each channel to itself", same);

    b.check ("9.1.6 in and stereo out fits", fit (q, Set::create9point1point6(), Set::stereo()));
    q.put ("target", stereo + 1);
    const int tfl = Set::create9point1point6().getChannelIndexForType (Set::topFrontLeft);
    auto l = run (q, 16, tfl, 60);
    b.check ("the front left top lands on the left", l[0] > 0.08f && l[1] < 1e-6f);
    b.check ("stereo in and 9.1.6 out fits", fit (q, Set::stereo(), Set::create9point1point6()));
    q.put ("target", 0);
    l = run (q, 16, -1, 60);
    int alive = 0;
    for (float v : l) alive += v > 0.001f;
    std::printf ("     %d of 16 channels sound\n", alive);
    b.check ("a stereo recording fills all loudspeakers except the LFE", alive == 15);
    fit (q, Set::create9point1point6(), Set::create9point1point6());
    q.put ("input", stereo + 1);
    juce::AudioBuffer<float> a (16, 512);
    juce::MidiBuffer none;
    for (int k = 0; k < 60; ++k) { a.clear(); for (int i = 0; i < 512; ++i) { const float both = dice.nextFloat() * 0.4f - 0.2f; for (int c = 0; c < 2; ++c) a.setSample (c, i, both + dice.nextFloat() * 0.4f - 0.2f); } q.processBlock (a, none); }
    alive = 0;
    for (int c = 0; c < 16; ++c) alive += a.getMagnitude (c, 0, 512) > 0.001f;
    b.check ("the same with stereo on the first two channels of a 9.1.6 track", alive == 15);

    b.fresh();
    b.play (2, noise);
    e.tick();
    const auto pull = [&] (juce::Component& c, juce::Point<float> from, juce::Point<float> to, int keys = 0)
    {
        const auto now = juce::Time::getCurrentTime();
        const auto event = [&] (juce::Point<float> at) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | keys), 0, 0, 0, 0, 0, &c, &c, now, from, now, 1, true); };
        c.mouseDown (event (from));
        c.mouseDrag (event (to));
        c.mouseUp (event (to));
    };
    pull (e.room, e.room.spot (30, 0, 1), e.room.spot (80, 0, 2));
    b.check ("dragging a dot opens the pair and moves it away", std::abs (p.value ("s1open") - 80) < 1 && std::abs (p.value ("s1distance") - 2) < 0.05f && p.value ("s1turn") == 0);
    pull (e.room, e.room.spot (0, 0, 2), e.room.spot (90, 0, 2));
    b.check ("dragging the ring turns the pair", std::abs (p.value ("s1turn") - 90) < 1 && std::abs (p.value ("s1open") - 80) < 1);
    pull (e.height, e.height.spot (170, 0), e.height.spot (170, 45));
    b.check ("dragging in the side view raises it", std::abs (p.value ("s1height") - 45) < 1.5f);
    e.room.home (0);
    b.check ("it can be put back", p.value ("s1turn") == 0 && std::abs (p.value ("s1open") - 30) < 0.01f && p.value ("s1height") == 0);
    b.drawing (e.room);
    b.drawing (e.height);
    b.drawing (e.check);
    b.shapes();
    return b.result();
}
