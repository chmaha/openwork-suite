#pragma once
#include <juce_opengl/juce_opengl.h>

class Stage : public juce::Component, private juce::OpenGLRenderer
{
public:
    ~Stage() override { jassert (! context.isAttached()); }
    void cover (bool hidden);
    bool ownThread() const { return context.isAttached(); }
    int frames() const { return drawn; }
    double busy() const { return cost; }
    void refresh (double passed);
    void paint (juce::Graphics& g) override { draw (g, getLocalBounds().toFloat(), juce::jmax (1.0f, (float) juce::Component::getApproximateScaleFactorForComponent (this))); }

protected:
    void leave() { context.detach(); }
    virtual void advance (double passed) = 0;
    virtual void draw (juce::Graphics&, juce::Rectangle<float>, float scale) = 0;

private:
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
