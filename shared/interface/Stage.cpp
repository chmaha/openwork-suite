#include "Skin.h"
#include "Stage.h"

void Stage::show (juce::Graphics& g, juce::Rectangle<float> area, float scale)
{
    draw (g, area, scale);
    if (! dimmed) return;
    g.setColour (Skin::night.withAlpha (0.62f));
    g.fillRect (area);
}

void Stage::cover (bool hidden)
{
    const bool wanted = isShowing() && ! hidden && ! failed;
    if (wanted != context.isAttached())
    {
        waited = 0;
        drawn = 0;
        if (! wanted) context.detach();
        else
        {
            context.setRenderer (this);
            context.setComponentPaintingEnabled (false);
            context.setContinuousRepainting (true);
            context.setSwapInterval (1);
            context.attachTo (*this);
        }
    }
    if (context.isAttached() && drawn == 0 && ++waited > 40)
    {
        failed = true;
        context.detach();
    }
}

void Stage::refresh (double passed)
{
    if (ownThread()) return;
    advance (passed);
    repaint();
}

void Stage::renderOpenGL()
{
    double now = juce::Time::getMillisecondCounterHiRes();
    if (now - last < 5)
    {
        juce::Thread::sleep (juce::jmax (1, (int) (6 - (now - last))));
        now = juce::Time::getMillisecondCounterHiRes();
    }
    const double passed = last > 0 ? juce::jlimit (0.0, 0.25, (now - last) / 1000) : 0;
    last = now;
    const auto scale = (float) context.getRenderingScale();
    const int across = juce::roundToInt (scale * (float) getWidth()), tall = juce::roundToInt (scale * (float) getHeight());
    if (across < 1 || tall < 1) return;
    advance (passed);
    if (const auto target = juce::createOpenGLGraphicsContext (context, across, tall))
    {
        juce::Graphics g (*target);
        g.addTransform (juce::AffineTransform::scale (scale));
        show (g, { (float) across / scale, (float) tall / scale }, scale);
    }
    ++drawn;
    cost = cost + 0.1 * (juce::Time::getMillisecondCounterHiRes() - now - cost);
}
