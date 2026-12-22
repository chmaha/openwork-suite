#include "Presets.h"

namespace
{
using P = EqProcessor;
struct Point { float shape, slope, frequency, gain, q, range = 0, threshold = -24; bool spectral = false; };
struct Preset { const char* name; std::vector<Point> points; };

const std::vector<Preset>& all()
{
    static const std::vector<Preset> list {
        { "Default", {} },
        { "Rumble off", { { 3, 3, 30, 0, 0.71f } } },
        { "Open the top", { { 2, 0, 9000, 3, 0.71f } } },
        { "Warm and round", { { 1, 1, 160, 2.5f, 0.6f }, { 2, 0, 8000, -2, 0.71f } } },
        { "Clear the mud", { { 3, 1, 28, 0, 0.71f }, { 0, 1, 280, -3, 0.9f }, { 0, 1, 3200, 1.5f, 0.7f } } },
        { "Voice, gentle shape", { { 3, 2, 80, 0, 0.71f }, { 0, 1, 250, -2, 1 }, { 0, 1, 4000, 2, 0.8f }, { 0, 1, 7000, 0, 1.6f, -5, -38 } } },
        { "Tame boomy lows", { { 0, 1, 120, 0, 1.1f, -6, -26 } } },
        { "Soften harshness", { { 0, 1, 3500, 0, 0.6f, -8, -56, true } } },
        { "Resonance control", { { 0, 1, 1200, 0, 0.25f, -9, -60, true } } },
        { "Tilt brighter", { { 7, 0, 900, 1.5f, 0.71f } } },
        { "Tilt darker", { { 7, 0, 900, -1.5f, 0.71f } } }
    };
    return list;
}
}

Presets::Presets (EqProcessor& p) : processor (p)
{
    if (! p.tree.state.hasProperty ("presetMark"))
    {
        bool untouched = true;
        for (auto* q : p.getParameters()) untouched = untouched && std::abs (q->getValue() - q->getDefaultValue()) < 1e-6f;
        p.tree.state.setProperty ("presetMark", untouched ? mark() : juce::String ("edited"), nullptr);
    }
}

juce::String Presets::mark() const
{
    juce::uint64 hash = 1469598103934665603ull;
    for (int b = 0; b < openwork::eq::maxBands; ++b)
    {
        const bool used = processor.value (b, P::on) > 0.5f;
        for (int f = 0; f < P::fields; ++f)
            hash = (hash ^ (juce::uint64) (used ? juce::roundToInt (processor.parameter (b, (P::Field) f).getValue() * 20000 + 0.25f) : 0)) * 1099511628211ull;
    }
    return juce::String::toHexString ((juce::int64) hash);
}

void Presets::stamp (const juce::String& name)
{
    processor.tree.state.setProperty ("preset", name, nullptr);
    processor.tree.state.setProperty ("presetMark", mark(), nullptr);
}

juce::File Presets::folder()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Openwork Suite/EQ Presets");
}

juce::StringArray Presets::factory() const
{
    juce::StringArray names;
    for (const auto& p : all()) names.add (p.name);
    return names;
}

juce::Array<juce::File> Presets::saved() const
{
    auto files = folder().findChildFiles (juce::File::findFiles, false, "*.openworkeq");
    files.sort();
    return files;
}

void Presets::clear()
{
    for (int b = 0; b < openwork::eq::maxBands; ++b)
        for (int f = 0; f < P::fields; ++f)
            if (auto& p = processor.parameter (b, (P::Field) f); p.getValue() != p.getDefaultValue()) p.setValueNotifyingHost (p.getDefaultValue());
}

void Presets::load (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) all().size())) return;
    processor.undo.beginNewTransaction();
    clear();
    const auto& preset = all()[(size_t) index];
    for (size_t b = 0; b < preset.points.size(); ++b)
    {
        const auto& v = preset.points[b];
        const std::pair<P::Field, float> set[] { { P::shape, v.shape }, { P::slope, v.slope }, { P::frequency, v.frequency }, { P::gain, v.gain }, { P::q, v.q }, { P::range, v.range },
                                                 { P::threshold, v.threshold }, { P::spectral, v.spectral ? 1.0f : 0.0f }, { P::on, 1 } };
        for (const auto& [field, value] : set) { auto& p = processor.parameter ((int) b, field); p.setValueNotifyingHost (p.convertTo0to1 (value)); }
    }
    stamp (preset.name);
}

bool Presets::load (const juce::File& file)
{
    const auto xml = juce::parseXML (file);
    if (xml == nullptr || ! xml->hasTagName (processor.tree.state.getType())) return false;
    auto state = juce::ValueTree::fromXml (*xml);
    processor.undo.beginNewTransaction();
    processor.restore (state);
    stamp (file.getFileNameWithoutExtension());
    return true;
}

bool Presets::save (const juce::File& file)
{
    stamp (file.getFileNameWithoutExtension());
    auto state = processor.tree.copyState();
    for (int i = state.getNumProperties(); --i >= 0;)
        if (const auto name = state.getPropertyName (i); name.toString().startsWith ("view_")) state.removeProperty (name, nullptr);
    const auto xml = state.createXml();
    return file.getParentDirectory().createDirectory().wasOk() && xml != nullptr && xml->writeTo (file);
}

void Presets::step (int direction)
{
    const auto files = saved();
    const int own = (int) all().size(), count = own + files.size();
    int at = factory().indexOf (name());
    for (int i = 0; i < files.size(); ++i)
        if (files[i].getFileNameWithoutExtension() == name()) at = own + i;
    at = (juce::jmax (0, at) + direction + count) % count;
    if (at < own) load (at);
    else load (files[at - own]);
}
