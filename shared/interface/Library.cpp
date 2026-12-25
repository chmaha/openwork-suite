#include "Library.h"
#include "State.h"

bool Library::Entry::fits (const juce::StringArray& words) const
{
    const auto text = name + " " + group + " " + info.tags + " " + info.author;
    for (const auto& w : words)
        if (! text.containsIgnoreCase (w)) return false;
    return true;
}

Library::Library (juce::AudioProcessorValueTreeState& t, juce::String p, std::vector<Preset> l, Renewal r) : settings (p), tree (t), product (std::move (p)), list (std::move (l)), renew (std::move (r))
{
    stars.addLines (settings.get ("favourites"));
    stars.removeEmptyStrings();
    if (! list.empty()) stamp (list[0].name, "factory/" + list[0].name, nullptr);
    if (const auto xml = read (start()))
    {
        state::apply (tree, opened (*xml));
        if (tree.undoManager != nullptr) tree.undoManager->clearUndoHistory();
    }
    scan();
}

juce::ValueTree Library::opened (const juce::XmlElement& xml) const
{
    auto t = juce::ValueTree::fromXml (xml);
    if (renew) renew (t);
    return t;
}

void Library::hang (const juce::String& prefix, const juce::String& flag)
{
    const bool fresh = ! edited();
    const auto& all = tree.processor.getParameters();
    switches.resize ((size_t) all.size(), nullptr);
    for (int i = 0; i < all.size(); ++i)
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (all[i]); p != nullptr && p->paramID.startsWith (prefix)) switches[(size_t) i] = tree.getRawParameterValue (flag);
    if (fresh) tree.state.setProperty ("presetMark", mark(), nullptr);
}

juce::String Library::mark() const
{
    juce::uint64 hash = 1469598103934665603ull;
    const auto& all = tree.processor.getParameters();
    for (int i = 0; i < all.size(); ++i)
    {
        const auto* q = all[i];
        if (q == tree.processor.getBypassParameter()) continue;
        const bool rests = (size_t) i < switches.size() && switches[(size_t) i] != nullptr && switches[(size_t) i]->load() < 0.5f;
        hash = (hash ^ (juce::uint64) juce::roundToInt ((rests ? q->getDefaultValue() : q->getValue()) * 20000 + 0.25f)) * 1099511628211ull;
    }
    return juce::String::toHexString ((juce::int64) hash);
}

void Library::stamp (const juce::String& name, const juce::String& key, juce::UndoManager* undo)
{
    tree.state.setProperty ("preset", name, undo);
    tree.state.setProperty ("presetKey", key, undo);
    tree.state.setProperty ("presetMark", mark(), undo);
}

// Finding

juce::File Library::folder() const
{
    const auto chosen = settings.get ("folder");
    return juce::File::isAbsolutePath (chosen) ? juce::File (chosen) : store::root().getChildFile (product + " Presets");
}

void Library::moveTo (const juce::File& f)
{
    settings.set ("folder", f.getFullPathName());
    scan();
}

juce::StringArray Library::factory() const
{
    juce::StringArray names;
    for (const auto& p : list) names.add (p.name);
    return names;
}

juce::String Library::keyOf (const juce::File& f) const { return "own/" + (f.isAChildOf (folder()) ? f.getRelativePathFrom (folder()).replaceCharacter ('\\', '/') : f.getFullPathName()); }

void Library::scan()
{
    found.clear();
    for (int i = 0; i < (int) list.size(); ++i)
    {
        const auto& p = list[(size_t) i];
        found.push_back ({ p.name, p.group.isEmpty() ? "Factory" : p.group, "factory/" + p.name, i, {}, {} });
    }
    auto files = folder().findChildFiles (juce::File::findFiles, true, "*." + ending());
    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b)
    {
        const auto one = a.getParentDirectory().getFullPathName(), two = b.getParentDirectory().getFullPathName();
        return one == two ? a.getFileName().compareNatural (b.getFileName()) < 0 : one.compareNatural (two) < 0;
    });
    for (const auto& f : files)
    {
        const auto up = f.getParentDirectory();
        Entry e { f.getFileNameWithoutExtension(), "Yours|" + (up == folder() ? juce::String ("My presets") : up.getRelativePathFrom (folder()).replaceCharacter ('\\', '/')), keyOf (f), -1, f, {} };
        if (const auto xml = read (f)) e.info = { xml->getStringAttribute ("info_author"), xml->getStringAttribute ("info_tags"), xml->getStringAttribute ("info_notes") };
        found.push_back (std::move (e));
    }
}

int Library::current() const
{
    const auto key = tree.state.getProperty ("presetKey").toString();
    for (size_t i = 0; i < found.size(); ++i)
        if (found[i].key == key) return (int) i;
    return -1;
}

void Library::star (const Entry& e)
{
    settings.reload();
    stars.clear();
    stars.addLines (settings.get ("favourites"));
    stars.removeEmptyStrings();
    if (stars.contains (e.key)) stars.removeString (e.key);
    else stars.add (e.key);
    settings.set ("favourites", stars.joinIntoString ("\n"));
}

// Loading

void Library::load (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) list.size())) return;
    state::begin (tree);
    const auto& preset = list[(size_t) index];
    for (auto* q : tree.processor.getParameters())
    {
        auto* p = dynamic_cast<juce::RangedAudioParameter*> (q);
        if (p == nullptr || p == tree.processor.getBypassParameter() || locked.contains (p->paramID)) continue;
        float wanted = p->getDefaultValue();
        for (const auto& [id, v] : preset.values)
            if (p->paramID == id) wanted = p->convertTo0to1 (v);
        if (p->getValue() != wanted) p->setValueNotifyingHost (wanted);
    }
    stamp (preset.name, "factory/" + preset.name, tree.undoManager);
    tree.copyState();
}

std::unique_ptr<juce::XmlElement> Library::read (const juce::File& file) const
{
    auto xml = file.existsAsFile() ? juce::parseXML (file) : nullptr;
    return xml != nullptr && xml->hasTagName (tree.state.getType()) ? std::move (xml) : nullptr;
}

bool Library::load (const juce::File& file)
{
    const auto xml = read (file);
    if (xml == nullptr) return false;
    state::apply (tree, opened (*xml), locked);
    stamp (file.getFileNameWithoutExtension(), keyOf (file), tree.undoManager);
    return true;
}

void Library::pick (int entry)
{
    if (! juce::isPositiveAndBelow (entry, (int) found.size())) return;
    const auto e = found[(size_t) entry];
    if (e.own()) load (e.file);
    else load (e.index);
}

void Library::step (int direction)
{
    scan();
    const int count = (int) found.size();
    if (count > 0) pick ((juce::jmax (0, current()) + direction + count) % count);
}

// Saving

std::unique_ptr<juce::XmlElement> Library::written()
{
    auto kept = tree.copyState();
    state::dropViews (kept);
    return kept.createXml();
}

bool Library::save (const juce::File& file)
{
    const auto old = read (file);
    stamp (file.getFileNameWithoutExtension(), keyOf (file), nullptr);
    const auto xml = written();
    if (xml == nullptr || ! file.getParentDirectory().createDirectory().wasOk()) return false;
    if (old != nullptr)
        for (const char* a : { "info_author", "info_tags", "info_notes" })
            if (old->hasAttribute (a)) xml->setAttribute (a, old->getStringAttribute (a));
    const bool done = xml->writeTo (file);
    scan();
    return done;
}

bool Library::saveOver()
{
    const int i = current();
    return i >= 0 && found[(size_t) i].own() && save (juce::File (found[(size_t) i].file));
}

bool Library::rename (const Entry& e, const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName (name.trim());
    if (! e.own() || clean.isEmpty()) return false;
    const auto to = e.file.getSiblingFile (clean + e.file.getFileExtension());
    if (to == e.file) return true;
    const bool playing = tree.state.getProperty ("presetKey").toString() == e.key, liked = favourite (e);
    if (to.existsAsFile() || ! e.file.moveFileTo (to)) return false;
    if (liked) star (e);
    if (playing) { tree.state.setProperty ("preset", clean, nullptr); tree.state.setProperty ("presetKey", keyOf (to), nullptr); }
    scan();
    if (liked) for (const auto& own : std::vector<Entry> (found)) if (own.file == to) star (own);
    return true;
}

bool Library::discard (const Entry& e)
{
    if (! e.own() || ! e.file.moveToTrash()) return false;
    if (favourite (e)) star (e);
    scan();
    return true;
}

void Library::describe (const Entry& e, const Info& info)
{
    const auto file = e.file;
    const auto xml = read (file);
    if (! e.own() || xml == nullptr) return;
    for (const auto& [a, text] : { std::pair { "info_author", info.author }, std::pair { "info_tags", info.tags }, std::pair { "info_notes", info.notes } })
        if (text.isEmpty()) xml->removeAttribute (a);
        else xml->setAttribute (a, text);
    xml->writeTo (file);
    scan();
}

void Library::askToSave (std::function<void()> then)
{
    folder().createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Save preset", folder().getChildFile ("My preset." + ending()), "*." + ending());
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [this, then] (const juce::FileChooser& c)
    {
        if (const auto file = c.getResult(); file != juce::File()) save (file.withFileExtension (ending()));
        if (then) then();
    });
}

void Library::askToOpen (std::function<void()> then)
{
    chooser = std::make_unique<juce::FileChooser> ("Open preset", folder(), "*." + ending());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, then] (const juce::FileChooser& c)
    {
        if (c.getResult().existsAsFile()) load (c.getResult());
        if (then) then();
    });
}

void Library::askToMove (std::function<void()> then)
{
    chooser = std::make_unique<juce::FileChooser> ("Preset folder", folder());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this, then] (const juce::FileChooser& c)
    {
        if (c.getResult().isDirectory()) moveTo (c.getResult());
        if (then) then();
    });
}

bool Library::saveStart()
{
    const auto xml = written();
    return xml != nullptr && start().getParentDirectory().createDirectory().wasOk() && xml->writeTo (start());
}

// Copying

juce::String Library::copied()
{
    const auto xml = written();
    return xml != nullptr ? xml->toString() : juce::String();
}

bool Library::canPaste (const juce::String& text) const { return text.contains ("<" + tree.state.getType().toString()); }

bool Library::paste (const juce::String& text)
{
    const auto xml = canPaste (text) ? juce::parseXML (text) : nullptr;
    if (xml == nullptr || ! xml->hasTagName (tree.state.getType())) return false;
    state::apply (tree, opened (*xml), locked);
    return true;
}
