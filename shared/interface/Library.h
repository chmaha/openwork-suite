#pragma once
#include "Store.h"
#include <juce_audio_processors/juce_audio_processors.h>

struct Preset { juce::String name; std::vector<std::pair<juce::String, float>> values; juce::String group = {}; };

using Renewal = std::function<void (juce::ValueTree&)>;

class Library
{
public:
    struct Info { juce::String author, tags, notes; };
    struct Entry
    {
        juce::String name, group, key;
        int index = -1;
        juce::File file;
        Info info;
        bool own() const { return index < 0; }
        bool fits (const juce::StringArray& words) const;
    };

    Library (juce::AudioProcessorValueTreeState&, juce::String product, std::vector<Preset> factory, Renewal renew = {});
    juce::ValueTree opened (const juce::XmlElement&) const;
    juce::File folder() const;
    void moveTo (const juce::File& folder);
    juce::String ending() const { return "openwork" + product.toLowerCase(); }
    juce::StringArray factory() const;

    const std::vector<Entry>& entries() const { return found; }
    void scan();
    int current() const;
    juce::String name() const { return tree.state.getProperty ("preset", "Default").toString(); }
    bool edited() const { return tree.state.getProperty ("presetMark").toString() != mark(); }
    void load (int index);
    bool load (const juce::File&);
    void pick (int entry);
    void step (int direction);
    bool save (const juce::File&);
    bool saveOver();
    bool rename (const Entry&, const juce::String& name);
    bool discard (const Entry&);
    void describe (const Entry&, const Info&);
    void askToSave (std::function<void()> then);
    void askToOpen (std::function<void()> then);
    void askToMove (std::function<void()> then);

    bool favourite (const Entry& e) const { return stars.contains (e.key); }
    void star (const Entry&);

    bool saveStart();
    void clearStart() { start().deleteFile(); }
    bool hasStart() const { return start().existsAsFile(); }

    juce::String copied();
    bool paste (const juce::String&);
    bool canPaste (const juce::String&) const;

    void hang (const juce::String& prefix, const juce::String& flag);
    juce::StringArray locked;
    store::Settings settings;

private:
    juce::File start() const { return store::root().getChildFile ("Defaults/" + product + "." + ending()); }
    juce::String keyOf (const juce::File&) const;
    juce::String mark() const;
    void stamp (const juce::String& name, const juce::String& key, juce::UndoManager*);
    std::unique_ptr<juce::XmlElement> written();
    std::unique_ptr<juce::XmlElement> read (const juce::File&) const;
    juce::AudioProcessorValueTreeState& tree;
    juce::String product;
    std::vector<Preset> list;
    std::vector<Entry> found;
    juce::StringArray stars;
    Renewal renew;
    std::vector<std::atomic<float>*> switches;
    std::unique_ptr<juce::FileChooser> chooser;
};
