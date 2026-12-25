#pragma once
#include "Frame.h"
#include "Processor.h"
#include <mutex>

class Ear : public Stage, private juce::AudioProcessorParameter::Listener
{
public:
    using P = CompressorProcessor;
    explicit Ear (P&);
    ~Ear() override { watch (-1); leave(); }
    using Group = std::array<bool, P::bands>;
    bool inGroup (int band) const { return band >= 0 && group[(size_t) band]; }
    int picked() const { return (int) std::count (group.begin(), group.end(), true); }
    void pick (int band, bool add);
    void pickAll();
    void removeGroup();
    void copy() const;
    void paste();
    void follow();
    int chosen() const { return selected; }
    void choose (int band);
    int add (juce::Point<float>);
    void remove (int band);
    void choices (P::Field, juce::Component& under);
    juce::Point<float> node (int band) const;
    int areaAt (juce::Point<float>) const;
    float lineAt (float x) const;
    void pickRun (int to);
    int bandAt (juce::Point<float>) const;
    std::function<void()> changed;

    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    struct Look { int selected = -1, over = -1, held = -1; Group group {}; juce::Rectangle<float> box; };
    void parameterValueChanged (int index, float) override;
    void parameterGestureChanged (int index, bool starting) override;
    void watch (int band);
    void each (P::Field, float);
    static bool holds();
    using Curve = std::function<double (double)>;
    bool used (int band) const { return processor.value (band, P::used) > 0.5f; }
    double rate() const { return processor.getSampleRate() > 0 ? processor.getSampleRate() : 48000; }
    float toX (double hz) const { return after.toX (getLocalBounds().toFloat(), hz); }
    double toHz (float x) const { return after.toHz (getLocalBounds().toFloat(), x); }
    float toY (double db) const { return (float) (getHeight() * (0.48 - db * 0.0135)); }
    double toDb (float y) const { return (0.48 - y / getHeight()) / 0.0135; }
    double height (int band) const;
    void raise (int band, double db);
    void fill (juce::PopupMenu&, int band, P::Field);
    void setShape (int band, int shape);
    void nextShape();
    void nextSlope (int way, bool round);
    double levelOf (int band, double hz) const;
    void grasp (int band);
    void menu (int band);
    void share();
    void advance (double passed) override;
    void draw (juce::Graphics&, juce::Rectangle<float>, float scale) override;
    void drawGrid (juce::Graphics&, juce::Rectangle<float>) const;
    void drawReduction (juce::Graphics&, juce::Rectangle<float>) const;
    void drawNodes (juce::Graphics&) const;
    juce::Path line (const Curve&) const;
    P& processor;
    Analyser before { 20 }, after { 20 };
    History history;
    int selected = -1, over = -1, held = -1;
    double startHz = 0, startHeight = 0;
    Group group {}, kept {};
    std::array<bool, P::fields> moving {};
    std::array<std::array<float, P::fields>, P::bands> start {};
    juce::Rectangle<float> box;
    int watched = -1;
    bool drawing = false, turns = false, steady = false;
    int pressed = -1, lock = 0;
    double startQ = 1, wound = 0;
    juce::uint32 madeAt = 0;
    std::mutex guard;
    Look shared, now;
    juce::Path input, heard;
    float width = -100, sides = 0;
};
