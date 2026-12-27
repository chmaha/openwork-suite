#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace state
{
using Tree = juce::AudioProcessorValueTreeState;

inline bool isView (const juce::Identifier& name) { return name.toString().startsWith ("view_") || name.toString().startsWith ("info_"); }

inline juce::uint64 mark (const Tree& tree)
{
    juce::uint64 hash = 1469598103934665603ull;
    for (const auto* q : tree.processor.getParameters())
        if (q != tree.processor.getBypassParameter()) hash = (hash ^ (juce::uint64) juce::roundToInt (q->getValue() * 20000 + 0.25f)) * 1099511628211ull;
    return hash;
}

inline void dropViews (juce::ValueTree& t)
{
    for (int i = t.getNumProperties(); --i >= 0;)
        if (const auto name = t.getPropertyName (i); isView (name)) t.removeProperty (name, nullptr);
}

inline void begin (Tree& tree)
{
    tree.copyState();
    if (tree.undoManager != nullptr) tree.undoManager->beginNewTransaction();
}

inline void apply (Tree& tree, const juce::ValueTree& wanted, const juce::StringArray& kept = {})
{
    begin (tree);
    for (auto* q : tree.processor.getParameters())
    {
        auto* p = dynamic_cast<juce::RangedAudioParameter*> (q);
        if (p == nullptr || p == tree.processor.getBypassParameter() || kept.contains (p->paramID)) continue;
        const auto child = wanted.getChildWithProperty ("id", p->paramID);
        const float v = child.hasProperty ("value") ? p->convertTo0to1 ((float) child["value"]) : p->getDefaultValue();
        if (p->getValue() != v) p->setValueNotifyingHost (v);
    }
    for (int i = 0; i < wanted.getNumProperties(); ++i)
        if (const auto name = wanted.getPropertyName (i); ! isView (name)) tree.state.setProperty (name, wanted[name], tree.undoManager);
    tree.copyState();
}

class Sides
{
public:
    static int now (const Tree& tree) { return tree.state.getProperty ("view_side", 0); }

    void choose (Tree& tree, int s)
    {
        const int from = now (tree);
        if (s == from) return;
        keep (tree, from);
        apply (tree, kept[(size_t) s].isValid() ? kept[(size_t) s] : kept[(size_t) from]);
        tree.state.setProperty ("view_side", s, tree.undoManager);
    }

    bool same (const Tree& tree) const
    {
        const auto other = (size_t) (1 - now (tree));
        return ! kept[other].isValid() || marks[other] == mark (tree);
    }

    void copy (Tree& tree) { keep (tree, 1 - now (tree)); }

    juce::ValueTree of (Tree& tree, int s) const { return s != now (tree) && kept[(size_t) s].isValid() ? kept[(size_t) s].createCopy() : tree.copyState(); }

    static void restore (Tree& tree, juce::ValueTree saved)
    {
        saved.setProperty ("view_side", now (tree), nullptr);
        tree.replaceState (saved);
    }

private:
    void keep (Tree& tree, int s)
    {
        kept[(size_t) s] = tree.copyState();
        marks[(size_t) s] = mark (tree);
    }

    std::array<juce::ValueTree, 2> kept;
    std::array<juce::uint64, 2> marks {};
};
}
