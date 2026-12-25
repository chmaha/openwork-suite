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
    if (unit == ":1") return fixed (v, places) + ":1";
    return (unit == "dB" && v > 0 ? "+" : "") + fixed (v, places) + (unit.isEmpty() ? "" : " " + unit);
}

juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout all;
    const auto number = [] (auto& into, const String& id, const String& name, float low, float high, float start, float centre, int places, const String& unit)
    {
        NormalisableRange<float> range (low, high);
        if (centre > 0)
            range = { low, high, [] (float a, float b, float x) { return a * std::pow (b / a, x); }, [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); } };
        auto made = std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, range, start, AudioParameterFloatAttributes()
            .withStringFromValueFunction ([places, unit, low] (float v, int) { const auto text = written (v, places, unit); return low >= 0 && text.startsWithChar ('+') ? text.substring (1) : text; }).withValueFromStringFunction ([unit, range] (const String& t) { return typed (t, unit, range); }));
        if constexpr (requires { into.addChild (std::move (made)); }) into.addChild (std::move (made));
        else into.add (std::move (made));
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
        StringArray groups;
        for (int g = 0; g < Speakers::groups; ++g) groups.add (Speakers::groupName (g));
        group->addChild (std::make_unique<AudioParameterChoice> (id (EqProcessor::reach), name + "Speakers", groups, 0));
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
    all.add (std::make_unique<AudioParameterBool> (ParameterID { "rest", 1 }, "Everything Else", false));
    all.add (std::make_unique<AudioParameterChoice> (ParameterID { "restkind", 1 }, "Everything Else Works", StringArray { "Turn down", "Turn up", "Expand" }, 0));
    number (all, "restthreshold", "Everything Else Threshold", -80, 0, -28, 0, 1, "dB");
    number (all, "restratio", "Everything Else Ratio", 1, 20, 3, 1, 2, ":1");
    number (all, "restrange", "Everything Else Range", 0, 30, 12, 0, 1, "dB");
    number (all, "restattack", "Everything Else Attack", 0.1f, 500, 20, 1, 1, "ms");
    number (all, "restrelease", "Everything Else Release", 5, 3000, 200, 1, 0, "ms");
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
    static const char* names[] { "on", "shape", "place", "slope", "freq", "gain", "q", "range", "threshold", "attack", "release", "ext", "spectral", "density", "sloped", "active", "ranged", "low", "high", "moving", "linked", "crossed", "speakers" };
    return "b" + juce::String (band + 1) + "_" + names[field];
}

EqProcessor::EqProcessor() : Base ("EQ", layout(), factory(), true)
{
    voices[0] = std::make_unique<Voice>();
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
    for (int v = 0; v < sounding; ++v)
    {
        auto& one = *voices[(size_t) v];
        if (mode & (spectralMode | linearMode)) one.spectra.choose (std::min (resolutionOf (mode), Spectral::resolutions - 1));
        if (mode & linearMode) one.linear.choose (resolutionOf (mode));
    }
}

// Bands that work on the speakers in view

bool EqProcessor::shows (int i) const
{
    return Speakers::covers (attempting (i) ? 0 : group (i), speakers().lead (watching()));
}

double EqProcessor::heardLevel (int i) const
{
    double most = -120;
    if (std::abs (band (i).range) <= 1e-6) return most;
    const int own = attempting (i) ? 0 : group (i);
    for (int v = 0; v < sounding; ++v)
        if (const auto& one = *voices[(size_t) v]; Speakers::covers (own, one.pair)) most = std::max (most, one.engine.heardLevel (i));
    return most;
}

double EqProcessor::liveGain (int i) const
{
    if (std::abs (band (i).range) <= 1e-6) return 0;
    double most = 0;
    const int own = attempting (i) ? 0 : group (i);
    for (int v = 0; v < sounding; ++v)
        if (const auto& one = *voices[(size_t) v]; Speakers::covers (own, one.pair))
            if (const double now = one.engine.liveGain (i); std::abs (now) > std::abs (most)) most = now;
    return most;
}

double EqProcessor::spectralGain (double hz) const
{
    const int look = watching();
    const Voice* seen = voices[0].get();
    for (int v = sounding; --v >= 0;) if (Speakers::covers (look, voices[(size_t) v]->pair)) seen = voices[(size_t) v].get();
    const auto& spectra = seen->spectra;
    const double at = hz / std::max (1.0, getSampleRate()) * 2 * (spectra.bins() - 1);
    const int low = std::clamp ((int) at, 0, spectra.bins() - 2);
    const double f = std::clamp (at - low, 0.0, 1.0);
    return spectra.shown (low) + f * (spectra.shown (low + 1) - spectra.shown (low));
}

// Everything no dynamic band covers

Rest::Wish EqProcessor::restOf() const
{
    return { Base::on ("rest"), (Rest::Kind) pick ("restkind"), value ("restthreshold"), value ("restratio"), value ("restrange") * gainScale(), value ("restattack"), value ("restrelease") };
}

double EqProcessor::restGain() const
{
    double most = 0;
    for (int v = 0; v < sounding; ++v)
        if (const double now = voices[(size_t) v]->rest.shown(); std::abs (now) > std::abs (most)) most = now;
    return most;
}

std::array<Band, maxBands> EqProcessor::seenBands() const
{
    std::array<Band, maxBands> all;
    for (int i = 0; i < maxBands; ++i) { all[(size_t) i] = band (i); all[(size_t) i].on = all[(size_t) i].on && shows (i); }
    return all;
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
    b.on = b.on && speakers().reaches (group (i));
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

std::array<double, 4> EqProcessor::gainsOut() const
{
    const double all = juce::Decibels::decibelsToGain ((double) value ("output"), (double) silence) * (Base::on ("auto") ? compensation : 1) * (Base::on ("invert") ? -1 : 1);
    const double pan = mono() ? 0 : value ("pan") / 100, a = all * std::min (1.0, 1 - pan), b = all * std::min (1.0, 1 + pan);
    if (Base::on ("panside")) return { (a + b) / 2, (a + b) / 2, (a - b) / 2, all };
    return { a, b, 0, all };
}

Band EqProcessor::fit (int i, const Voice& v) const
{
    auto b = bands[(size_t) i];
    if (sounding < 2) return b;
    b.on = b.on && Speakers::covers (attempting (i) ? 0 : group (i), v.pair);
    if (! v.single) return b;
    b.on = b.on && (b.place == Place::stereo || b.place == Place::mid);
    b.place = Place::stereo;
    b.crossed = false;
    return b;
}

void EqProcessor::begin (double rate, int block)
{
    const auto& pairs = speakers().pairs;
    const auto count = std::max ((size_t) 1, pairs.size());
    for (size_t v = 0; v < count; ++v)
    {
        if (voices[v] == nullptr) voices[v] = std::make_unique<Voice>();
        auto& one = *voices[v];
        one.engine.prepare (rate);
        one.spectra.prepare (rate);
        one.linear.prepare (rate);
        one.natural.prepare (rate);
        one.rest.prepare (rate, block);
        one.lowMono.prepare (rate);
        one.character.prepare (rate);
        one.hearState = {};
        one.listenState = {};
        one.spectralRan = false;
        one.single = v < pairs.size() && pairs[v].single();
        one.pair = v < pairs.size() ? pairs[v] : Speakers::Pair();
        one.spare.assign ((size_t) block, 0);
    }
    sounding = (int) count;
    for (auto& g : glide) g.assign ((size_t) block, 0);
    parting.assign ((size_t) block, 0);
    together.assign ((size_t) block, 0);
    wanted = wantedMode();
    choose (wanted);
    modeFade = 1;
    for (int i = 0; i < maxBands; ++i) bands[(size_t) i] = band (i);
    compensation = autoGain (bands, rate);
    change.reset (rate, 0.02);
    change.setCurrentAndTargetValue (onlyChange ? 1 : 0);
    const auto gains = gainsOut();
    for (size_t i = 0; i < level.size(); ++i)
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
    if (changed || sounding > 1)
    {
        auto heard = bands;
        for (int i = 0; i < maxBands; ++i) heard[(size_t) i] = fit (i, front());
        compensation = autoGain (heard, speed);
    }
    wanted = wantedMode();
    const bool turns = wanted != mode && modeFade <= 0;
    if (turns) choose (wanted);
    for (int v = 0; v < sounding; ++v)
    {
        auto& one = *voices[(size_t) v];
        auto own = bands;
        for (int i = 0; i < maxBands; ++i) own[(size_t) i] = fit (i, one);
        for (int i = 0; i < maxBands; ++i) one.engine.setBand (i, own[(size_t) i]);
        one.spectra.setBands (own);
        one.linear.setBands (own);
        one.natural.setBands (own);
        one.rest.set (restOf(), own);
        one.linear.setLowMono (one.single ? 0 : lowMonoAt());
        if (! turns) continue;
        one.engine.reset();
        one.spectra.reset();
        one.natural.reset();
        one.rest.reset();
        one.lowMono.reset();
    }
    const auto gains = gainsOut();
    for (size_t i = 0; i < level.size(); ++i) level[i].setTargetValue (gains[i]);
    return latencyOf (mode);
}

void EqProcessor::work (const Block& b)
{
    const int n = b.count;
    change.setTargetValue (onlyChange ? 1 : 0);
    parts = change.isSmoothing() || onlyChange;
    for (int i = 0; i < n && parts; ++i) parting[(size_t) i] = change.getNextValue();
    for (size_t k = 0; k < level.size(); ++k)
        for (int i = 0; i < n; ++i) glide[k][(size_t) i] = level[k].getNextValue();
    if (b.channels < 3)
    {
        if (b.channels == 1) std::copy_n (b.audio[0], n, b.audio[1]);
        return play (front(), b.audio[0], b.audio[1], b.dry[0], b.dry[b.channels - 1], b.side[0], b.side[1], n);
    }
    for (int i = 0; i < n; ++i) together[(size_t) i] = (b.side[0][i] + b.side[1][i]) / 2;
    const auto& pairs = speakers().pairs;
    for (size_t v = 0; v < pairs.size(); ++v)
    {
        auto& one = *voices[v];
        const auto& p = pairs[v];
        if (p.single()) std::copy_n (b.audio[p.a], n, one.spare.data());
        const int other = p.single() ? p.a : p.b;
        play (one, b.audio[p.a], p.single() ? one.spare.data() : b.audio[p.b], b.dry[p.a], b.dry[other], p.single() ? together.data() : b.side[0], p.single() ? together.data() : b.side[1], n);
    }
}

void EqProcessor::play (Voice& v, double* l, double* r, const double* dryLeft, const double* dryRight, const double* sl, const double* sr, int n)
{
    const bool useSpectra = v.spectra.active();
    if (useSpectra && ! v.spectralRan && (mode & linearMode)) v.spectra.reset();
    v.spectralRan = useSpectra;
    v.rest.sense (l, r, n);
    if (! (mode & linearMode))
    {
        v.engine.process (l, r, n, sl, sr);
        v.rest.process (l, r, n);
        if (mode & spectralMode) v.spectra.process (l, r, n, sl, sr, true);
        if (mode & naturalMode) v.natural.process (l, r, n, [&v] (int i) { return v.engine.liveGain (i); });
        v.lowMono.process (l, r, n, v.single ? 0 : lowMonoAt());
    }
    else
    {
        v.engine.sense (l, r, n, sl, sr);
        if (useSpectra) v.spectra.process (l, r, n, sl, sr, false);
        v.linear.process (l, r, n, [&v] (int i) { return v.engine.liveGain (i); }, useSpectra ? &v.spectra : nullptr, &v.rest);
    }
    if (parts)
        for (int i = 0; i < n; ++i)
        {
            const double part = parting[(size_t) i];
            l[i] -= part * dryLeft[i];
            r[i] -= part * dryRight[i];
        }
    v.character.process (l, r, n, pick ("character"));
    for (int i = 0; i < n; ++i)
    {
        const auto k = (size_t) i;
        const double a = v.single ? glide[3][k] : glide[0][k], c = v.single ? a : glide[1][k], x = v.single ? 0 : glide[2][k], left = l[i], right = r[i];
        l[i] = a * left + x * right;
        r[i] = x * left + c * right;
    }
}

float EqProcessor::finish (const Block& b)
{
    const int solo = listen.load (std::memory_order_relaxed), overheard = hear.load (std::memory_order_relaxed);
    openwork::SvfCoefficients keep;
    std::array<openwork::SvfCoefficients, 2> keyhole;
    if (solo >= 0)
    {
        const auto& s = bands[(size_t) solo];
        const auto shape = s.shape == Shape::lowShelf || s.shape == Shape::lowCut ? Shape::highCut : s.shape == Shape::highShelf || s.shape == Shape::highCut ? Shape::lowCut : Shape::bandPass;
        keep = openwork::SvfCoefficients::from (design (shape, 2, s.frequency, 0, shape == Shape::bandPass ? std::max (0.5, s.q) : 0.7071, speed).digital[0]);
    }
    const float sought = probe.load (std::memory_order_relaxed);
    if (sought > 0) keep = openwork::SvfCoefficients::from (design (Shape::bandPass, 2, sought, 0, 9, speed).digital[0]);
    if (overheard >= 0) keyhole = senseFilters (bands[(size_t) overheard], speed);
    const double louder = solo >= 0 && sought <= 0 ? loudness.load (std::memory_order_relaxed) : 1, before = ear, soften = 1 - std::exp (-1 / (0.02 * speed));
    const double fade = (wanted == mode ? 1 : -1) / (0.008 * speed), start = modeFade;
    const bool around = b.channels > 2;
    const auto& pairs = speakers().pairs;
    for (size_t v = 0; v < (around ? pairs.size() : 1); ++v)
    {
        auto& one = *voices[v];
        const int first = around ? pairs[v].a : 0, last = around ? (pairs[v].single() ? first : pairs[v].b) : b.channels - 1;
        const int chosen = overheard >= 0 ? overheard : sought > 0 ? -1 : solo;
        const bool silent = around && chosen >= 0 && ! Speakers::covers (attempting (chosen) ? 0 : group (chosen), one.pair);
        modeFade = start;
        ear = before;
        for (int i = 0; i < b.count; ++i)
        {
            modeFade = std::clamp (modeFade + fade, 0.0, 1.0);
            ear += soften * (louder - ear);
            for (int c = first, k = 0;; c = last, ++k)
            {
                const auto h = (size_t) k;
                auto& x = b.audio[c][i];
                x *= modeFade;
                if (silent) x = 0;
                if (solo >= 0 || sought > 0) x = silent ? 0 : one.listenState[h].tick (b.dry[c][i], keep) * ear;
                if (overheard >= 0 && ! silent)
                {
                    const auto& s = bands[(size_t) overheard];
                    const auto part = heardPlace (s);
                    const double own = ! s.external ? b.dry[c][i] : one.single && around ? together[(size_t) i] : b.side[k][i];
                    const double a = s.external ? b.side[0][i] : b.dry[first][i], z = s.external ? b.side[around ? 1 : last][i] : b.dry[last][i];
                    const double heard = ! s.crossed || one.single ? own : part == Place::left ? a : part == Place::right ? z : part == Place::mid ? (a + z) / 2 : (a - z) / 2;
                    x = one.hearState[h][0].tick (heard, keyhole[0]);
                    if (s.ranged) x = one.hearState[h][1].tick (x, keyhole[1]);
                }
                if (c == last) break;
            }
        }
    }
    return Base::finish (b);
}

juce::AudioProcessorEditor* EqProcessor::createEditor() { return new EqEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new EqProcessor(); }
