#pragma once
#include "Skin.h"

struct Product { juce::String name, version, purpose; };

class About : public juce::Component
{
public:
    explicit About (const Product&);
    void open();
    void close();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void parentSizeChanged() override;

private:
    juce::Rectangle<int> card() const { return getLocalBounds().withSizeKeepingCentre (440, 372); }

    Product product;
    Tool done { "Close" };
    juce::OwnedArray<juce::HyperlinkButton> links;
};

class Title : public juce::Button
{
public:
    explicit Title (const Product&);
    void attach (juce::Component& editor) { editor.addAndMakeVisible (this); editor.addChildComponent (about); }
    int idealWidth() const;
    void paintButton (juce::Graphics&, bool over, bool down) override;
    static void drawMark (juce::Graphics&, juce::Point<float> centre, float size);
    About about;

private:
    Product product;
};
