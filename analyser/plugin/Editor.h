#pragma once
#include "Frame.h"
#include "Pane.h"
#include "Press.h"
#include "Sight.h"
#include "Stage.h"
#include <mutex>

struct Layout { juce::String name, plan; };

class Board : public Stage, public juce::TooltipClient
{
public:
    explicit Board (AnalyserProcessor&);
    ~Board() override { leave(); }
    using Plan = openwork::analyser::Plan;
    void sync();
    void menu (int module, juce::Component* from = nullptr);
    void fill (int module);
    void say (const juce::String& words) { const std::lock_guard hold (desk); message = words; shown = 7; }
    int filled() const { return big; }
    void resized() override;
    juce::String getTooltip() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    std::vector<Plan::Cell> cells() const { const std::lock_guard hold (desk); return look.cells; }
    std::vector<Plan::Bar> bars() const { const std::lock_guard hold (desk); return look.bars; }
    openwork::analyser::Pane& pane (int i) { return *panes[(size_t) i]; }
    std::function<void (juce::PopupMenu&, juce::PopupMenu::Options)> open = [] (juce::PopupMenu& m, juce::PopupMenu::Options o) { m.showMenuAsync (o); };
    static constexpr float title = 25, gap = 6;

private:
    enum Part { nothing, body, name, dots, grow, cross, bar };
    struct Spot { Part part = nothing; int module = -1, bar = -1; bool operator== (const Spot&) const = default; };
    Spot at (juce::Point<float>) const;
    int touched (int module, juce::Point<float>) const;
    static juce::Rectangle<float> box (const openwork::analyser::Box& b) { return juce::Rectangle<double> (b.x, b.y, b.w, b.h).toFloat(); }
    static juce::Rectangle<float> button (juce::Rectangle<float>, int);
    void advance (double) override;
    void draw (juce::Graphics&, juce::Rectangle<float>, float) override;
    void lay();
    void listen();
    void change (Plan);
    void ask (AnalyserProcessor::Set);
    AnalyserProcessor& processor;
    mutable std::mutex desk;
    std::array<std::unique_ptr<openwork::analyser::Pane>, openwork::analyser::modules> panes;
    openwork::analyser::Sound sound;
    Plan plan, before;
    Plan::Look look;
    Plan::Bar held {};
    std::atomic<int> big { -1 };
    float scale = 1;
    int serial = -1;
    Spot over, pressed;
    juce::Point<float> pointer { -1, -1 };
    bool moving = false;
    int target = -1, side = -1;
    std::unique_ptr<juce::AlertWindow> question;
    juce::String message;
    double shown = 0;
};

class AnalyserEditor : public Frame
{
public:
    explicit AnalyserEditor (AnalyserProcessor&);
    ~AnalyserEditor() override { end(); }
    Board board;
    static const std::array<Layout, 7>& ready();
    std::vector<Layout> own() const;
    void load (const Layout&);
    void step (int by);
    void save (juce::String name);
    void forget (const juce::String& name);
    juce::PopupMenu layoutMenu();
    juce::PopupMenu moduleMenu();
    Paperwork report (std::vector<Piece>, const juce::String& title) const;
    Press press { *this, static_cast<Studio&> (base), [this] (std::vector<Piece> all, const juce::String& title) { return report (std::move (all), title); } };
    void toggle (int module);
    bool keyPressed (const juce::KeyPress&) override;

private:
    void place (juce::Rectangle<int>) override {}
    bool arrange (juce::Rectangle<int>) override;
    void header (juce::Rectangle<int>&) override;
    void follow() override;
    bool changed() const;
    AnalyserProcessor& processor;
    Tool earlier { "Previous layout", Skin::Icon::back }, later { "Next layout", Skin::Icon::next }, layouts { "Layout" }, freeze { "Freeze" }, restart { "Restart" }, modules { "Modules" }, paper { "Report" };
    std::unique_ptr<juce::AlertWindow> box;
};
