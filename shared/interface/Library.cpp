#include "Library.h"

namespace
{
void dropViews (juce::ValueTree& state)
{
    for (int i = state.getNumProperties(); --i >= 0;)
        if (const auto name = state.getPropertyName (i); name.toString().startsWith ("view_")) state.removeProperty (name, nullptr);
}
}

Library::Library (juce::AudioProcessorValueTreeState& t, juce::String p, std::vector<Preset> l) : tree (t), product (std::move (p)), list (std::move (l))
{
    if (tree.state.hasProperty ("presetMark")) return;
    if (! list.empty()) tree.state.setProperty ("preset", list[0].name, nullptr);
    bool untouched = true;
    for (auto* q : tree.processor.getParameters()) untouched = untouched && std::abs (q->getValue() - q->getDefaultValue()) < 1e-6f;
    tree.state.setProperty ("presetMark", untouched ? mark() : juce::String ("edited"), nullptr);
}

juce::String Library::mark() const
{
    juce::uint64 hash = 1469598103934665603ull;
    for (auto* q : tree.processor.getParameters())
        if (q != tree.processor.getBypassParameter()) hash = (hash ^ (juce::uint64) juce::roundToInt (q->getValue() * 20000 + 0.25f)) * 1099511628211ull;
    return juce::String::toHexString ((juce::int64) hash);
}

void Library::stamp (const juce::String& name)
{
    tree.state.setProperty ("preset", name, nullptr);
    tree.state.setProperty ("presetMark", mark(), nullptr);
}

juce::File Library::folder() const
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Openwork Suite/" + product + " Presets");
}

juce::StringArray Library::factory() const
{
    juce::StringArray names;
    for (const auto& p : list) names.add (p.name);
    return names;
}

juce::Array<juce::File> Library::saved() const
{
    auto files = folder().findChildFiles (juce::File::findFiles, false, "*." + ending());
    files.sort();
    return files;
}

void Library::load (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) list.size())) return;
    if (tree.undoManager != nullptr) tree.undoManager->beginNewTransaction();
    const auto& preset = list[(size_t) index];
    for (auto* q : tree.processor.getParameters())
    {
        auto* p = dynamic_cast<juce::RangedAudioParameter*> (q);
        if (p == nullptr || p == tree.processor.getBypassParameter() || p->paramID == locked) continue;
        float wanted = p->getDefaultValue();
        for (const auto& [id, v] : preset.values)
            if (p->paramID == id) wanted = p->convertTo0to1 (v);
        if (p->getValue() != wanted) p->setValueNotifyingHost (wanted);
    }
    stamp (preset.name);
}

void Library::restore (juce::ValueTree state)
{
    dropViews (state);
    for (int i = 0; i < tree.state.getNumProperties(); ++i)
        if (const auto name = tree.state.getPropertyName (i); name.toString().startsWith ("view_")) state.setProperty (name, tree.state[name], nullptr);
    tree.replaceState (state);
}

bool Library::load (const juce::File& file)
{
    const auto xml = juce::parseXML (file);
    if (xml == nullptr || ! xml->hasTagName (tree.state.getType())) return false;
    if (tree.undoManager != nullptr) tree.undoManager->beginNewTransaction();
    auto* kept = locked.isEmpty() ? nullptr : tree.getParameter (locked);
    const float held = kept != nullptr ? kept->getValue() : 0;
    restore (juce::ValueTree::fromXml (*xml));
    if (kept != nullptr) kept->setValueNotifyingHost (held);
    stamp (file.getFileNameWithoutExtension());
    return true;
}

bool Library::save (const juce::File& file)
{
    stamp (file.getFileNameWithoutExtension());
    auto state = tree.copyState();
    dropViews (state);
    const auto xml = state.createXml();
    return file.getParentDirectory().createDirectory().wasOk() && xml != nullptr && xml->writeTo (file);
}

void Library::step (int direction)
{
    const auto files = saved();
    const int own = (int) list.size(), count = own + files.size();
    int at = factory().indexOf (name());
    for (int i = 0; i < files.size(); ++i)
        if (files[i].getFileNameWithoutExtension() == name()) at = own + i;
    at = (juce::jmax (0, at) + direction + count) % count;
    if (at < own) load (at);
    else load (files[at - own]);
}

void Library::fill (juce::PopupMenu& m, juce::LookAndFeel& look, int only)
{
    const auto names = factory();
    if (! list.empty() && list[0].group.isNotEmpty())
    {
        juce::StringArray groups;
        for (const auto& p : list) groups.addIfNotAlreadyThere (p.group);
        juce::String heading;
        if (only >= 0)
        {
            for (int i = 0; i < names.size(); ++i) if (list[(size_t) i].group == groups[only]) m.addItem (names[i], true, names[i] == name(), nullptr);
            return;
        }
        for (const auto& group : groups)
        {
            if (const auto part = group.upToFirstOccurrenceOf ("|", false, false); part != heading) m.addSectionHeader (heading = part);
            juce::PopupMenu inner;
            inner.setLookAndFeel (&look);
            bool here = false;
            for (int i = 0; i < names.size(); ++i)
                if (list[(size_t) i].group == group)
                {
                    inner.addItem (names[i], true, names[i] == name(), [this, i] { load (i); });
                    here = here || names[i] == name();
                }
            m.addSubMenu (group.fromFirstOccurrenceOf ("|", false, false), inner, true, nullptr, here);
        }
    }
    else for (int i = 0; i < names.size(); ++i) m.addItem (names[i], true, names[i] == name(), [this, i] { load (i); });
}

void Library::showMenu (juce::Component& under, juce::LookAndFeel& look)
{
    juce::PopupMenu m;
    m.setLookAndFeel (&look);
    fill (m, look);
    const auto files = saved();
    if (! files.isEmpty()) m.addSeparator();
    for (const auto& f : files) m.addItem (f.getFileNameWithoutExtension(), true, f.getFileNameWithoutExtension() == name(), [this, f] { load (f); });
    m.addSeparator();
    m.addItem ("Save as...", [this]
    {
        folder().createDirectory();
        chooser = std::make_unique<juce::FileChooser> ("Save preset", folder().getChildFile ("My preset." + ending()), "*." + ending());
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [this] (const juce::FileChooser& c)
        {
            if (const auto file = c.getResult(); file != juce::File()) save (file.withFileExtension (ending()));
        });
    });
    m.addItem ("Open...", [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Open preset", folder(), "*." + ending());
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& c) { if (c.getResult().existsAsFile()) load (c.getResult()); });
    });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (under));
}
