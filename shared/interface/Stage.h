#pragma once
#include <juce_opengl/juce_opengl.h>

class Stage : public juce::Component, private juce::OpenGLRenderer
{
public:
    ~Stage() override { jassert (! context.isAttached()); }
    void cover (bool hidden);
    void dim (bool on) { dimmed = on; }
    bool ownThread() const { return context.isAttached(); }
    int frames() const { return drawn; }
    double busy() const { return cost; }
    void refresh (double passed);
    void paint (juce::Graphics& g) override { show (g, getLocalBounds().toFloat(), juce::jmax (1.0f, (float) juce::Component::getApproximateScaleFactorForComponent (this))); }

protected:
    void leave() { context.detach(); }
    virtual void advance (double passed) = 0;
    virtual void draw (juce::Graphics&, juce::Rectangle<float>, float scale) = 0;

private:
    void show (juce::Graphics&, juce::Rectangle<float>, float scale);
    std::atomic<bool> dimmed { false };
    void newOpenGLContextCreated() override { drawn = 0; }
    void openGLContextClosing() override {}
    void renderOpenGL() override;
    std::atomic<int> drawn { 0 };
    std::atomic<double> cost { 0 };
    int waited = 0;
    bool failed = false;
    double last = 0;
    juce::OpenGLContext context;
};
