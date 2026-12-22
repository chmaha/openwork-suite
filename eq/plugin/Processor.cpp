#include "Processor.h"
#include "Editor.h"

using namespace openwork::eq;

namespace
{
constexpr double orders[] { 1, 1.5, 2, 2.5, 3, 3.5, 4, 5, 6, 8, 12, 16, brickwall };

juce::String show (float v, int places, const juce::String& unit)
{
    if (unit == "Hz") return v < 1000 ? juce::String (v, v < 100 ? 1 : 0) + " Hz" : juce::String (v / 1000, 2) + " kHz";
    if (unit == "dB" && std::abs (v) < 0.005f) v = 0;
    return (unit == "dB" && v > 0 ? "+" : "") + juce::String (v, places) + (unit.isEmpty() ? "" : " " + unit);
}

float read (const juce::String& text)
{
    return text.trimStart().getFloatValue() * (text.containsIgnoreCase ("k") ? 1000.0f : 1.0f);
}

juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout all;
    const auto number = [] (auto& group, const String& id, const String& name, float low, float high, float start, float centre, int places, const String& unit)
    {
        NormalisableRange<float> range (low, high);
        if (centre > 0)
            range = { low, high, [] (float a, float b, float x) { return a * std::pow (b / a, x); }, [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); } };
        group.addChild (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, range, start, AudioParameterFloatAttributes()
            .withStringFromValueFunction ([places, unit] (float v, int) { return show (v, places, unit); }).withValueFromStringFunction (read)));
    };
    for (int b = 0; b < maxBands; ++b)
    {
        const auto name = "Band " + String (b + 1) + " ";
        auto group = std::make_unique<AudioProcessorParameterGroup> ("band" + String (b + 1), name.trim(), "|");
        const auto id = [b] (EqProcessor::Field f) { return ParameterID { EqProcessor::id (b, f), 1 }; };
        group->addChild (std::make_unique<AudioParameterBool> (id (EqProcessor::on), name + "On", false));
        group->addChild (std::make_unique<AudioParameterChoice> (id (EqProcessor::shape), name + "Shape", StringArray { "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch", "Band Pass", "Tilt Shelf", "Flat Tilt", "All Pass" }, 0));
        group->addChild (std::make_unique<AudioParameterChoice> (id (EqProcessor::place), name + "Placement", StringArray { "Stereo", "Left", "Right", "Mid", "Side" }, 0));
        group->addChild (std::make_unique<AudioParameterChoice> (id (EqProcessor::slope), name + "Slope", StringArray { "6 dB/oct", "9 dB/oct", "12 dB/oct", "15 dB/oct", "18 dB/oct", "21 dB/oct", "24 dB/oct", "30 dB/oct", "36 dB/oct", "48 dB/oct", "72 dB/oct", "96 dB/oct", "Brickwall" }, 2));
        number (*group, EqProcessor::id (b, EqProcessor::frequency), name + "Frequency", 10, 20000, 1000, 1, 1, "Hz");
        number (*group, EqProcessor::id (b, EqProcessor::gain), name + "Gain", -30, 30, 0, 0, 2, "dB");
        group->addChild (std::make_unique<AudioParameterFloat> (id (EqProcessor::q), name + "Q", NormalisableRange<float> (0.025f, 40, [] (float a, float z, float x) { return a * std::pow (z / a, x); }, [] (float a, float z, float v) { return std::log (v / a) / std::log (z / a); }), 0.70710678f, AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return show (v * MathConstants<float>::sqrt2, 2, ""); }).withValueFromStringFunction ([] (const String& t) { return read (t) / MathConstants<float>::sqrt2; })));
        number (*group, EqProcessor::id (b, EqProcessor::range), name + "Dynamic Range", -30, 30, 0, 0, 2, "dB");
        group->addChild (std::make_unique<AudioParameterFloat> (id (EqProcessor::threshold), name + "Threshold", NormalisableRange<float> (-90, 1), 1.0f, AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return v > 0 ? String ("Auto") : show (v, 1, "dB"); })
            .withValueFromStringFunction ([] (const String& t) { return t.trim().startsWithIgnoreCase ("a") ? 1.0f : jmin (0.0f, read (t)); })));
        number (*group, EqProcessor::id (b, EqProcessor::attack), name + "Attack", 0, 100, 50, 0, 0, "%");
        number (*group, EqProcessor::id (b, EqProcessor::release), name + "Release", 0, 100, 50, 0, 0, "%");
        group->addChild (std::make_unique<AudioParameterBool> (id (EqProcessor::external), name + "Sidechain", false));
        group->addChild (std::make_unique<AudioParameterBool> (id (EqProcessor::spectral), name + "Spectral", false));
        number (*group, EqProcessor::id (b, EqProcessor::density), name + "Spectral Density", 0, 100, 50, 0, 0, "%");
        group->addChild (std::make_unique<AudioParameterBool> (id (EqProcessor::sloped), name + "Spectral Tilt", false));
        group->addChild (std::make_unique<AudioParameterBool> (id (EqProcessor::active), name + "Active", true));
        group->addChild (std::make_unique<AudioParameterChoice> (id (EqProcessor::ranged), name + "Sidechain Filter", StringArray { "Follow band", "Free" }, 0));
        number (*group, EqProcessor::id (b, EqProcessor::low), name + "Sidechain Low", 10, 20000, 10, 1, 1, "Hz");
        number (*group, EqProcessor::id (b, EqProcessor::high), name + "Sidechain High", 10, 20000, 20000, 1, 1, "Hz");
        all.add (std::move (group));
    }
    all.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-30, 30), 0.0f, AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float v, int) { return show (v, 1, "dB"); }).withValueFromStringFunction (read)));
    all.add (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, "Phase", StringArray { "Zero latency", "Natural phase", "Linear phase" }, 0));
    all.add (std::make_unique<AudioParameterChoice> (ParameterID { "resolution", 1 }, "Linear Phase Resolution", StringArray { "Low", "Medium", "High", "Very high", "Highest" }, 1));
    all.add (std::make_unique<AudioParameterBool> (ParameterID { "auto", 1 }, "Auto Gain", false));
    all.add (std::make_unique<AudioParameterFloat> (ParameterID { "scale", 1 }, "Gain Scale", NormalisableRange<float> (0, 200), 100.0f, AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float v, int) { return String (juce::roundToInt (v)) + " %"; }).withValueFromStringFunction (read)));
    all.add (std::make_unique<AudioParameterChoice> (ParameterID { "character", 1 }, "Character", StringArray { "Clean", "Subtle", "Warm" }, 0));
    all.add (std::make_unique<AudioParameterBool> (ParameterID { "invert", 1 }, "Invert Phase", false));
    all.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    return all;
}
}

juce::String EqProcessor::id (int band, Field field)
{
    static const char* names[] { "on", "shape", "place", "slope", "freq", "gain", "q", "range", "threshold", "attack", "release", "ext", "spectral", "density", "sloped", "active", "ranged", "low", "high" };
    return "b" + juce::String (band + 1) + "_" + names[field];
}

EqProcessor::EqProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo()).withInput ("Sidechain", juce::AudioChannelSet::stereo(), false).withOutput ("Output", juce::AudioChannelSet::stereo())),
      tree (*this, &undo, "OpenworkEQ", layout())
{
    for (int b = 0; b < maxBands; ++b)
        for (int f = 0; f < fields; ++f)
        {
            handles[(size_t) b][(size_t) f] = tree.getParameter (id (b, (Field) f));
            values[(size_t) b][(size_t) f] = tree.getRawParameterValue (id (b, (Field) f));
        }
    listenTo (true);
}

EqProcessor::~EqProcessor()
{
    cancelPendingUpdate();
    listenTo (false);
}

void EqProcessor::listenTo (bool start)
{
    juce::StringArray ids { "mode", "resolution" };
    for (int b = 0; b < maxBands; ++b)
        for (auto f : { on, active, spectral, shape }) ids.add (id (b, f));
    for (const auto& name : ids)
        if (start) tree.addParameterListener (name, this);
        else tree.removeParameterListener (name, this);
}

int EqProcessor::wantedMode() const
{
    if (linearPhase()) return linearMode + (int) *tree.getRawParameterValue ("resolution");
    const int base = *tree.getRawParameterValue ("mode") > 0.5f ? naturalMode : 0;
    for (int i = 0; i < maxBands; ++i)
        if (value (i, spectral) > 0.5f && Spectral::wants (band (i))) return base + spectralMode;
    return base;
}

void EqProcessor::handleAsyncUpdate()
{
    setLatencySamples (latencyOf (wantedMode()));
}

double EqProcessor::spectralGain (double hz) const
{
    const double at = hz / std::max (1.0, getSampleRate()) * 2 * (spectra.bins() - 1);
    const int low = std::clamp ((int) at, 0, spectra.bins() - 2);
    const double f = std::clamp (at - low, 0.0, 1.0);
    return spectra.shown (low) + f * (spectra.shown (low + 1) - spectra.shown (low));
}

void EqProcessor::restore (juce::ValueTree state)
{
    for (int i = state.getNumProperties(); --i >= 0;)
        if (const auto name = state.getPropertyName (i); name.toString().startsWith ("view_")) state.removeProperty (name, nullptr);
    for (int i = 0; i < tree.state.getNumProperties(); ++i)
        if (const auto name = tree.state.getPropertyName (i); name.toString().startsWith ("view_")) state.setProperty (name, tree.state[name], nullptr);
    tree.replaceState (state);
}

void EqProcessor::chooseSide (int s)
{
    if (s == chosenSide) return;
    sides[(size_t) chosenSide] = tree.copyState();
    if (sides[(size_t) s].isValid()) restore (sides[(size_t) s].createCopy());
    chosenSide = s;
}

Band EqProcessor::band (int i) const
{
    Band b;
    b.on = value (i, on) > 0.5f && value (i, active) > 0.5f;
    b.shape = (Shape) (int) value (i, shape);
    b.place = (Place) (int) value (i, place);
    b.order = usableOrder (b.shape, orders[(int) value (i, slope)]);
    b.frequency = value (i, frequency);
    b.gain = value (i, gain) * gainScale();
    b.q = value (i, q);
    b.range = value (i, range) * gainScale();
    b.threshold = value (i, threshold);
    b.automatic = b.threshold > 0;
    b.attack = value (i, attack);
    b.release = value (i, release);
    b.external = value (i, external) > 0.5f;
    b.spectral = value (i, spectral) > 0.5f;
    b.density = value (i, density);
    b.sloped = value (i, sloped) > 0.5f;
    b.ranged = value (i, ranged) > 0.5f;
    b.low = std::min (value (i, low), value (i, high));
    b.high = std::max (value (i, low), value (i, high));
    return b;
}

bool EqProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    const auto side = l.getChannelSet (true, 1);
    return out == l.getMainInputChannelSet() && (side.isDisabled() || side == juce::AudioChannelSet::stereo() || side == juce::AudioChannelSet::mono()) && (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono());
}

void EqProcessor::prepareToPlay (double rate, int block)
{
    engine.prepare (rate);
    spectra.prepare (rate);
    linear.prepare (rate);
    natural.prepare (rate);
    character.prepare (rate);
    hearState = {};
    mode = wantedMode();
    if (mode >= linearMode) linear.choose (mode - linearMode);
    modeFade = 1;
    spectralRan = false;
    for (auto* set : { &wetSignal, &drySignal, &sideSignal })
        for (auto& v : *set) v.assign ((size_t) std::max (1, block), 0);
    for (auto& v : history) v.assign ((size_t) linear.latency (openwork::eq::Linear::resolutions - 1) + 1, 0);
    historyHead = 0;
    for (auto& s : listenState) s = {};
    for (int i = 0; i < maxBands; ++i) bands[(size_t) i] = band (i);
    compensation = autoGain (bands, rate);
    level.reset (rate, 0.03);
    wet.reset (rate, 0.01);
    level.setCurrentAndTargetValue (juce::Decibels::decibelsToGain ((double) *tree.getRawParameterValue ("output")) * (*tree.getRawParameterValue ("auto") > 0.5f ? compensation : 1) * (*tree.getRawParameterValue ("invert") > 0.5f ? -1 : 1));
    wet.setCurrentAndTargetValue (*tree.getRawParameterValue ("bypass") > 0.5f ? 0 : 1);
    setLatencySamples (latencyOf (mode));
}

template <typename Sample>
void EqProcessor::render (juce::AudioBuffer<Sample>& all)
{
    const juce::ScopedNoDenormals quiet;
    auto main = getBusBuffer (all, true, 0);
    auto key = getBusCount (true) > 1 ? getBusBuffer (all, true, 1) : juce::AudioBuffer<Sample>();
    const int channels = main.getNumChannels(), total = all.getNumSamples(), most = (int) wetSignal[0].size();
    if (channels == 0 || history[0].empty()) return;
    const double rate = getSampleRate();

    bool changed = false;
    for (int i = 0; i < maxBands; ++i)
    {
        const auto b = band (i);
        if (b == bands[(size_t) i]) continue;
        bands[(size_t) i] = b;
        changed = true;
    }
    if (changed) compensation = autoGain (bands, rate);
    for (int i = 0; i < maxBands; ++i) engine.setBand (i, bands[(size_t) i]);
    spectra.setBands (bands);
    linear.setBands (bands);
    natural.setBands (bands);
    level.setTargetValue (juce::Decibels::decibelsToGain ((double) *tree.getRawParameterValue ("output")) * (*tree.getRawParameterValue ("auto") > 0.5f ? compensation : 1) * (*tree.getRawParameterValue ("invert") > 0.5f ? -1 : 1));
    wet.setTargetValue (*tree.getRawParameterValue ("bypass") > 0.5f ? 0 : 1);

    const int solo = listen.load (std::memory_order_relaxed);
    openwork::SvfCoefficients ear;
    if (solo >= 0)
    {
        const auto& b = bands[(size_t) solo];
        const auto shape = b.shape == Shape::lowShelf || b.shape == Shape::lowCut ? Shape::highCut : b.shape == Shape::highShelf || b.shape == Shape::highCut ? Shape::lowCut : Shape::bandPass;
        ear = openwork::SvfCoefficients::from (design (shape, 2, b.frequency, 0, shape == Shape::bandPass ? std::max (0.5, b.q) : 0.7071, rate).digital[0]);
    }

    const int overheard = hear.load (std::memory_order_relaxed);
    std::array<openwork::SvfCoefficients, 2> keyhole;
    if (overheard >= 0) keyhole = senseFilters (bands[(size_t) overheard], rate);

    const int wanted = wantedMode();
    std::array<float, 4> top {};
    for (int at = 0; at < total; at += most)
    {
        const int n = std::min (most, total - at);
        auto *l = wetSignal[0].data(), *r = wetSignal[1].data();
        for (size_t c = 0; c < 2; ++c)
        {
            const auto* in = main.getReadPointer (std::min ((int) c, channels - 1)) + at;
            for (int i = 0; i < n; ++i)
            {
                wetSignal[c][(size_t) i] = in[i];
                top[c] = std::max (top[c], (float) std::abs (in[i]));
            }
            if (key.getNumChannels() > 0) std::copy_n (key.getReadPointer (std::min ((int) c, key.getNumChannels() - 1)) + at, n, sideSignal[c].begin());
            else std::fill (sideSignal[c].begin(), sideSignal[c].end(), 0);
        }
        if (wanted != mode && modeFade <= 0)
        {
            mode = wanted;
            engine.reset();
            spectra.reset();
            natural.reset();
            if (mode >= linearMode) linear.choose (mode - linearMode);
        }
        const int late = latencyOf (mode), room = (int) history[0].size();
        for (int i = 0; i < n; ++i)
        {
            for (size_t c = 0; c < 2; ++c)
            {
                history[c][(size_t) historyHead] = wetSignal[c][(size_t) i];
                drySignal[c][(size_t) i] = history[c][(size_t) ((historyHead - late + room) % room)];
            }
            historyHead = (historyHead + 1) % room;
        }
        before.push (drySignal[0].data(), drySignal[1].data(), n);

        const auto *sl = sideSignal[0].data(), *sr = sideSignal[1].data();
        const bool useSpectra = spectra.active();
        if (useSpectra && ! spectralRan && mode >= linearMode) spectra.reset();
        spectralRan = useSpectra;
        if (mode < linearMode)
        {
            engine.process (l, r, n, sl, sr);
            if (mode & spectralMode) spectra.process (l, r, n, sl, sr, true);
            if (mode & naturalMode) natural.process (l, r, n, [this] (int b) { return engine.liveGain (b); });
        }
        else
        {
            engine.sense (l, r, n, sl, sr);
            if (useSpectra) spectra.process (l, r, n, sl, sr, false);
            linear.process (l, r, n, [this] (int b) { return engine.liveGain (b); }, useSpectra ? &spectra : nullptr);
        }

        character.process (l, r, n, (int) *tree.getRawParameterValue ("character"));

        const double fade = (wanted == mode ? 1 : -1) / (0.008 * rate);
        for (int i = 0; i < n; ++i)
        {
            const double g = level.getNextValue(), w = wet.getNextValue();
            modeFade = std::clamp (modeFade + fade, 0.0, 1.0);
            for (size_t c = 0; c < 2; ++c)
            {
                auto& x = wetSignal[c][(size_t) i];
                const double dry = drySignal[c][(size_t) i];
                x = (dry + w * (g * x - dry)) * modeFade;
                if (solo >= 0) x = listenState[c].tick (dry, ear);
                if (overheard >= 0)
                {
                    const auto& b = bands[(size_t) overheard];
                    x = hearState[c][0].tick (b.external ? sideSignal[c][(size_t) i] : dry, keyhole[0]);
                    if (b.ranged) x = hearState[c][1].tick (x, keyhole[1]);
                }
                top[c + 2] = std::max (top[c + 2], (float) std::abs (x));
            }
        }
        for (int c = 0; c < channels; ++c)
        {
            auto* out = main.getWritePointer (c) + at;
            for (int i = 0; i < n; ++i) out[i] = (Sample) wetSignal[(size_t) std::min (c, 1)][(size_t) i];
        }
        after.push (l, r, n);
    }
    for (size_t i = 0; i < 4; ++i)
        if (top[i] > peaks[i].load (std::memory_order_relaxed)) peaks[i].store (top[i], std::memory_order_relaxed);
}

void EqProcessor::getStateInformation (juce::MemoryBlock& out)
{
    if (auto xml = tree.copyState().createXml()) copyXmlToBinary (*xml, out);
}

void EqProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size); xml != nullptr && xml->hasTagName (tree.state.getType())) tree.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* EqProcessor::createEditor() { return new EqEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new EqProcessor(); }
