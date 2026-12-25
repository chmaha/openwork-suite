#include "Editor.h"
#include "Numbers.h"

using namespace openwork::eq;

namespace
{
constexpr float silence = -72;

float slopeAt (float x)
{
    const float at = juce::jlimit (0.0f, 1.0f, x) * (float) (slopes.size() - 1);
    const auto i = (size_t) std::min ((int) at, (int) slopes.size() - 2);
    return slopes[i] + (at - (float) i) * (slopes[i + 1] - slopes[i]);
}

float slopePlace (float v)
{
    size_t i = 0;
    while (i + 2 < slopes.size() && v > slopes[i + 1]) ++i;
    return ((float) i + (v - slopes[i]) / (slopes[i + 1] - slopes[i])) / (float) (slopes.size() - 1);
}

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
        group->addChild (std::make_unique<AudioParameterFloat> (id (EqProcessor::slope), name + "Slope", NormalisableRange<float> (0, 100, [] (float, float, float x) { return slopeAt (x); }, [] (float, float, float v) { return slopePlace (v); },
            [] (float, float, float v) { return v > 96.5f ? 100.0f : jlimit (0.0f, 96.0f, std::round (v * 10) / 10); }), 12.0f, AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return EqProcessor::slopeText (v); }).withValueFromStringFunction ([] (const String& t) { return t.trim().startsWithIgnoreCase ("b") ? 100.0f : jlimit (0.0f, 96.0f, t.trim().replaceCharacter (',', '.').getFloatValue()); })));
        number (*group, EqProcessor::id (b, EqProcessor::frequency), name + "Frequency", 10, 30000, 1000, 1, 1, "Hz");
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
        group->addChild (std::make_unique<AudioParameterBool> (id (EqProcessor::linked), name + "Linked Gain and Q", false));
        group->addChild (std::make_unique<AudioParameterBool> (id (EqProcessor::crossed), name + "Hears Opposite Part", false));
        all.add (std::move (group));
    }
    all.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (silence, 36, [] (float, float, float x) { return x < 0.5f ? silence * square (1 - 2 * x) : 36 * (2 * x - 1); }, [] (float, float, float v) { return v < 0 ? (1 - std::sqrt (v / silence)) / 2 : (1 + v / 36) / 2; }), 0.0f, AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float v, int) { return v <= silence + 0.05f ? String ("-inf dB") : written (v, 1, "dB"); })
        .withValueFromStringFunction ([] (const String& t) { return t.containsIgnoreCase ("inf") ? silence : jlimit (silence, 36.0f, typed (t, "dB", { silence, 36 })); })));
    all.add (std::make_unique<AudioParameterFloat> (ParameterID { "pan", 1 }, "Pan", NormalisableRange<float> (-100, 100), 0.0f, AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; }).withValueFromStringFunction ([] (const String& t) { return typed (t, "%", { -100, 100 }); })));
    all.add (std::make_unique<AudioParameterBool> (ParameterID { "panside", 1 }, "Pan Mid/Side", false));
    all.add (std::make_unique<AudioParameterFloat> (ParameterID { "lowmono", 1 }, "Low Mono", NormalisableRange<float> (19, 500, [] (float a, float z, float x) { return a * std::pow (z / a, x); }, [] (float a, float z, float v) { return std::log (v / a) / std::log (z / a); },
        [] (float, float, float v) { return v < 20 ? 19.0f : jlimit (20.0f, 500.0f, std::round (v)); }), 19.0f, AudioParameterFloatAttributes()
        .withStringFromValueFunction ([] (float v, int) { return v < 20 ? String ("Off") : String (roundToInt (v)) + " Hz"; }).withValueFromStringFunction ([] (const String& t) { return t.containsIgnoreCase ("off") ? 19.0f : typed (t, "Hz", { 19, 500 }); })));
    all.add (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, "Phase", StringArray { "Zero latency", "Natural phase", "Linear phase" }, 0));
    all.add (std::make_unique<AudioParameterChoice> (ParameterID { "resolution", 1 }, "Resolution", StringArray { "Low", "Medium", "High", "Very high", "Highest" }, 1));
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
        { "Rumble off", { { 3, 24, 30, 0, 0.71f } } },
        { "Open the top", { { 2, 6, 9000, 3, 0.71f } } },
        { "Warm and round", { { 1, 12, 160, 2.5f, 0.6f }, { 2, 6, 8000, -2, 0.71f } } },
        { "Clear the mud", { { 3, 12, 28, 0, 0.71f }, { 0, 12, 280, -3, 0.9f }, { 0, 12, 3200, 1.5f, 0.7f } } },
        { "Voice, gentle shape", { { 3, 18, 80, 0, 0.71f }, { 0, 12, 250, -2, 1 }, { 0, 12, 4000, 2, 0.8f }, { 0, 12, 7000, 0, 1.6f, -5, -38 } } },
        { "Tame boomy lows", { { 0, 12, 120, 0, 1.1f, -6, -26 } } },
        { "Soften harshness", { { 0, 12, 3500, 0, 0.6f, -8, -56, true } } },
        { "Resonance control", { { 0, 12, 1200, 0, 0.25f, -9, -60, true } } },
        { "Tilt brighter", { { 7, 6, 900, 1.5f, 0.71f } } },
        { "Tilt darker", { { 7, 6, 900, -1.5f, 0.71f } } },
        { "Fuller at low volume", { { 1, 12, 68, 5.8f, 0.3f }, { 0, 12, 159, 1.7f, 0.36f }, { 2, 12, 12000, 3.7f, 0.84f } } },
        { "Leaner at high volume", { { 1, 12, 68, -5.8f, 0.3f }, { 0, 12, 159, -1.7f, 0.36f }, { 2, 12, 12000, -3.7f, 0.84f } } }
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
    static const char* names[] { "on", "shape", "place", "slope", "freq", "gain", "q", "range", "threshold", "attack", "release", "ext", "spectral", "density", "sloped", "active", "ranged", "low", "high", "moving", "linked", "crossed" };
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

juce::String EqProcessor::slopeText (double slope)
{
    if (slope > 96.5) return "Brickwall";
    const double tenth = std::round (slope * 10) / 10;
    return fixed (tenth, tenth == std::round (tenth) ? 0 : 1) + " dB/oct";
}

bool EqProcessor::usesSpectra() const
{
    for (int i = 0; i < maxBands; ++i)
        if (value (i, spectral) > 0.5f && Spectral::wants (band (i))) return true;
    return false;
}

int EqProcessor::wantedMode() const
{
    const int fine = (int) value ("resolution") << 4;
    if (linearPhase()) return linearMode | fine;
    const int base = value ("mode") > 0.5f ? naturalMode : 0;
    return usesSpectra() ? base | spectralMode | std::min (fine, (Spectral::resolutions - 1) << 4) : base;
}

void EqProcessor::choose (int m)
{
    mode = m;
    if (mode & (spectralMode | linearMode)) spectra.choose (std::min (resolutionOf (mode), Spectral::resolutions - 1));
    if (mode & linearMode) linear.choose (resolutionOf (mode));
}

double EqProcessor::spectralGain (double hz) const
{
    const double at = hz / std::max (1.0, getSampleRate()) * 2 * (spectra.bins() - 1);
    const int low = std::clamp ((int) at, 0, spectra.bins() - 2);
    const double f = std::clamp (at - low, 0.0, 1.0);
    return spectra.shown (low) + f * (spectra.shown (low + 1) - spectra.shown (low));
}

void EqProcessor::attempt (int i, const Band* b)
{
    auto& t = trials[(size_t) i];
    if (b != nullptr)
    {
        t.shape = (int) b->shape;
        t.order = (float) b->order;
        t.frequency = (float) b->frequency;
        t.gain = (float) b->gain;
        t.q = (float) b->q;
        t.range = (float) b->range;
        t.automatic = b->automatic;
    }
    t.on = b != nullptr;
}

Band EqProcessor::band (int i) const
{
    Band b;
    if (attempting (i))
    {
        const auto& t = trials[(size_t) i];
        b.on = true;
        b.shape = (Shape) t.shape.load();
        b.order = t.order;
        b.frequency = t.frequency;
        b.gain = t.gain;
        b.q = t.q;
        b.range = t.range;
        b.automatic = t.automatic;
        return b;
    }
    b.on = value (i, on) > 0.5f && value (i, active) > 0.5f;
    b.shape = (Shape) (int) value (i, shape);
    b.place = (Place) (int) value (i, place);
    if (mono())
    {
        b.on = b.on && b.place != Place::right && b.place != Place::side;
        b.place = Place::stereo;
    }
    b.order = usableOrder (b.shape, value (i, slope) / 6);
    b.frequency = value (i, frequency);
    b.gain = value (i, gain) * gainScale();
    b.q = value (i, q);
    b.range = value (i, moving) > 0.5f ? value (i, range) * gainScale() : 0;
    if (b.shape == Shape::bell && value (i, linked) > 0.5f) b.q = linkedQ (b.q, std::max (std::abs (b.gain), std::abs (b.gain + b.range)));
    b.threshold = value (i, threshold);
    b.automatic = b.threshold > 0;
    b.attack = value (i, attack);
    b.release = value (i, release);
    b.external = value (i, external) > 0.5f;
    b.spectral = value (i, spectral) > 0.5f;
    b.density = value (i, density);
    b.sloped = value (i, sloped) > 0.5f;
    b.crossed = value (i, crossed) > 0.5f && b.place != Place::stereo;
    b.ranged = value (i, ranged) > 0.5f;
    b.low = std::min (value (i, low), value (i, high));
    b.high = std::max (value (i, low), value (i, high));
    return b;
}

std::array<double, 3> EqProcessor::gainsOut() const
{
    const double all = juce::Decibels::decibelsToGain ((double) value ("output"), (double) silence) * (Base::on ("auto") ? compensation : 1) * (Base::on ("invert") ? -1 : 1);
    const double pan = mono() ? 0 : value ("pan") / 100, a = all * std::min (1.0, 1 - pan), b = all * std::min (1.0, 1 + pan);
    if (Base::on ("panside")) return { (a + b) / 2, (a + b) / 2, (a - b) / 2 };
    return { a, b, 0 };
}

void EqProcessor::begin (double rate, int)
{
    engine.prepare (rate);
    spectra.prepare (rate);
    linear.prepare (rate);
    natural.prepare (rate);
    lowMono.prepare (rate);
    character.prepare (rate);
    hearState = {};
    listenState = {};
    wanted = wantedMode();
    choose (wanted);
    modeFade = 1;
    spectralRan = false;
    for (int i = 0; i < maxBands; ++i) bands[(size_t) i] = band (i);
    compensation = autoGain (bands, rate);
    change.reset (rate, 0.02);
    change.setCurrentAndTargetValue (onlyChange ? 1 : 0);
    const auto gains = gainsOut();
    for (size_t i = 0; i < 3; ++i)
    {
        level[i].reset (rate, 0.03);
        level[i].setCurrentAndTargetValue (gains[i]);
    }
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
    linear.setLowMono (lowMonoAt());
    const auto gains = gainsOut();
    for (size_t i = 0; i < 3; ++i) level[i].setTargetValue (gains[i]);
    wanted = wantedMode();
    if (wanted != mode && modeFade <= 0)
    {
        choose (wanted);
        spectra.setBands (bands);
        engine.reset();
        spectra.reset();
        natural.reset();
        lowMono.reset();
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
    if (useSpectra && ! spectralRan && (mode & linearMode)) spectra.reset();
    spectralRan = useSpectra;
    if (! (mode & linearMode))
    {
        engine.process (l, r, n, sl, sr);
        if (mode & spectralMode) spectra.process (l, r, n, sl, sr, true);
        if (mode & naturalMode) natural.process (l, r, n, [this] (int i) { return engine.liveGain (i); });
        lowMono.process (l, r, n, lowMonoAt());
    }
    else
    {
        engine.sense (l, r, n, sl, sr);
        if (useSpectra) spectra.process (l, r, n, sl, sr, false);
        linear.process (l, r, n, [this] (int i) { return engine.liveGain (i); }, useSpectra ? &spectra : nullptr);
    }
    change.setTargetValue (onlyChange ? 1 : 0);
    if (change.isSmoothing() || onlyChange)
        for (int i = 0; i < n; ++i)
        {
            const double part = change.getNextValue();
            l[i] -= part * b.dry[0][i];
            r[i] -= part * b.dry[b.channels - 1][i];
        }
    character.process (l, r, n, pick ("character"));
    for (int i = 0; i < n; ++i)
    {
        const double a = level[0].getNextValue(), c = level[1].getNextValue(), x = level[2].getNextValue(), left = l[i], right = r[i];
        l[i] = a * left + x * right;
        r[i] = x * left + c * right;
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
    const float sought = probe.load (std::memory_order_relaxed);
    if (sought > 0) ear = openwork::SvfCoefficients::from (design (Shape::bandPass, 2, sought, 0, 9, speed).digital[0]);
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
            if (solo >= 0 || sought > 0) x = listenState[k].tick (b.dry[c][i], ear);
            if (overheard < 0) continue;
            const auto& s = bands[(size_t) overheard];
            const auto* const* source = s.external ? b.side : b.dry;
            const double a = source[0][i], z = source[b.channels - 1][i];
            const auto part = heardPlace (s);
            const double heard = ! s.crossed ? source[c][i] : part == Place::left ? a : part == Place::right ? z : part == Place::mid ? (a + z) / 2 : (a - z) / 2;
            x = hearState[k][0].tick (heard, keyhole[0]);
            if (s.ranged) x = hearState[k][1].tick (x, keyhole[1]);
        }
    }
    return Base::finish (b);
}

juce::AudioProcessorEditor* EqProcessor::createEditor() { return new EqEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new EqProcessor(); }
