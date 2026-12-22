#pragma once
#include "Processor.h"
#include "Skin.h"
#include <juce_dsp/juce_dsp.h>

class Graph : public juce::Component
{
public:
    explicit Graph (EqProcessor&);
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override { backdrop = {}; }
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void choose (int band);
    void remove (int band);
    void removeGroup();
    void copy() const;
    void paste();
    void selectAll();
    bool inGroup (int band) const { return band >= 0 && group[(size_t) band]; }
    bool frozen = false;
    juce::Point<float> handle (int band) const;
    juce::Point<float> onLine (float x) const;
    int chosen() const { return selected; }
    std::function<void()> changed;

private:
    static constexpr int order = 13, length = 1 << order;
    using Spectrum = std::vector<float>;

    float toX (double hz) const { return (float) (std::log (hz / 10) / std::log (2200.0) * getWidth()); }
    double toHz (float x) const { return 10 * std::pow (2200.0, x / getWidth()); }
    float toY (double db) const { return (float) (getHeight() * (0.5 - db / (2 * span))); }
    double toDb (float y) const { return (0.5 - y / getHeight()) * 2 * span; }
    double rate() const { return processor.getSampleRate() > 0 ? processor.getSampleRate() : 48000; }
    int bandAt (juce::Point<float>) const;
    int add (openwork::eq::Shape, double hz, double gain);
    bool used (int band) const { return processor.value (band, EqProcessor::on) > 0.5f; }
    void background();
    void grab (int band);
    void set (int band, EqProcessor::Field, float);
    void menu (int band);
    void look (juce::Point<float>);
    void measure();
    void analyse (const Tap&, Spectrum&);
    juce::Path trace (const Spectrum&) const;
    void drawBackdrop();
    int edgeAt (juce::Point<float>) const;
    void drawRange (juce::Graphics&) const;
    void drawReadout (juce::Graphics&, int band) const;

    EqProcessor& processor;
    int selected = -1, dragged = -1, hovered = -1, edge = -1;
    float ghost = -1;
    std::array<bool, openwork::eq::maxBands> group {};
    std::array<float, openwork::eq::maxBands> startFrequency {}, startGain {};
    juce::Rectangle<float> lasso;
    double span = 14.4, wantedSpan = 14.4;
    juce::dsp::FFT fft { order };
    juce::dsp::WindowingFunction<float> hann { (size_t) length, juce::dsp::WindowingFunction<float>::hann };
    std::vector<float> work;
    Spectrum pre, post;
    std::vector<double> total;
    std::vector<std::vector<double>> single;
    juce::Image backdrop;
};
