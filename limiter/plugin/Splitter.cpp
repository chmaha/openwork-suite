#include "Splitter.h"

static const char* const titles[] { "Bass", "Low middle", "High middle", "Highs" };
static constexpr int tints[] { 0, 3, 2, 4 };

Splitter::Splitter (LimiterProcessor& p, Skin& skin) : processor (p), link (p.tree, "share", amount)
{
    setLookAndFeel (&skin);
    setTitle ("Bands");
    addAndMakeVisible (close);
    addAndMakeVisible (amount);
    amount.setTitle ("Amount");
    amount.setColour (juce::Slider::rotarySliderFillColourId, Skin::glass (4));
    amount.setTooltip ("How much of each peak is taken only from the range that causes it. At zero the bands are off and add no delay");
    for (int i = 0; i < count; ++i)
    {
        addAndMakeVisible (ears[i]);
        ears[i].setTitle ("Hear " + juce::String (titles[i]));
        ears[i].setTooltip ("Hear only this range");
        ears[i].setColour (juce::TextButton::buttonOnColourId, Skin::glass (tints[i]));
        ears[i].onClick = [this, i] { hear (processor.solo == i ? -1 : i); };
    }
}

Splitter::~Splitter()
{
    processor.solo = -1;
    setLookAndFeel (nullptr);
}

void Splitter::hear (int band)
{
    processor.solo = band;
    for (int i = 0; i < count; ++i) ears[i].setToggleState (i == band, juce::dontSendNotification);
}

float Splitter::across (double hz) const { const auto a = graph(); return a.getX() + a.getWidth() * (float) (std::log (hz / 20) / std::log (1000.0)); }
double Splitter::hertz (float x) const { const auto a = graph(); return 20 * std::pow (1000.0, (x - a.getX()) / a.getWidth()); }

int Splitter::near (float x) const
{
    for (int i = 0; i + 1 < count; ++i)
        if (std::abs (x - across (edge (i))) < 9) return i;
    return -1;
}

void Splitter::mouseMove (const juce::MouseEvent& e) { setMouseCursor (near (e.position.x) >= 0 && graph().contains (e.position) ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor); }

void Splitter::mouseDown (const juce::MouseEvent& e)
{
    held = graph().contains (e.position) ? near (e.position.x) : -1;
    if (held >= 0) processor.tree.getParameter (LimiterProcessor::edgeNames[held])->beginChangeGesture();
}

void Splitter::mouseDrag (const juce::MouseEvent& e)
{
    if (held < 0) return;
    auto* p = processor.tree.getParameter (LimiterProcessor::edgeNames[held]);
    p->setValueNotifyingHost (p->convertTo0to1 ((float) hertz (e.position.x)));
    repaint();
}

void Splitter::mouseUp (const juce::MouseEvent&)
{
    if (held >= 0) processor.tree.getParameter (LimiterProcessor::edgeNames[held])->endChangeGesture();
    held = -1;
}

void Splitter::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int i = graph().contains (e.position) ? near (e.position.x) : -1;
    if (i < 0) return;
    auto* p = processor.tree.getParameter (LimiterProcessor::edgeNames[i]);
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->getDefaultValue());
    p->endChangeGesture();
}

void Splitter::advance()
{
    const bool on = processor.value ("share") > 0;
    for (int i = 0; i < count; ++i)
    {
        const auto k = (size_t) i;
        const float now = processor.cutOf (i);
        cut[k] = juce::jmax (now, cut[k] * 0.86f);
        deep[k] = juce::jmax (cut[k], deep[k] - 0.05f);
        ears[i].setEnabled (on);
    }
    if (! on && processor.solo >= 0) hear (-1);
    last = juce::jmax (processor.cutOf (count), last * 0.86f);
    resized();
    repaint();
}

void Splitter::resized()
{
    auto side = getLocalBounds().removeFromRight (216).reduced (16, 14);
    close.setBounds (side.removeFromTop (30).removeFromRight (62));
    side.removeFromTop (26);
    amount.setBounds (side.removeFromTop (124).withSizeKeepingCentre (124, 124));
    const auto a = graph();
    for (int i = 0; i < count; ++i)
    {
        const float from = i == 0 ? a.getX() : across (edge (i - 1)), to = i + 1 == count ? a.getRight() : across (edge (i));
        ears[i].setBounds (juce::Rectangle<float> (juce::jmin (58.0f, to - from - 6), 28).withCentre ({ (from + to) / 2, a.getBottom() + 52 }).toNearestInt());
    }
}

void Splitter::paint (juce::Graphics& g)
{
    g.fillAll (Skin::night);
    auto panel = getLocalBounds().removeFromRight (216);
    g.setColour (Skin::panel);
    g.fillRect (panel);
    g.setColour (Skin::rim);
    g.fillRect (panel.withWidth (1));
    auto side = panel.reduced (16, 14);
    g.setColour (Skin::ivory);
    g.setFont (Skin::font (15, Skin::bold));
    g.drawText ("Bands", side.removeFromTop (30), juce::Justification::centredLeft);
    side.removeFromTop (6);
    g.setColour (Skin::muted);
    g.setFont (Skin::font (13));
    g.drawText ("Amount", side.removeFromTop (20), juce::Justification::centred);
    side.removeFromTop (130);
    const float share = processor.value ("share");
    const bool on = share > 0;
    g.setFont (Skin::font (12.5f));
    g.drawFittedText (! on ? "Off. The limiter turns everything down together and adds no extra delay." : share < 50 ? "Gentle. Bass peaks pull the highs down a little less." : share < 85 ? "Bass peaks pull the highs down much less." : "Bass peaks leave the highs alone wherever they can. This changes the tone most.", side.removeFromTop (54), juce::Justification::topLeft, 3, 1.0f);
    side.removeFromTop (6);
    if (on) g.drawFittedText ("Then together: " + juce::String (last > 0.05f ? -last : 0.0f, 1) + " dB", side.removeFromTop (20), juce::Justification::topLeft, 1, 1.0f);

    const auto a = graph();
    constexpr float most = 12;
    const auto down = [&] (float db) { return a.getY() + a.getHeight() * juce::jlimit (0.0f, 1.0f, db / most); };
    g.setFont (Skin::font (12));
    for (int db = 0; db <= (int) most; db += 3)
    {
        g.setColour (Skin::rim.withAlpha (db == 0 ? 0.9f : 0.4f));
        g.fillRect (a.getX(), down ((float) db), a.getWidth(), 1.0f);
    }
    for (int i = 0; i < count; ++i)
    {
        const auto k = (size_t) i;
        const float from = i == 0 ? a.getX() : across (edge (i - 1)), to = i + 1 == count ? a.getRight() : across (edge (i));
        const auto tint = Skin::glass (tints[i]).withMultipliedAlpha (on ? 1.0f : 0.35f);
        const juce::Rectangle<float> b (from + 3, a.getY(), to - from - 6, a.getHeight());
        g.setColour (tint.withMultipliedAlpha (0.07f));
        g.fillRect (b);
        g.setColour (tint);
        g.setFont (Skin::font (13, Skin::medium));
        g.drawText (titles[i], b.withY (a.getY() - 26).withHeight (18), juce::Justification::centred);
        if (! on) continue;
        g.setColour (tint.withMultipliedAlpha (processor.solo == i ? 0.45f : 0.26f));
        g.fillRect (b.withBottom (down (cut[k])));
        g.setColour (tint);
        g.fillRect (b.withY (down (cut[k])).withHeight (2));
        g.setColour (tint.withMultipliedAlpha (0.55f));
        g.fillRect (b.withY (down (deep[k])).withHeight (1));
        g.setColour (Skin::ivory);
        g.setFont (Skin::font (16, Skin::medium));
        g.drawText (juce::String (deep[k] > 0.05f ? -deep[k] : 0.0f, 1) + " dB", b.withY (juce::jmin (down (deep[k]) + 6, a.getBottom() - 24)).withHeight (20), juce::Justification::centred);
    }
    g.setFont (Skin::font (12));
    for (int i = 0; i + 1 < count; ++i)
    {
        const float x = across (edge (i)), hz = edge (i);
        g.setColour (held == i ? Skin::ivory : Skin::muted);
        g.fillRect (x - 0.75f, a.getY(), 1.5f, a.getHeight());
        g.fillRoundedRectangle (juce::Rectangle<float> (6, 26).withCentre ({ x, a.getCentreY() }), 3);
        g.drawText (hz < 1000 ? juce::String (juce::roundToInt (hz)) + " Hz" : juce::String (hz / 1000, 2) + " kHz", juce::Rectangle<float> (70, 16).withCentre ({ x, a.getBottom() + 16 }), juce::Justification::centred);
    }
}
