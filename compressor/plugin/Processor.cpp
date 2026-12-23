#include "Processor.h"
#include "Editor.h"

using namespace openwork::compressor;

namespace
{
constexpr double beats[] { 4, 2, 1, 0.5, 0.25 };

juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout all;
    const auto read = [] (const String& t)
    {
        const float v = t.trimStart().getFloatValue();
        if (t.containsIgnoreCase ("khz")) return v * 1000;
        return v * (t.containsIgnoreCase ("s") && ! t.containsIgnoreCase ("ms") ? 1000.0f : 1.0f);
    };
    const auto number = [&] (const char* id, const char* name, NormalisableRange<float> range, float start, int places, const String& unit)
    {
        all.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, range, start, AudioParameterFloatAttributes()
            .withStringFromValueFunction ([places, unit] (float v, int) -> String
            {
                if (unit == ":1") return String (v, v < 10 ? 2 : 0) + ":1";
                if (unit == "ms" && v >= 1000) return String (v / 1000, 2) + " s";
                if (unit == "Hz") return v < 1000 ? String (v, v < 100 ? 1 : 0) + " Hz" : String (v / 1000, 2) + " kHz";
                return String (std::abs (v) < 0.005f ? 0.0f : v, unit == "ms" && v >= 10 ? 0 : places) + (unit.isEmpty() ? "" : " " + unit);
            }).withValueFromStringFunction (read)));
    };
    const auto curved = [] (float low, float high, float middle) { NormalisableRange<float> r (low, high); r.setSkewForCentre (middle); return r; };
    const auto even = [] (float low, float high) { return NormalisableRange<float> (low, high, [] (float a, float b, float x) { return a * std::pow (b / a, x); }, [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); }); };
    const auto flag = [&] (const char* id, const char* name, bool on = false) { all.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, on)); };
    const auto choice = [&] (const char* id, const char* name, StringArray items, int start = 0) { all.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, start)); };
    StringArray names, colours;
    for (const auto& s : styles) names.add (s.name);
    for (const auto* c : openwork::Tone::names) colours.add (c);
    choice ("style", "Style", names);
    number ("threshold", "Threshold", { -60, 0 }, -18, 1, "dB");
    flag ("follow", "Follow Level");
    number ("ratio", "Ratio", even (1, 100), 3, 2, ":1");
    number ("knee", "Knee", { 0, 72 }, 6, 1, "dB");
    number ("range", "Range", { 0, 60 }, 60, 1, "dB");
    number ("attack", "Attack", even (0.005f, 250), 5, 2, "ms");
    number ("hold", "Hold", curved (0, 500, 50), 0, 1, "ms");
    number ("release", "Release", even (10, 2500), 100, 1, "ms");
    flag ("autorelease", "Auto Release");
    number ("look", "Lookahead", curved (0, 20, 3), 0, 2, "ms");
    choice ("source", "Listens To", { "This track", "Sidechain input", "The beat", "MIDI notes" });
    choice ("target", "Works On", { "Stereo", "Mid only", "Side only" });
    number ("link", "Stereo Link", { 0, 100 }, 100, 0, "%");
    number ("side", "Sidechain Level", { -36, 36 }, 0, 1, "dB");
    number ("lowcut", "Sidechain Low Cut", even (10, 2000), 10, 1, "Hz");
    number ("highcut", "Sidechain High Cut", even (500, 22000), 22000, 1, "Hz");
    number ("bellhz", "Sidechain Bell", even (20, 20000), 1000, 1, "Hz");
    number ("bellgain", "Sidechain Bell Gain", { -30, 30 }, 0, 1, "dB");
    number ("bellq", "Sidechain Bell Q", even (0.1f, 20), 1, 2, "");
    flag ("listen", "Hear Sidechain");
    choice ("beat", "Beat Interval", { "4 beats", "2 beats", "1 beat", "1/2 beat", "1/4 beat" }, 2);
    number ("shift", "Beat Shift", { -50, 50 }, 0, 0, "%");
    number ("length", "Beat Length", { 1, 100 }, 10, 0, "%");
    choice ("colour", "Colour", colours);
    number ("drive", "Drive", { -12, 24 }, 0, 1, "dB");
    flag ("first", "Colour First");
    choice ("over", "Oversampling", { "No oversampling", "2x oversampling", "4x oversampling", "8x oversampling" });
    number ("input", "Input", { -36, 36 }, 0, 1, "dB");
    number ("depth", "Depth", { 0, 200 }, 100, 0, "%");
    number ("makeup", "Makeup", { -36, 36 }, 0, 1, "dB");
    flag ("autogain", "Auto Gain");
    number ("mix", "Mix", { 0, 100 }, 100, 0, "%");
    number ("output", "Output", { -36, 36 }, 0, 1, "dB");
    flag ("removed", "Hear Removed");
    flag ("bypass", "Bypass");
    return all;
}
}

CompressorProcessor::CompressorProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo()).withInput ("Sidechain", juce::AudioChannelSet::stereo(), false).withOutput ("Output", juce::AudioChannelSet::stereo())),
      tree (*this, &undo, "OpenworkCompressor", layout()) {}

Settings CompressorProcessor::settings() const
{
    Settings s;
    const auto on = [this] (const char* id) { return value (id) > 0.5f; };
    s.style = styles[(size_t) juce::jlimit (0, (int) styles.size() - 1, (int) value ("style"))].style;
    s.threshold = value ("threshold");
    s.follow = on ("follow") && value ("source") < 1.5f;
    s.ratio = value ("ratio");
    s.knee = value ("knee");
    s.range = value ("range");
    s.attack = value ("attack");
    s.hold = value ("hold");
    s.release = value ("release");
    s.autoRelease = on ("autorelease");
    s.look = value ("look");
    s.target = (Target) juce::jlimit (0, 2, (int) value ("target"));
    s.link = value ("link") / 100;
    s.side = value ("side");
    s.filtered = value ("source") < 1.5f;
    s.lowCut = value ("lowcut");
    s.highCut = value ("highcut");
    s.bellHz = value ("bellhz");
    s.bellGain = value ("bellgain");
    s.bellQ = value ("bellq");
    s.listen = on ("listen");
    s.colour = (int) value ("colour");
    s.drive = value ("drive");
    s.colourFirst = on ("first");
    s.oversample = (int) value ("over");
    s.input = value ("input");
    s.depth = value ("depth") / 100;
    s.makeup = value ("makeup");
    s.autoGain = on ("autogain");
    s.mix = value ("mix") / 100;
    s.output = value ("output");
    s.removed = on ("removed");
    return s;
}

void CompressorProcessor::match()
{
    if (! canMatch()) return;
    auto* p = tree.getParameter ("output");
    undo.beginNewTransaction();
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->convertTo0to1 (juce::jlimit (-36.0f, 36.0f, value ("output") - difference())));
    p->endChangeGesture();
    restartMeters();
}

void CompressorProcessor::chooseSide (int s)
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

bool CompressorProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto fits = [] (const juce::AudioChannelSet& s) { return s == juce::AudioChannelSet::stereo() || s == juce::AudioChannelSet::mono(); };
    if (! fits (l.getMainOutputChannelSet()) || l.getMainOutputChannelSet() != l.getMainInputChannelSet()) return false;
    return l.inputBuses.size() < 2 || l.inputBuses[1].isDisabled() || fits (l.inputBuses[1]);
}

void CompressorProcessor::prepareToPlay (double rate, int block)
{
    speed = rate;
    const auto room = (size_t) juce::jmax (1, block);
    for (auto* all : { &work, &dry, &key })
        for (auto& v : *all) v.assign (room, 0);
    level.assign (room, 0);
    for (auto& v : line) v.assign ((size_t) juce::nextPowerOfTwo ((int) (0.021 * rate) + 16), 0);
    compressor.set (settings());
    compressor.prepare (rate);
    loudIn.prepare (rate);
    loudOut.prepare (rate);
    trace.prepare (rate);
    held = {};
    loudest = 0;
    head = 0;
    wet.reset (rate, 0.01);
    wet.setCurrentAndTargetValue (value ("bypass") > 0.5f ? 0 : 1);
    wanted = compressor.latency();
    setLatencySamples (wanted);
}

template <typename Sample>
void CompressorProcessor::render (juce::AudioBuffer<Sample>& all, juce::MidiBuffer& midi)
{
    const juce::ScopedNoDenormals quiet;
    auto main = getBusBuffer (all, true, 0);
    const auto outside = getBusCount (true) > 1 ? getBusBuffer (all, true, 1) : juce::AudioBuffer<Sample>();
    const int channels = juce::jmin (2, main.getNumChannels()), total = main.getNumSamples(), most = (int) work[0].size(), mask = (int) line[0].size() - 1;
    if (channels == 0 || mask < 1) return;
    const auto s = settings();
    compressor.set (s);
    const int late = compressor.latency(), source = (int) value ("source");
    if (wanted.exchange (late) != late) triggerAsyncUpdate();
    wet.setTargetValue (value ("bypass") > 0.5f ? 0 : 1);

    double beatAt = 0, beatStep = 0;
    if (auto* playhead = getPlayHead(); source == beat && playhead != nullptr)
        if (const auto at = playhead->getPosition(); at.hasValue() && at->getIsPlaying() && at->getPpqPosition().hasValue())
        {
            const double each = beats[juce::jlimit (0, 4, (int) value ("beat"))];
            beatAt = *at->getPpqPosition() / each - value ("shift") / 100;
            beatStep = at->getBpm().orFallback (120) / 60 / speed / each;
        }
    const double length = value ("length") / 100;
    auto note = midi.cbegin();
    std::array<float, 4> top {};
    float deep = 0;
    for (int at = 0; at < total; at += most)
    {
        const int n = juce::jmin (most, total - at);
        for (int i = 0; i < n; ++i)
        {
            double trigger = 0;
            if (source == beat && beatStep > 0) trigger = (beatAt + beatStep * (at + i)) - std::floor (beatAt + beatStep * (at + i)) < length ? 1 : 0;
            if (source == notes)
            {
                for (; note != midi.cend() && (*note).samplePosition <= at + i; ++note)
                {
                    const auto m = (*note).getMessage();
                    if (m.isNoteOn()) held[(size_t) m.getNoteNumber()] = m.getFloatVelocity();
                    else if (m.isNoteOff()) held[(size_t) m.getNoteNumber()] = 0;
                    else if (m.isAllNotesOff() || m.isAllSoundOff()) held = {};
                    loudest = *std::max_element (held.begin(), held.end());
                }
                trigger = loudest;
            }
            for (int c = 0; c < channels; ++c)
            {
                const auto k = (size_t) c;
                const double x = main.getReadPointer (c)[at + i];
                work[k][(size_t) i] = x;
                line[k][(size_t) (head & mask)] = x;
                dry[k][(size_t) i] = line[k][(size_t) ((head - late) & mask)];
                top[k] = juce::jmax (top[k], (float) std::abs (x));
                key[k][(size_t) i] = source == own ? x : source == input ? (outside.getNumChannels() > 0 ? (double) outside.getReadPointer (juce::jmin (c, outside.getNumChannels() - 1))[at + i] : 0) : trigger;
            }
            ++head;
        }
        const double* cleared[] { dry[0].data(), dry[1].data() };
        loudIn.process (cleared, channels, n);
        double* p[] { work[0].data(), work[1].data() };
        const double* k[] { key[0].data(), key[1].data() };
        Compressor::Seen last;
        compressor.process (p, k, channels, n, [&] (int i, const Compressor::Seen& seen)
        {
            level[(size_t) i] = seen.down;
            last.level = juce::jmax (last.level, seen.level);
            last.down = seen.down;
            if (std::abs (seen.down) > std::abs (deep)) deep = (float) seen.down;
        });
        for (int i = 0; i < n; ++i)
        {
            const double w = wet.getNextValue();
            float in = 0, out = 0;
            for (int c = 0; c < channels; ++c)
            {
                const auto q = (size_t) c;
                const double x = w >= 1 ? work[q][(size_t) i] : dry[q][(size_t) i] + w * (work[q][(size_t) i] - dry[q][(size_t) i]);
                work[q][(size_t) i] = x;
                in = juce::jmax (in, (float) std::abs (dry[q][(size_t) i]));
                out = juce::jmax (out, (float) std::abs (x));
                top[2 + q] = juce::jmax (top[2 + q], (float) std::abs (x));
            }
            trace.add (in, out, (float) level[(size_t) i], -100);
        }
        loudOut.process (p, channels, n);
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < n; ++i) main.getWritePointer (c)[at + i] = (Sample) work[(size_t) c][(size_t) i];
        const float old = heard.load (std::memory_order_relaxed);
        heard.store (juce::jmax ((float) last.level, old - (float) (60.0 * n / speed)), std::memory_order_relaxed);
        now.store ((float) last.down, std::memory_order_relaxed);
    }
    if (channels == 1) { top[1] = top[0]; top[3] = top[2]; }
    threshold.store ((float) compressor.effectiveThreshold(), std::memory_order_relaxed);
    for (size_t c = 0; c < 4; ++c)
        if (top[c] > peaks[c].load (std::memory_order_relaxed)) peaks[c].store (top[c], std::memory_order_relaxed);
    if (std::abs (deep) > std::abs (deepest.load (std::memory_order_relaxed))) deepest.store (deep, std::memory_order_relaxed);
    midi.clear();
}

void CompressorProcessor::getStateInformation (juce::MemoryBlock& out)
{
    if (auto xml = tree.copyState().createXml()) copyXmlToBinary (*xml, out);
}

void CompressorProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size); xml != nullptr && xml->hasTagName (tree.state.getType())) tree.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* CompressorProcessor::createEditor() { return new CompressorEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CompressorProcessor(); }
