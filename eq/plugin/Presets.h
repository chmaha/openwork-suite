#pragma once
#include "Processor.h"

class Presets
{
public:
    explicit Presets (EqProcessor&);
    static juce::File folder();
    juce::StringArray factory() const;
    juce::Array<juce::File> saved() const;
    juce::String name() const { return processor.tree.state.getProperty ("preset", "Default").toString(); }
    void load (int factoryIndex);
    bool load (const juce::File&);
    bool save (const juce::File&);
    void step (int direction);
    bool edited() const { return processor.tree.state.getProperty ("presetMark").toString() != mark(); }

private:
    void clear();
    juce::String mark() const;
    void stamp (const juce::String& name, juce::UndoManager*);
    EqProcessor& processor;
};
