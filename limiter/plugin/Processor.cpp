#include "Processor.h"
#include "Editor.h"

using namespace openwork::limiter;

namespace
{
juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout all;
    const auto read = [] (const String& t) { return t.trimStart().getFloatValue() * (t.containsIgnoreCase ("s") && ! t.containsIgnoreCase ("ms") ? 1000.0f : 1.0f); };
    const auto number = [&] (const char* id, const char* name, NormalisableRange<float> range, float start, int places, const String& unit)
    {
        all.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, range, start, AudioParameterFloatAttributes()
            .withStringFromValueFunction ([places, unit] (float v, int)
            {
                if (unit == "ms" && v >= 1000) return String (v / 1000, 2) + " s";
                return String (std::abs (v) < 0.005f ? 0.0f : v, unit == "ms" && v >= 10 ? 0 : places) + " " + unit;
            }).withValueFromStringFunction (read)));
    };
    const auto curved = [] (float low, float high, float middle) { NormalisableRange<float> r (low, high); r.setSkewForCentre (middle); return r; };
    StringArray names;
    for (const auto& s : styles) names.add (s.name);
    number ("gain", "Gain", { 0, 30 }, 0, 1, "dB");
    all.add (std::make_unique<AudioParameterChoice> (ParameterID { "style", 1 }, "Style", names, 0));
    number ("look", "Lookahead", curved (0, 5, 1), 0.25f, 2, "ms");
    number ("attack", "Attack", curved (0, 10000, 300), 275, 1, "ms");
    number ("release", "Release", curved (1, 10000, 400), 400, 1, "ms");
    number ("fast", "Link Peaks", { 0, 100 }, 75, 0, "%");
    number ("slow", "Link Recovery", { 0, 100 }, 100, 0, "%");
    number ("ceiling", "Ceiling", { -30, 0 }, -1, 2, "dB");
    all.add (std::make_unique<AudioParameterBool> (ParameterID { "true", 1 }, "True Peak", true));
    all.add (std::make_unique<AudioParameterChoice> (ParameterID { "bits", 1 }, "Dither", StringArray { "Off", "24 bit", "20 bit", "18 bit", "16 bit" }, 0));
    all.add (std::make_unique<AudioParameterBool> (ParameterID { "shaped", 1 }, "Noise Shaping", false));
    all.add (std::make_unique<AudioParameterBool> (ParameterID { "offset", 1 }, "DC Filter", false));
    all.add (std::make_unique<AudioParameterBool> (ParameterID { "unity", 1 }, "Unity Gain", false));
    all.add (std::make_unique<AudioParameterBool> (ParameterID { "removed", 1 }, "Hear Removed", false));
    all.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    return all;
}
}

LimiterProcessor::LimiterProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo()).withOutput ("Output", juce::AudioChannelSet::stereo())),
      tree (*this, &undo, "OpenworkLimiter", layout())
{
    dither[1].seed (0x2545f4914f6cdd1dull);
}

Settings LimiterProcessor::settings() const
{
    Settings s;
    s.gain = value ("gain");
    s.ceiling = value ("ceiling");
    s.look = value ("look");
    s.attack = value ("attack");
    s.release = value ("release");
    s.linkFast = value ("fast") / 100;
    s.linkSlow = value ("slow") / 100;
    s.truePeak = value ("true") > 0.5f;
    s.unity = value ("unity") > 0.5f;
    s.removed = value ("removed") > 0.5f;
    s.style = styles[(size_t) juce::jlimit (0, (int) styles.size() - 1, (int) value ("style"))].style;
    return s;
}

void LimiterProcessor::match()
{
    if (! canMatch()) return;
    auto* gain = tree.getParameter ("gain");
    undo.beginNewTransaction();
    gain->beginChangeGesture();
    gain->setValueNotifyingHost (gain->convertTo0to1 (juce::jlimit (0.0f, 30.0f, value ("gain") + loudnessTarget() - loudnessNow())));
    gain->endChangeGesture();
    restartMeters();
}

void LimiterProcessor::chooseSide (int s)
{
    if (s == chosenSide) return;
    sides[(size_t) chosenSide] = tree.copyState();
    if (auto& other = sides[(size_t) s]; other.isValid())
    {
        auto state = other.createCopy();
        for (int i = 0; i < tree.state.getNumProperties(); ++i)
            if (const auto name = tree.state.getPropertyName (i); name.toString().startsWith ("view_")) state.setProperty (name, tree.state[name], nullptr);
        tree.replaceState (state);
    }
    chosenSide = s;
}

bool LimiterProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return out == l.getMainInputChannelSet() && (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono());
}

void LimiterProcessor::prepareToPlay (double rate, int block)
{
    speed = rate;
    limiter.prepare (rate);
    limiter.set (settings());
    limiter.reset();
    loudness.prepare (rate);
    trace.prepare (rate);
    for (size_t c = 0; c < 2; ++c)
    {
        work[c].assign ((size_t) juce::jmax (1, block), 0);
        dry[c].assign ((size_t) juce::jmax (1, block), 0);
        line[c].assign ((size_t) limiter.latency() + 1, 0);
        watch[c].reset();
        dither[c].reset();
    }
    lastIn = lastOut = {};
    head = 0;
    wet.reset (rate, 0.01);
    wet.setCurrentAndTargetValue (value ("bypass") > 0.5f ? 0 : 1);
    blocker.reset (rate, 0.02);
    blocker.setCurrentAndTargetValue (value ("offset") > 0.5f ? 1 : 0);
    setLatencySamples (limiter.latency());
}

template <typename Sample>
void LimiterProcessor::render (juce::AudioBuffer<Sample>& all)
{
    const juce::ScopedNoDenormals quiet;
    const int channels = juce::jmin (2, all.getNumChannels()), total = all.getNumSamples(), most = (int) work[0].size();
    if (channels == 0 || line[0].empty()) return;
    const auto now = settings();
    limiter.set (now);
    wet.setTargetValue (value ("bypass") > 0.5f ? 0 : 1);
    blocker.setTargetValue (value ("offset") > 0.5f ? 1 : 0);
    constexpr int depths[] { 0, 24, 20, 18, 16 };
    const int bits = depths[juce::jlimit (0, 4, (int) value ("bits"))];
    const bool shaped = value ("shaped") > 0.5f && canShape();
    const double drive = juce::Decibels::decibelsToGain (now.gain), pole = 1 - 2 * juce::MathConstants<double>::pi * 4 / speed;
    std::array<float, 2> top {};
    float between = 0, deep = 0;
    for (int at = 0; at < total; at += most)
    {
        const int n = juce::jmin (most, total - at), room = (int) line[0].size();
        for (int i = 0; i < n; ++i)
        {
            const double block = blocker.getNextValue();
            for (int c = 0; c < channels; ++c)
            {
                const auto k = (size_t) c;
                const double x = all.getReadPointer (c)[at + i];
                line[k][(size_t) head] = x;
                dry[k][(size_t) i] = line[k][(size_t) ((head + 1) % room)];
                lastOut[k] = x - lastIn[k] + pole * lastOut[k];
                lastIn[k] = x;
                work[k][(size_t) i] = x + block * (lastOut[k] - x);
            }
            head = (head + 1) % room;
        }
        double* p[] { work[0].data(), work[1].data() };
        limiter.process (p, channels, n, [&] (int i, double down)
        {
            float in = 0;
            for (int c = 0; c < channels; ++c) in = juce::jmax (in, (float) std::abs (dry[(size_t) c][(size_t) i] * drive));
            float out = 0;
            for (int c = 0; c < channels; ++c) out = juce::jmax (out, (float) std::abs (work[(size_t) c][(size_t) i]));
            trace.add (in, out, (float) down, loudness.recent.load (std::memory_order_relaxed));
            deep = juce::jmax (deep, (float) down);
        });
        for (int i = 0; i < n; ++i)
        {
            const double w = wet.getNextValue();
            for (int c = 0; c < channels; ++c)
            {
                const auto k = (size_t) c;
                double x = w >= 1 ? work[k][(size_t) i] : dry[k][(size_t) i] + w * (work[k][(size_t) i] - dry[k][(size_t) i]);
                if (w >= 1) x = dither[k].next (x, bits, shaped);
                work[k][(size_t) i] = x;
                top[k] = juce::jmax (top[k], (float) std::abs (x));
                between = juce::jmax (between, (float) watch[k].next (x));
            }
        }
        const double* heard[] { work[0].data(), work[1].data() };
        loudness.process (heard, channels, n);
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < n; ++i) all.getWritePointer (c)[at + i] = (Sample) work[(size_t) c][(size_t) i];
    }
    if (channels == 1) top[1] = top[0];
    const auto raise = [] (std::atomic<float>& a, float v) { if (v > a.load (std::memory_order_relaxed)) a.store (v, std::memory_order_relaxed); };
    for (size_t c = 0; c < 2; ++c) raise (peaks[c], top[c]);
    raise (highest, between);
    raise (deepest, deep);
}

void LimiterProcessor::getStateInformation (juce::MemoryBlock& out)
{
    if (auto xml = tree.copyState().createXml()) copyXmlToBinary (*xml, out);
}

void LimiterProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size); xml != nullptr && xml->hasTagName (tree.state.getType())) tree.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* LimiterProcessor::createEditor() { return new LimiterEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LimiterProcessor(); }
