#include "Editor.h"

using namespace openwork::stereo;

static juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    Controls c;
    const auto place = [&c] (const char* id, const char* name, float start)
    {
        const auto text = [] (float v, int) { const int n = juce::roundToInt (std::abs (v)); return n == 0 ? juce::String ("Middle") : juce::String (n) + (v < 0 ? " L" : " R"); };
        const auto number = [] (const juce::String& t)
        {
            const auto w = t.trim().toLowerCase();
            const float v = w.getFloatValue();
            return w.startsWith ("m") ? 0.0f : w.endsWithChar ('l') ? -std::abs (v) : w.endsWithChar ('r') ? std::abs (v) : v;
        };
        c.all.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (-100, 100), start, juce::AudioParameterFloatAttributes().withStringFromValueFunction (text).withValueFromStringFunction (number)));
    };
    c.number ("gainl", "Left Gain", { -24, 24 }, 0, 1, "dB");
    c.number ("gainr", "Right Gain", { -24, 24 }, 0, 1, "dB");
    place ("panl", "Left Pan", -100);
    place ("panr", "Right Pan", 100);
    c.flag ("flipl", "Reverse Left");
    c.flag ("flipr", "Reverse Right");
    c.flag ("mutel", "Mute Left");
    c.flag ("muter", "Mute Right");
    c.flag ("swap", "Swap Left and Right");
    c.number ("middle", "Middle", { -24, 24 }, 0, 1, "dB");
    c.number ("sides", "Sides", { -24, 24 }, 0, 1, "dB");
    place ("middlepan", "Middle Pan", 0);
    place ("sidesbalance", "Sides Balance", 0);
    c.flag ("mutemiddle", "Mute Middle");
    c.flag ("mutesides", "Mute Sides");
    c.choice ("convert", "Convert", { "Stereo", "To M/S", "From M/S" });
    c.number ("width", "Width", { 0, 200 }, 100, 0, "%");
    c.number ("spread", "Spread", { 0, 100 }, 0, 0, "%");
    c.number ("rotate", "Rotate", { -45, 45 }, 0, 1, juce::String::charToString (0xb0));
    c.number ("delay", "Delay", { -20, 20 }, 0, 2, "ms");
    c.flag ("shares", "Centre and Surroundings");
    c.number ("centre", "Centre", { -12, 12 }, 0, 1, "dB");
    c.number ("around", "Surroundings", { -12, 12 }, 0, 1, "dB");
    c.number ("low", "Mono Below", Controls::curved (20, 500, 100), 20, 0, "Hz", "Off");
    for (int i = 0; i < mostPoints; ++i)
    {
        const auto name = "Point " + juce::String (i + 1) + " ";
        c.flag (StereoProcessor::id (i, "on"), name + "On");
        c.number (StereoProcessor::id (i, "hz"), name + "Frequency", Controls::curved (20, 20000, 640), 1000, 0, "Hz");
        c.number (StereoProcessor::id (i, "width"), name + "Width", { 0, 200 }, 100, 0, "%");
    }
    c.choice ("hear", "Hear", { "Everything", "Mono", "Sides" });
    c.common();
    return std::move (c.all);
}

static std::vector<Preset> factory()
{
    const auto points = [] (std::vector<std::pair<juce::String, float>> v, std::initializer_list<std::pair<float, float>> all)
    {
        int i = 0;
        for (const auto& [hz, width] : all)
        {
            v.push_back ({ StereoProcessor::id (i, "on"), 1.0f });
            v.push_back ({ StereoProcessor::id (i, "hz"), hz });
            v.push_back ({ StereoProcessor::id (i++, "width"), width });
        }
        return v;
    };
    return { { "Default", {} },
             { "Bass in the middle", { { "low", 110 } }, "Mix" },
             { "Wider highs", points ({ { "low", 60 } }, { { 1500, 100 }, { 7000, 140 } }), "Mix" },
             { "Wide but safe in mono", points ({ { "low", 120 } }, { { 300, 100 }, { 1200, 120 }, { 9000, 130 } }), "Mix" },
             { "Room for the voice", points ({}, { { 500, 100 }, { 2000, 70 }, { 6000, 105 } }), "Mix" },
             { "Narrow", { { "width", 60 } }, "Mix" },
             { "Mono sound made wide", { { "spread", 50 }, { "low", 150 } }, "Mix" },
             { "Mono", { { "width", 0 } }, "Repair" },
             { "Swap left and right", { { "swap", 1 } }, "Repair" },
             { "Right side reversed", { { "flipr", 1 } }, "Repair" },
             { "Left side only, in the middle", { { "muter", 1 }, { "panl", 0 } }, "Repair" },
             { "Middle and side microphones", { { "convert", 2 } }, "Recording" },
             { "Less room", { { "shares", 1 }, { "around", -5 } }, "Recording" },
             { "More room", { { "shares", 1 }, { "around", 4 }, { "centre", -1 } }, "Recording" } };
}

StereoProcessor::StereoProcessor() : Base ("Stereo", layout(), factory(), false), juce::Thread ("Openwork width")
{
    for (int i = 0; i < mostPoints; ++i)
        for (int k = 0; k < 3; ++k) spots[(size_t) (3 * i + k)] = tree.getRawParameterValue (id (i, k == 0 ? "on" : k == 1 ? "hz" : "width"));
    startThread();
}

StereoProcessor::~StereoProcessor()
{
    signalThreadShouldExit();
    notify();
    stopThread (5000);
}

StereoProcessor::Plain StereoProcessor::plain() const
{
    Plain p;
    for (size_t i = 0; i < (size_t) mostPoints; ++i)
        if (spots[3 * i]->load() > 0.5f) p.points[(size_t) p.count++] = { spots[3 * i + 1]->load(), std::round (spots[3 * i + 2]->load() * 10) / 1000 };
    const float low = value ("low");
    p.low = low > 20.1f ? low : 0;
    return p;
}

Curve StereoProcessor::curve() const
{
    auto c = plain().whole();
    std::sort (c.points.begin(), c.points.end(), [] (const Point& a, const Point& b) { return a.hz < b.hz; });
    return c;
}

void StereoProcessor::draw (const Curve& c)
{
    for (int i = 0; i < mostPoints; ++i)
    {
        const bool used = i < (int) c.points.size();
        put (id (i, "on"), used ? 1 : 0);
        if (! used) continue;
        put (id (i, "hz"), (float) c.points[(size_t) i].hz);
        put (id (i, "width"), (float) c.points[(size_t) i].width * 100);
    }
}

void StereoProcessor::begin (double rate, int block)
{
    second.assign ((size_t) block, 0);
    m.assign ((size_t) block, 0);
    d = m;
    const auto now = plain();
    auto kernel = shaped (now.whole(), rate);
    const juce::SpinLock::ScopedLockType hold (desk);
    engine.prepare (rate);
    current = now;
    waiting = ready = false;
    made = spent = nullptr;
    asksAt = rate;
    engine.take (std::move (kernel), true);
}

// A new curve is worked out beside the sound, or at once while exporting

void StereoProcessor::change()
{
    const auto now = plain();
    if (isNonRealtime())
    {
        if (now == current || ! engine.takes()) return;
        engine.take (shaped (now.whole(), speed));
        current = now;
        return;
    }
    const juce::SpinLock::ScopedTryLockType hold (desk);
    if (! hold.isLocked()) return;
    if (ready && engine.takes() && spent == nullptr)
    {
        spent = engine.take (std::move (made));
        made = nullptr;
        current = asked;
        ready = false;
    }
    if (! waiting && ! ready && now != current)
    {
        asked = now;
        waiting = true;
        notify();
    }
}

void StereoProcessor::run()
{
    while (! threadShouldExit())
    {
        Plain wish;
        double rate = 0;
        bool go = false;
        {
            Made old;
            const juce::SpinLock::ScopedLockType hold (desk);
            std::swap (old, spent);
            go = waiting;
            wish = asked;
            rate = asksAt;
        }
        if (! go) { juce::Thread::wait (50); continue; }
        auto kernel = shaped (wish.whole(), rate);
        const juce::SpinLock::ScopedLockType hold (desk);
        if (! waiting || asked != wish || asksAt != rate) continue;
        made = std::move (kernel);
        waiting = false;
        ready = true;
    }
}

int StereoProcessor::update()
{
    change();
    Settings s;
    s.gainLeft = value ("gainl");
    s.gainRight = value ("gainr");
    s.panLeft = value ("panl") / 100;
    s.panRight = value ("panr") / 100;
    s.flipLeft = on ("flipl");
    s.flipRight = on ("flipr");
    s.muteLeft = on ("mutel");
    s.muteRight = on ("muter");
    s.swap = on ("swap");
    s.middle = value ("middle");
    s.sides = value ("sides");
    s.middlePan = value ("middlepan") / 100;
    s.sidesBalance = value ("sidesbalance") / 100;
    s.muteMiddle = on ("mutemiddle");
    s.muteSides = on ("mutesides");
    s.convert = (Convert) pick ("convert");
    s.width = value ("width") / 100;
    s.spread = value ("spread") / 100;
    s.turn = value ("rotate") * std::numbers::pi / 180;
    s.delay = std::abs (value ("delay")) < 0.005f ? 0 : value ("delay");
    s.shares = on ("shares");
    s.centre = value ("centre");
    s.around = value ("around");
    s.output = value ("output");
    s.hear = (Hear) pick ("hear");
    engine.want (s);
    return engine.latency();
}

void StereoProcessor::work (const Block& b)
{
    double* left = b.audio[0];
    double* right = b.channels > 1 ? b.audio[1] : second.data();
    if (b.channels < 2) std::copy_n (left, b.count, right);
    engine.process (left, right, b.count, m.data(), d.data());
    if (b.channels < 2) for (int i = 0; i < b.count; ++i) left[i] = 0.5 * (left[i] + right[i]);
    for (int i = 0; i < b.count; ++i) { middles.add (m[(size_t) i]); sideways.add (d[(size_t) i]); }
}

juce::AudioProcessorEditor* StereoProcessor::createEditor() { return new StereoEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new StereoProcessor(); }
