#include "Base.h"

// Controls

Controls::Range Controls::curved (float low, float high, float middle) { Range r (low, high); r.setSkewForCentre (middle); return r; }
Controls::Range Controls::even (float low, float high) { return Range (low, high, [] (float a, float b, float x) { return a * std::pow (b / a, x); }, [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); }); }

juce::String Controls::write (float v, int places, const juce::String& unit)
{
    using juce::String;
    if (unit == ":1") return String (v, v < 10 ? 2 : 0) + ":1";
    if (unit == "ms" && v >= 1000) return String (v / 1000, 2) + " s";
    if (unit == "Hz") return v < 1000 ? String (v, v < 10 ? 2 : v < 100 ? 1 : 0) + " Hz" : String (v / 1000, 2) + " kHz";
    return String (std::abs (v) < 0.005f ? 0.0f : v, unit == "ms" && v >= 10 ? 0 : places) + (unit.isEmpty() ? "" : " " + unit);
}

float Controls::read (const juce::String& t)
{
    const float v = t.trimStart().getFloatValue();
    if (t.containsIgnoreCase ("khz")) return v * 1000;
    return v * (t.trimEnd().endsWithIgnoreCase ("s") && ! t.containsIgnoreCase ("ms") ? 1000.0f : 1.0f);
}

void Controls::number (const juce::String& id, const juce::String& name, Range range, float start, int places, const juce::String& unit)
{
    all.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, range, start, juce::AudioParameterFloatAttributes().withStringFromValueFunction ([places, unit] (float v, int) { return write (v, places, unit); }).withValueFromStringFunction (read)));
}

void Controls::flag (const juce::String& id, const juce::String& name, bool start) { all.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, start)); }
void Controls::choice (const juce::String& id, const juce::String& name, juce::StringArray items, int start) { all.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, start)); }

void Controls::common()
{
    number ("output", "Output", { -36, 36 }, 0, 1, "dB");
    flag ("bypass", "Bypass");
}

// Processor

juce::AudioProcessor::BusesProperties Base::buses (Uses u)
{
    auto b = BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo());
    if (u.side) b = b.withInput ("Sidechain", juce::AudioChannelSet::stereo(), false);
    return b.withOutput ("Output", juce::AudioChannelSet::stereo());
}

Base::Base (juce::String p, juce::AudioProcessorValueTreeState::ParameterLayout layout, Uses u)
    : AudioProcessor (buses (u)), product (std::move (p)), tree (*this, &undo, juce::Identifier ("Openwork" + product.removeCharacters (" -")), std::move (layout)), uses (u) {}

void Base::put (const juce::String& id, float v)
{
    auto* p = tree.getParameter (id);
    p->setValueNotifyingHost (p->convertTo0to1 (v));
}

void Base::match()
{
    if (! canMatch()) return;
    auto* p = tree.getParameter ("output");
    undo.beginNewTransaction();
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->convertTo0to1 (juce::jlimit (-36.0f, 36.0f, value ("output") - difference())));
    p->endChangeGesture();
    restartMeters();
}

void Base::chooseSide (int s)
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

bool Base::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto fits = [] (const juce::AudioChannelSet& s) { return s == juce::AudioChannelSet::stereo() || s == juce::AudioChannelSet::mono(); };
    if (! fits (l.getMainOutputChannelSet()) || l.getMainOutputChannelSet() != l.getMainInputChannelSet()) return false;
    return l.inputBuses.size() < 2 || l.inputBuses[1].isDisabled() || fits (l.inputBuses[1]);
}

void Base::prepareToPlay (double rate, int block)
{
    speed = rate;
    const auto room = (size_t) juce::jmax (1, block);
    for (auto* all : { &main, &dry, &key })
        for (auto& v : *all) v.assign (room, 0);
    level.assign (room, 0);
    extra.assign (room, 0);
    begin (rate, (int) room);
    const int late = update();
    for (auto& v : line) v.assign ((size_t) juce::nextPowerOfTwo (juce::jmax (late, (int) (0.1 * rate)) + 16), 0);
    loudIn.prepare (rate);
    loudOut.prepare (rate);
    trace.prepare (rate);
    head = 0;
    wet.reset (rate, 0.01);
    wet.setCurrentAndTargetValue (on ("bypass") ? 0 : 1);
    wanted = late;
    setLatencySamples (late);
}

template <typename Sample>
void Base::render (juce::AudioBuffer<Sample>& all, juce::MidiBuffer& midi)
{
    const juce::ScopedNoDenormals quiet;
    auto audio = getBusBuffer (all, true, 0);
    const auto outside = getBusCount (true) > 1 ? getBusBuffer (all, true, 1) : juce::AudioBuffer<Sample>();
    const int channels = juce::jmin (2, audio.getNumChannels()), total = audio.getNumSamples(), most = (int) main[0].size(), mask = (int) line[0].size() - 1;
    if (channels == 0 || mask < 1) return;
    const int late = juce::jmin (update(), mask);
    if (wanted.exchange (late) != late) triggerAsyncUpdate();
    wet.setTargetValue (on ("bypass") ? 0 : 1);
    Clock clock;
    if (auto* playhead = getPlayHead())
        if (const auto at = playhead->getPosition())
        {
            clock.tempo = at->getBpm().orFallback (120);
            clock.running = at->getIsPlaying() && at->getPpqPosition().hasValue();
            clock.beat = at->getPpqPosition().orFallback (0);
        }
    if (! (clock.tempo > 1)) clock.tempo = 120;
    clock.step = clock.tempo / 60 / speed;
    std::array<float, 4> top {};
    float deep = 0;
    for (int at = 0; at < total; at += most)
    {
        const int n = juce::jmin (most, total - at);
        for (int i = 0; i < n; ++i, ++head)
            for (int c = 0; c < channels; ++c)
            {
                const auto k = (size_t) c;
                const double x = audio.getReadPointer (c)[at + i];
                main[k][(size_t) i] = x;
                line[k][(size_t) (head & mask)] = x;
                dry[k][(size_t) i] = line[k][(size_t) ((head - late) & mask)];
                top[k] = juce::jmax (top[k], (float) std::abs (x));
                key[k][(size_t) i] = outside.getNumChannels() > 0 ? (double) outside.getReadPointer (juce::jmin (c, outside.getNumChannels() - 1))[at + i] : 0;
            }
        const double* clean[] { dry[0].data(), dry[1].data() };
        loudIn.process (clean, channels, n);
        double* p[] { main[0].data(), main[1].data() };
        const double* k[] { key[0].data(), key[1].data() };
        std::fill_n (level.begin(), n, 0.0);
        std::fill_n (extra.begin(), n, 0.0);
        work ({ p, k, channels, n, level.data(), extra.data(), midi, at, clock });
        clock.beat += clock.step * n;
        for (int i = 0; i < n; ++i)
        {
            const auto q = (size_t) i;
            const double w = wet.getNextValue();
            float in = 0, out = 0, sumIn = 0, sumOut = 0;
            for (int c = 0; c < channels; ++c)
            {
                const auto m = (size_t) c;
                const double d = dry[m][q], x = w >= 1 ? main[m][q] : w <= 0 ? d : d + w * (main[m][q] - d);
                main[m][q] = x;
                in = juce::jmax (in, (float) std::abs (d));
                out = juce::jmax (out, (float) std::abs (x));
                sumIn += (float) d / (float) channels;
                sumOut += (float) x / (float) channels;
                top[2 + m] = juce::jmax (top[2 + m], (float) std::abs (x));
                audio.getWritePointer (c)[at + i] = (Sample) x;
            }
            if (std::abs (level[q]) > std::abs (deep)) deep = (float) level[q];
            trace.add (in, out, (float) level[q], (float) extra[q]);
            before.add (sumIn);
            after.add (sumOut);
        }
        loudOut.process (p, channels, n);
        now.store ((float) level[(size_t) (n - 1)], std::memory_order_relaxed);
    }
    if (channels == 1) { top[1] = top[0]; top[3] = top[2]; }
    for (size_t c = 0; c < 4; ++c)
        if (top[c] > peaks[c].load (std::memory_order_relaxed)) peaks[c].store (top[c], std::memory_order_relaxed);
    if (std::abs (deep) > std::abs (deepest.load (std::memory_order_relaxed))) deepest.store (deep, std::memory_order_relaxed);
    midi.clear();
}

void Base::getStateInformation (juce::MemoryBlock& out)
{
    if (auto xml = tree.copyState().createXml()) copyXmlToBinary (*xml, out);
}

void Base::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size); xml != nullptr && xml->hasTagName (tree.state.getType())) tree.replaceState (juce::ValueTree::fromXml (*xml));
}
