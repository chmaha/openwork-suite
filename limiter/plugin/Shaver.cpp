#include "Shaver.h"

Shaver::Shaver (LimiterProcessor& p, Skin& skin)
    : processor (p), linkAt (p.tree, "clipat", at), linkSoft (p.tree, "clipsoft", soft), linkEdge (p.tree, "clipedge", edge), linkPower (p.tree, "clip", power)
{
    setLookAndFeel (&skin);
    setTitle ("Clipper");
    addAndMakeVisible (close);
    power.setClickingTogglesState (true);
    power.setTitle ("Clipper");
    power.setTooltip ("Flattens the tops of peaks before the limiter, so the limiter has less to turn down. Adds a little delay");
    power.setColour (juce::TextButton::buttonOnColourId, Skin::glass (0));
    addAndMakeVisible (power);
    at.setTitle ("Clip at");
    at.setTooltip ("How far a peak must pass the ceiling before it is clipped. Lower clips more");
    soft.setTitle ("Softness");
    soft.setTooltip ("Bends the sound gently into the clip level. Cleaner edges, but it reaches more of the sound");
    edge.setTitle ("Bass edge");
    edge.setTooltip ("Where the bass ends when bass and highs are treated apart");
    for (auto* d : { &at, &soft, &edge })
    {
        d->setColour (juce::Slider::rotarySliderFillColourId, Skin::glass (0));
        addAndMakeVisible (*d);
    }
    static const char* const help[] { "Clips everything together. The strongest effect, and bass peaks take some highs with them", "Clips bass and highs separately, so a bass drum leaves the highs alone. Adds 8 ms of delay at 48 kHz", "Clips only the bass and leaves the rest to the limiter. Adds 8 ms of delay at 48 kHz" };
    for (int i = 0; i < 3; ++i)
    {
        ways[i].setTooltip (help[i]);
        ways[i].setColour (juce::TextButton::buttonOnColourId, Skin::glass (0));
        ways[i].onClick = [this, i] { choose (i); };
        addAndMakeVisible (ways[i]);
    }
}

void Shaver::choose (int where)
{
    auto* p = processor.tree.getParameter ("clipwhere");
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->convertTo0to1 ((float) where));
    p->endChangeGesture();
}

void Shaver::advance()
{
    const float cut = processor.clipped();
    now = juce::jmax (cut, now * 0.86f);
    if (cut >= held) { held = cut; age = 0; }
    else if (++age > 45) held = juce::jmax (now, held - 0.08f);
    const int where = processor.pick ("clipwhere");
    for (int i = 0; i < 3; ++i) ways[i].setToggleState (where == i, juce::dontSendNotification);
    edge.setEnabled (where > 0);
    repaint();
}

void Shaver::resized()
{
    auto side = getLocalBounds().removeFromRight (280).reduced (18, 14);
    auto top = side.removeFromTop (30);
    close.setBounds (top.removeFromRight (62));
    top.removeFromRight (8);
    power.setBounds (top.removeFromRight (52));
    side.removeFromTop (16);
    for (auto& w : ways) { w.setBounds (side.removeFromTop (30)); side.removeFromTop (6); }
    side.removeFromTop (28);
    const int each = side.getWidth() / 3;
    auto row = side.removeFromTop (juce::jmin (each + 14, side.getHeight()));
    for (auto* d : { &at, &soft, &edge }) d->setBounds (row.removeFromLeft (each).reduced (2, 0));
}

void Shaver::paint (juce::Graphics& g)
{
    g.fillAll (Skin::night);
    const auto panel = getLocalBounds().removeFromRight (280);
    g.setColour (Skin::panel);
    g.fillRect (panel);
    g.setColour (Skin::rim);
    g.fillRect (panel.withWidth (1));
    g.setColour (Skin::ivory);
    g.setFont (Skin::font (15, Skin::bold));
    g.drawText ("Clipper", panel.reduced (18, 14).removeFromTop (30), juce::Justification::centredLeft);
    g.setFont (Skin::font (13));
    for (auto* d : { &at, &soft, &edge })
    {
        g.setColour (d->isEnabled() ? Skin::muted : Skin::faint);
        g.drawText (d->getTitle(), d->getBounds().withY (d->getY() - 22).withHeight (18), juce::Justification::centred);
    }
    const bool on = processor.on ("clip");
    const float level = processor.value ("clipat");
    const double bend = processor.value ("clipsoft") / 100 * 0.7;
    if (const auto words = panel.reduced (18, 12).withTop (at.getBottom() + 8); words.getHeight() > 30)
    {
        g.setColour (Skin::muted);
        g.setFont (Skin::font (12.5f));
        g.drawFittedText (! on ? "Off. The limiter works alone." : held < 0.05f ? "Nothing is clipped right now." : "Clipping up to " + juce::String (held, 1) + " dB." + (held > 4 ? " That is a lot and can sound rough." : ""), words, juce::Justification::topLeft, 3, 1.0f);
    }

    // What goes in and what comes out, in dB over the ceiling

    const auto a = graph();
    constexpr float low = -12, high = 18, roof = 15;
    const auto x = [&] (float db) { return juce::jmap (juce::jlimit (low, high, db), low, high, a.getX(), a.getRight()); };
    const auto y = [&] (float db) { return juce::jmap (juce::jlimit (low, roof, db), low, roof, a.getBottom(), a.getY()); };
    g.setFont (Skin::font (12));
    for (int db = (int) low; db <= (int) high; db += 3)
    {
        g.setColour (Skin::rim.withAlpha (db == 0 ? 0.9f : 0.4f));
        g.fillRect (x ((float) db), a.getY(), 1.0f, a.getHeight());
        if (db <= (int) roof) g.fillRect (a.getX(), y ((float) db), a.getWidth(), 1.0f);
        g.setColour (Skin::muted);
        const auto text = (db > 0 ? "+" : "") + juce::String (db);
        g.drawText (text, juce::Rectangle<float> (36, 16).withCentre ({ x ((float) db), a.getBottom() + 14 }), juce::Justification::centred);
        if (db <= (int) roof) g.drawText (text, juce::Rectangle<float> (a.getX() - 42, y ((float) db) - 8, 34, 16), juce::Justification::centredRight);
    }
    g.drawText ("dB over the ceiling, going in", a.withY (a.getBottom() + 24).withHeight (16), juce::Justification::centred);
    g.drawText ("Coming out", juce::Rectangle<float> (a.getX(), a.getY() - 24, 120, 16), juce::Justification::left);
    const auto out = [&] (float db) { return (float) juce::Decibels::gainToDecibels (openwork::limiter::Clipper::shape (juce::Decibels::decibelsToGain ((double) db), juce::Decibels::decibelsToGain ((double) level), bend)); };
    const auto tint = Skin::glass (0).withMultipliedAlpha (on ? 1.0f : 0.35f);
    juce::Path line, gone;
    for (int i = 0; i <= 240; ++i)
    {
        const float db = low + (high - low) * (float) i / 240, to = out (db);
        i == 0 ? line.startNewSubPath (x (db), y (to)) : line.lineTo (x (db), y (to));
        if (db > roof) continue;
        i == 0 ? gone.startNewSubPath (x (db), y (to)) : gone.lineTo (x (db), y (to));
    }
    gone.lineTo (x (roof), y (roof));
    gone.lineTo (x (low), y (low));
    gone.closeSubPath();
    g.setColour (tint.withMultipliedAlpha (0.12f));
    g.fillPath (gone);
    g.setColour (tint);
    g.strokePath (line, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved));
    if (! on) return;
    const auto spot = [&] (float cut, float size, float strong)
    {
        if (cut < 0.02f) return;
        float in = level;
        while (in < high && in - out (in) < cut) in += 0.05f;
        g.setColour (Skin::ivory.withAlpha (strong));
        g.fillEllipse (juce::Rectangle<float> (size, size).withCentre ({ x (in), y (out (in)) }));
    };
    spot (held, 8, 0.45f);
    spot (now, 12, 1);
}
