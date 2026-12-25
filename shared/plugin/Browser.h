#pragma once
#include "Library.h"
#include "Skin.h"

class Browser : public juce::Component
{
public:
    explicit Browser (Library&);
    void open (juce::Rectangle<int> room, bool numbers);
    void close();
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress& k) override { return press (k); }
    void rename();

    bool press (const juce::KeyPress&);
    void search (const juce::String& text) { query.setText (text, false); look(); }
    void group (int row);
    int groups() const { return (int) sides.size(); }
    int shown() const { return (int) rows.size(); }
    const Library::Entry& entry (int row) const { return library.entries()[(size_t) rows[(size_t) row]]; }
    void choose (int row);
    void star (int row);
    std::function<void()> closed;
    Tool over { "Save over" };

private:
    struct Query : juce::TextEditor
    {
        explicit Query (Browser& b) : browser (b) {}
        bool keyPressed (const juce::KeyPress& k) override { return browser.press (k) || juce::TextEditor::keyPressed (k); }
        Browser& browser;
    };
    struct Side { juce::String title, group; bool heading = false; };
    struct Sides : juce::ListBoxModel
    {
        explicit Sides (Browser& b) : browser (b) {}
        int getNumRows() override { return browser.groups(); }
        void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
        void listBoxItemClicked (int row, const juce::MouseEvent&) override { browser.group (row); }
        Browser& browser;
    };
    struct Names : juce::ListBoxModel
    {
        explicit Names (Browser& b) : browser (b) {}
        int getNumRows() override { return browser.shown(); }
        void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
        void listBoxItemClicked (int row, const juce::MouseEvent&) override;
        void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override { browser.close(); }
        Browser& browser;
    };
    void look();
    void filter();
    void detail();
    void describe();
    void more();
    Library& library;
    Query query { *this };
    Sides sideModel { *this };
    Names nameModel { *this };
    juce::ListBox sideList { "Folders", &sideModel }, nameList { "Presets", &nameModel };
    std::vector<Side> sides;
    std::vector<int> rows;
    int side = 0, now = -1;
    bool numbers = false, sure = false, filling = false;
    std::array<juce::TextEditor, 3> info;
    std::unique_ptr<juce::AlertWindow> asker;
    juce::Rectangle<int> about;
    Tool shut { "Close", Skin::Icon::close }, save { "Save as..." }, start { "Set as default" }, copy { "Copy" }, paste { "Paste" }, options { "More" };
};
