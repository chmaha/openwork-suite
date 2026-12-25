#pragma once
#include "Frame.h"
#include "Graph.h"
#include "Helper.h"

class EqEditor : public Frame, public juce::FileDragAndDropTarget
{
public:
    explicit EqEditor (EqProcessor&);
    ~EqEditor() override;
    Graph graph;
    Helper helper;
    void help (bool);
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    void place (juce::Rectangle<int>) override {}
    bool arrange (juce::Rectangle<int>) override;
    void header (juce::Rectangle<int>&) override;
    void follow() override;
    void moved (double passed) override;
    void take (Frame& f) override { graph.choose (static_cast<EqEditor&> (f).graph.chosen()); }
    void paint (juce::Graphics&) override;
    void analyserMenu();
    void heightMenu();
    void sideMenu();
    EqProcessor& processor;
    Tool analyser { "Analyser" }, height { "Auto" }, sketch { "Sketch" }, keys { "Keys" }, smart { "Smart" }, external { "Sidechain" }, listen { "Listen", Skin::Icon::listen }, remove { "Remove band", Skin::Icon::remove }, earlier { "Previous band", Skin::Icon::back }, later { "Next band", Skin::Icon::next };
    juce::Label hint, covers;
    Slim slim;
    juce::Rectangle<int> badge;
    std::array<int, 2> dividers {};
    int shown = -2;
    bool pannedSides = false;
    openwork::eq::Shape shownKind = openwork::eq::Shape::bell;
};
