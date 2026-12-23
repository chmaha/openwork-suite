#pragma once
#include <juce_core/juce_core.h>

namespace store
{
inline juce::File& root()
{
    static juce::File place = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Openwork Suite");
    return place;
}

class Settings
{
public:
    explicit Settings (const juce::String& name) : file (root().getChildFile ("Settings/" + name + ".xml")) { reload(); }

    void reload()
    {
        const auto xml = juce::parseXML (file);
        kept = {};
        if (xml == nullptr) return;
        for (int i = 0; i < xml->getNumAttributes(); ++i) kept.set (xml->getAttributeName (i), xml->getAttributeValue (i));
    }

    juce::String get (const juce::String& key, const juce::String& start = {}) const { return kept.getValue (key, start); }
    double number (const juce::String& key, double start) const { return kept.containsKey (key) ? kept[key].getDoubleValue() : start; }

    void set (const juce::String& key, const juce::String& value)
    {
        reload();
        if (kept.getValue (key, {}) == value) return;
        if (value.isEmpty()) kept.remove (kept.getAllKeys().indexOf (key));
        else kept.set (key, value);
        juce::XmlElement xml ("OpenworkSettings");
        for (const auto& name : kept.getAllKeys()) xml.setAttribute (juce::Identifier (name), kept[name]);
        file.getParentDirectory().createDirectory();
        xml.writeTo (file);
    }

private:
    juce::File file;
    juce::StringPairArray kept;
};
}
