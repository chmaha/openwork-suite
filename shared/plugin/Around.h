#pragma once
#include "Base.h"
#include "Skin.h"
#include "Stage.h"

// How the speakers of a surround layout work together

class Around : public juce::Component
{
public:
    struct Points
    {
        std::function<juce::String()> title;
        std::function<bool()> any;
        std::function<int()> group, part;
        std::function<bool()> splits;
        std::function<void (int)> choose, pick, step;
        juce::String note;
        bool within = true, numbers = false, mixes = false;
    };
    void offer (Points);

    // A page of its own beside the picture, with a word at each speaker

    struct Page
    {
        juce::Component* side = nullptr;
        juce::String name, other;
        std::function<juce::String (int pair)> mark;
        std::function<bool (Speakers::Row)> chosen;
        std::function<void (Speakers::Row)> choose;
    };
    void add (Page);
    bool paged() const { return page.side != nullptr && first; }
    bool picks() const { return points.group != nullptr; }
    Around (Base&, Skin&);
    ~Around() override { setLookAndFeel (nullptr); }
    void turn (bool on);
    void advance (double passed);
    bool useful() const { return base.speakers().surround(); }
    juce::Rectangle<float> box (int pair, bool second) const;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    Tool door { "Speakers" };
    std::function<void()> changed;

private:
    static constexpr int side = 318;
    static constexpr float label = 68;
    static juce::Colour tint (Speakers::Row);
    juce::Rectangle<float> canvas() const { return getLocalBounds().toFloat().withTrimmedRight ((float) side); }
    juce::String words() const;
    int pairAt (juce::Point<float>) const;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { over = -1; repaint(); }
    void lay();
    void open (bool page);
    int below() const { return page.side != nullptr ? 38 : 0; }
    Points points;
    Page page;
    bool first = true;
    Tool front { "" }, back { "" };
    juce::OwnedArray<Tool> groupTools, partTools;
    Tool earlier { "Previous", Skin::Icon::back }, later { "Next", Skin::Icon::next };
    int over = -1;
    Base& base;
    juce::Slider link, calm;
    bool splits() const { return calmed != nullptr; }
    Tool centre { "Centre joins in" }, follows { "Centre works with left and right" }, lfe { "LFE on its own" }, sides { "Sides and rear join in" }, tops { "Tops join in" }, done { "Close" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> linked, calmed;
    std::array<float, Speakers::most> level {}, down {}, hold {};
};
