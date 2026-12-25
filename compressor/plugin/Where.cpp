#include "Where.h"
#include "Numbers.h"

using namespace openwork;

Where::Where (CompressorProcessor& p) : processor (p)
{
    level.fill (-100);
    setOpaque (true);
    setTitle ("Reduction at each frequency");
    setTooltip ("What is over the line is turned down more, what is under it less. Threshold moves the line, Spares protects the lows, the highs or a pitch");
}

void Where::advance (double passed)
{
    const auto near = [passed] (float& v, float to, double time) { v += (to - v) * (float) (1 - std::exp (-passed / time)); };
    float top = 0, sum = 0;
    int count = 0;
    for (size_t i = 0; i < level.size(); ++i)
    {
        const float in = processor.placeLevel[i], down = processor.placeTaken[i];
        near (level[i], in, in > level[i] ? 0.03 : 0.25);
        near (taken[i], down, down > taken[i] ? 0.03 : 0.2);
        top = juce::jmax (top, taken[i]);
        if (const double hz = P::placeHertz (i); hz > 4000 && hz < 14000) { sum += taken[i]; ++count; }
    }
    most = top;
    highs = sum / (float) juce::jmax (1, count);
}

void Where::draw (juce::Graphics& g, juce::Rectangle<float> a, float)
{
    g.setGradientFill (juce::ColourGradient (Skin::dusk, a.getCentreX(), 0, Skin::night, a.getCentreX(), a.getBottom(), false));
    g.fillRect (a);
    g.setFont (Skin::font (12.5f));
    for (int hz : { 50, 100, 200, 500, 1000, 2000, 5000, 10000 })
    {
        g.setColour (Skin::rim.withAlpha (0.3f));
        g.fillRect (toX (hz), 0.0f, 1.0f, a.getHeight());
        g.setColour (Skin::muted);
        g.drawText (hz < 1000 ? juce::String (hz) : juce::String (hz / 1000) + "k", juce::Rectangle<float> (toX (hz) + 5, a.getBottom() - 19, 40, 14), juce::Justification::left);
    }
    for (int db = -72; db < 0; db += 12)
    {
        g.setColour (Skin::rim.withAlpha (0.3f));
        g.fillRect (0.0f, toY (db), a.getWidth(), 1.0f);
        g.setColour (Skin::muted);
        g.drawText (juce::String (db), juce::Rectangle<float> (a.getRight() - 50, toY (db) - 15, 42, 14), juce::Justification::right);
    }

    const auto path = [&] (auto&& height)
    {
        juce::Path p;
        for (size_t i = 0; i < level.size(); ++i)
        {
            const juce::Point<float> at (toX (P::placeHertz (i)), height (i));
            if (i == 0) p.startNewSubPath (at);
            else p.lineTo (at);
        }
        return p;
    };
    const auto closed = [&] (juce::Path p, float edge)
    {
        p.lineTo (a.getRight(), edge);
        p.lineTo (0, edge);
        p.closeSubPath();
        return p;
    };
    const bool own = processor.pick ("source") == P::own;
    const auto heard = path ([&] (size_t i) { return toY (level[i]); });
    g.setColour (Skin::glass (4).withAlpha (0.16f));
    g.fillPath (closed (heard, a.getBottom()));
    g.setColour (Skin::glass (4).withAlpha (0.8f));
    g.strokePath (heard, juce::PathStrokeType (1.4f));
    if (own)
    {
        g.setColour (Skin::ivory);
        g.strokePath (path ([&] (size_t i) { return toY (level[i] - taken[i]); }), juce::PathStrokeType (2.0f));
    }
    const double threshold = processor.threshold;
    const auto line = path ([&] (size_t i) { return toY (threshold + compressor::Spread::line (P::placeHertz (i))); });
    juce::Path dashed;
    const float dashes[] { 6, 5 };
    juce::PathStrokeType (1.8f).createDashedStroke (dashed, line, dashes, 2);
    g.setColour (Skin::glass (0));
    g.fillPath (dashed);
    const auto cut = path ([&] (size_t i) { return deep (taken[i]); });
    g.setColour (Skin::glass (2).withAlpha (0.3f));
    g.fillPath (closed (cut, 0));
    g.setColour (Skin::glass (2));
    g.strokePath (cut, juce::PathStrokeType (1.8f));

    const auto row = [&] (int n, const juce::String& name, const juce::String& number, juce::Colour tint)
    {
        const auto box = juce::Rectangle<float> (232, 20).withPosition (a.getRight() - 300, a.getBottom() - 104 + 20 * (float) n);
        g.setColour (tint);
        g.setFont (Skin::font (13.5f));
        g.drawText (name, box, juce::Justification::left);
        g.setColour (Skin::ivory);
        g.drawText (number, box, juce::Justification::right);
    };
    const auto down = [] (float v) { return (v > 0.05f ? "-" : "") + fixed (v, 1) + " dB"; };
    row (0, "Most reduction", down (most), Skin::glass (2));
    row (1, "Taken from the highs", down (highs), Skin::muted);
    row (2, "Added delay", fixed (processor.placeDelay.load(), 0) + " ms", Skin::muted);
    const auto word = [&] (const juce::String& text, float x, float y, juce::Colour tint)
    {
        g.setColour (tint);
        g.setFont (Skin::font (13));
        g.drawText (text, juce::Rectangle<float> (260, 18).withPosition (x, juce::jlimit (4.0f, a.getBottom() - 40, y)), juce::Justification::left);
    };
    word ("The line set by Threshold", toX (28), toY (threshold + compressor::Spread::line (100)) - 24, Skin::glass (0));
    word (own ? "Going in" : "What it listens to", 14, a.getBottom() - 62, Skin::glass (4));
    if (own) word ("Coming out", 14, a.getBottom() - 44, Skin::ivory);
}
