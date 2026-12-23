#include "Editor.h"
#include "Numbers.h"

using namespace openwork::eq;

namespace
{
constexpr double orders[] { 1, 1.5, 2, 2.5, 3, 3.5, 4, 5, 6, 8, 12, 16, brickwall };

juce::String written (float v, int places, const juce::String& unit)
{
    if (unit == "Hz") return v < 1000 ? fixed (v, v < 100 ? 1 : 0) + " Hz" : fixed (v / 1000, 2) + " kHz";
    if (unit == "dB" && std::abs (v) < 0.005f) v = 0;
    return (unit == "dB" && v > 0 ? "+" : "") + fixed (v, places) + (unit.isEmpty() ? "" : " " + unit);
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
            .withStringFromValueFunction ([places, unit] (float v, int) { return written (v, places, unit); }).withValueFromStringFunction ([unit, range] (const String& t) { return typed (t, unit, range); })));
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
            .withStringFromValueFunction ([] (float v, int) { return written (v * MathConstants<float>::sqrt2, 2, ""); }).withValueFromStringFunction ([] (const String& t) { return typed (t, "", { 0.025f, 40 }) / MathConstants<float>::sqrt2; })));
        number (*group, EqProcessor::id (b, EqProcessor::range), name + "Dynamic Range", -30, 30, 0, 0, 2, "dB");
        group->addChild (std::make_unique<AudioParameterFloat> (id (EqProcessor::threshold), name + "Threshold", NormalisableRange<float> (-90, 1), 1.0f, AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return v > 0 ? String ("Auto") : written (v, 1, "dB"); })
            .withValueFromStringFunction ([] (const String& t) { return t.trim().startsWithIgnoreCase ("a") ? 1.0f : jmin (0.0f, typed (t, "dB", { -90, 1 })); })));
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
        group->addChild (std::make_unique<AudioParameterBool> (id (EqProcessor::moving), name + "Dynamics", true));
        all.add (std::move (group));
    }
    all.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-30, 30), 0.0f, AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float v, int) { return written (v, 1, "dB"); }).withValueFromStringFunction ([] (const String& t) { return typed (t, "dB", { -30, 30 }); })));
    all.add (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, "Phase", StringArray { "Zero latency", "Natural phase", "Linear phase" }, 0));
    all.add (std::make_unique<AudioParameterChoice> (ParameterID { "resolution", 1 }, "Linear Phase Resolution", StringArray { "Low", "Medium", "High", "Very high", "Highest" }, 1));
    all.add (std::make_unique<AudioParameterBool> (ParameterID { "auto", 1 }, "Auto Gain", false));
    all.add (std::make_unique<AudioParameterFloat> (ParameterID { "scale", 1 }, "Gain Scale", NormalisableRange<float> (0, 200), 100.0f, AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float v, int) { return String (juce::roundToInt (v)) + " %"; }).withValueFromStringFunction ([] (const String& t) { return typed (t, "%", { 0, 200 }); })));
    all.add (std::make_unique<AudioParameterChoice> (ParameterID { "character", 1 }, "Character", StringArray { "Clean", "Subtle", "Warm" }, 0));
    all.add (std::make_unique<AudioParameterBool> (ParameterID { "invert", 1 }, "Invert Phase", false));
    all.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    return all;
}
std::vector<Preset> factory()
{
    struct Point { float shape, slope, frequency, gain, q, range = 0, threshold = 1; bool spectral = false; };
    const std::vector<std::pair<const char*, std::vector<Point>>> all {
        { "Default", {} },
        { "Rumble off", { { 3, 6, 30, 0, 0.71f } } },
        { "Open the top", { { 2, 0, 9000, 3, 0.71f } } },
        { "Warm and round", { { 1, 2, 160, 2.5f, 0.6f }, { 2, 0, 8000, -2, 0.71f } } },
        { "Clear the mud", { { 3, 2, 28, 0, 0.71f }, { 0, 2, 280, -3, 0.9f }, { 0, 2, 3200, 1.5f, 0.7f } } },
        { "Voice, gentle shape", { { 3, 4, 80, 0, 0.71f }, { 0, 2, 250, -2, 1 }, { 0, 2, 4000, 2, 0.8f }, { 0, 2, 7000, 0, 1.6f, -5, -38 } } },
        { "Tame boomy lows", { { 0, 2, 120, 0, 1.1f, -6, -26 } } },
        { "Soften harshness", { { 0, 2, 3500, 0, 0.6f, -8, -56, true } } },
        { "Resonance control", { { 0, 2, 1200, 0, 0.25f, -9, -60, true } } },
        { "Tilt brighter", { { 7, 0, 900, 1.5f, 0.71f } } },
        { "Tilt darker", { { 7, 0, 900, -1.5f, 0.71f } } }
    };
    using P = EqProcessor;
    std::vector<Preset> list;
    for (const auto& [name, points] : all)
    {
        auto& preset = list.emplace_back (Preset { name, {} });
        for (int b = 0; b < (int) points.size(); ++b)
        {
            const auto& v = points[(size_t) b];
            for (const auto& [field, x] : { std::pair { P::on, 1.0f }, std::pair { P::shape, v.shape }, std::pair { P::slope, v.slope }, std::pair { P::frequency, v.frequency }, std::pair { P::gain, v.gain }, std::pair { P::q, v.q },
                                            std::pair { P::range, v.range }, std::pair { P::threshold, v.threshold }, std::pair { P::spectral, v.spectral ? 1.0f : 0.0f } }) preset.values.push_back ({ P::id (b, field), x });
        }
    }
    return list;
}
}

juce::String EqProcessor::id (int band, Field field)
{
    static const char* names[] { "on", "shape", "place", "slope", "freq", "gain", "q", "range", "threshold", "attack", "release", "ext", "spectral", "density", "sloped", "active", "ranged", "low", "high", "moving" };
    return "b" + juce::String (band + 1) + "_" + names[field];
}

EqProcessor::EqProcessor() : Base ("EQ", layout(), factory(), true)
{
    bandsAre ("b1_", "b2_");
    for (int b = 0; b < maxBands; ++b)
    {
        library.hang ("b" + juce::String (b + 1) + "_", id (b, on));
        for (int f = 0; f < fields; ++f)
        {
            handles[(size_t) b][(size_t) f] = tree.getParameter (id (b, (Field) f));
            values[(size_t) b][(size_t) f] = tree.getRawParameterValue (id (b, (Field) f));
        }
    }
}

int EqProcessor::wantedMode() const
{
    if (linearPhase()) return linearMode + (int) value ("resolution");
    const int base = value ("mode") > 0.5f ? naturalMode : 0;
    for (int i = 0; i < maxBands; ++i)
        if (value (i, spectral) > 0.5f && Spectral::wants (band (i))) return base + spectralMode;
    return base;
}

double EqProcessor::spectralGain (double hz) const
{
    const double at = hz / std::max (1.0, getSampleRate()) * 2 * (spectra.bins() - 1);
    const int low = std::clamp ((int) at, 0, spectra.bins() - 2);
    const double f = std::clamp (at - low, 0.0, 1.0);
    return spectra.shown (low) + f * (spectra.shown (low + 1) - spectra.shown (low));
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
    b.range = value (i, moving) > 0.5f ? value (i, range) * gainScale() : 0;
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

double EqProcessor::gainOut() const { return juce::Decibels::decibelsToGain ((double) value ("output")) * (Base::on ("auto") ? compensation : 1) * (Base::on ("invert") ? -1 : 1); }

void EqProcessor::begin (double rate, int)
{
    engine.prepare (rate);
    spectra.prepare (rate);
    linear.prepare (rate);
    natural.prepare (rate);
    character.prepare (rate);
    hearState = {};
    listenState = {};
    mode = wanted = wantedMode();
    if (mode >= linearMode) linear.choose (mode - linearMode);
    modeFade = 1;
    spectralRan = false;
    for (int i = 0; i < maxBands; ++i) bands[(size_t) i] = band (i);
    compensation = autoGain (bands, rate);
    level.reset (rate, 0.03);
    level.setCurrentAndTargetValue (gainOut());
}

int EqProcessor::update()
{
    bool changed = false;
    for (int i = 0; i < maxBands; ++i)
    {
        const auto b = band (i);
        if (b == bands[(size_t) i]) continue;
        bands[(size_t) i] = b;
        changed = true;
    }
    if (changed) compensation = autoGain (bands, speed);
    for (int i = 0; i < maxBands; ++i) engine.setBand (i, bands[(size_t) i]);
    spectra.setBands (bands);
    linear.setBands (bands);
    natural.setBands (bands);
    level.setTargetValue (gainOut());
    wanted = wantedMode();
    if (wanted != mode && modeFade <= 0)
    {
        mode = wanted;
        engine.reset();
        spectra.reset();
        natural.reset();
        if (mode >= linearMode) linear.choose (mode - linearMode);
    }
    return latencyOf (mode);
}

void EqProcessor::work (const Block& b)
{
    auto *l = b.audio[0], *r = b.audio[1];
    const auto *sl = b.side[0], *sr = b.side[1];
    const int n = b.count;
    if (b.channels == 1) std::copy_n (l, n, r);
    const bool useSpectra = spectra.active();
    if (useSpectra && ! spectralRan && mode >= linearMode) spectra.reset();
    spectralRan = useSpectra;
    if (mode < linearMode)
    {
        engine.process (l, r, n, sl, sr);
        if (mode & spectralMode) spectra.process (l, r, n, sl, sr, true);
        if (mode & naturalMode) natural.process (l, r, n, [this] (int i) { return engine.liveGain (i); });
    }
    else
    {
        engine.sense (l, r, n, sl, sr);
        if (useSpectra) spectra.process (l, r, n, sl, sr, false);
        linear.process (l, r, n, [this] (int i) { return engine.liveGain (i); }, useSpectra ? &spectra : nullptr);
    }
    character.process (l, r, n, pick ("character"));
    for (int i = 0; i < n; ++i)
    {
        const double g = level.getNextValue();
        l[i] *= g;
        r[i] *= g;
    }
}

float EqProcessor::finish (const Block& b)
{
    const int solo = listen.load (std::memory_order_relaxed), overheard = hear.load (std::memory_order_relaxed);
    openwork::SvfCoefficients ear;
    std::array<openwork::SvfCoefficients, 2> keyhole;
    if (solo >= 0)
    {
        const auto& s = bands[(size_t) solo];
        const auto shape = s.shape == Shape::lowShelf || s.shape == Shape::lowCut ? Shape::highCut : s.shape == Shape::highShelf || s.shape == Shape::highCut ? Shape::lowCut : Shape::bandPass;
        ear = openwork::SvfCoefficients::from (design (shape, 2, s.frequency, 0, shape == Shape::bandPass ? std::max (0.5, s.q) : 0.7071, speed).digital[0]);
    }
    if (overheard >= 0) keyhole = senseFilters (bands[(size_t) overheard], speed);
    const double fade = (wanted == mode ? 1 : -1) / (0.008 * speed);
    for (int i = 0; i < b.count; ++i)
    {
        modeFade = std::clamp (modeFade + fade, 0.0, 1.0);
        for (int c = 0; c < b.channels; ++c)
        {
            const auto k = (size_t) c;
            auto& x = b.audio[c][i];
            x *= modeFade;
            if (solo >= 0) x = listenState[k].tick (b.dry[c][i], ear);
            if (overheard < 0) continue;
            const auto& s = bands[(size_t) overheard];
            x = hearState[k][0].tick (s.external ? b.side[c][i] : b.dry[c][i], keyhole[0]);
            if (s.ranged) x = hearState[k][1].tick (x, keyhole[1]);
        }
    }
    return Base::finish (b);
}

juce::AudioProcessorEditor* EqProcessor::createEditor() { return new EqEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new EqProcessor(); }
