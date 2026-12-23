#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

struct Preset { juce::String name; std::vector<std::pair<juce::String, float>> values; juce::String group = {}; };

class Library
{
public:
    Library (juce::AudioProcessorValueTreeState&, juce::String product, std::vector<Preset> factory);
    juce::File folder() const;
    juce::String ending() const { return "openwork" + product.toLowerCase(); }
    juce::StringArray factory() const;
    juce::Array<juce::File> saved() const;
    juce::String name() const { return tree.state.getProperty ("preset", "Default").toString(); }
    void load (int index);
    bool load (const juce::File&);
    bool save (const juce::File&);
    void step (int direction);
    bool edited() const { return tree.state.getProperty ("presetMark").toString() != mark(); }
    void restore (juce::ValueTree);
    juce::String locked;
    void fill (juce::PopupMenu&, juce::LookAndFeel&, int only = -1);
    void showMenu (juce::Component& under, juce::LookAndFeel&);

private:
    juce::String mark() const;
    void stamp (const juce::String&);
    juce::AudioProcessorValueTreeState& tree;
    juce::String product;
    std::vector<Preset> list;
    std::unique_ptr<juce::FileChooser> chooser;
};
