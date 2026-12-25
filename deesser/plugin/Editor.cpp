#include "Editor.h"

using namespace openwork::deesser;

// Display

Display::Display (DeEsserProcessor& p) : processor (p), history (p) { setTooltip ("Drag the two edges to choose which highs to listen for. Drag between them to move both. Right-click for the scale"); }

int Display::grabAt (juce::Point<float> p) const
{
    if (p.y < lower().getY()) return -1;
    const float a = std::abs (p.x - edge (0)), b = std::abs (p.x - edge (1));
    if (juce::jmin (a, b) < 12) return a < b ? 0 : 1;
    return p.x > edge (0) && p.x < edge (1) ? 2 : -1;
}

void Display::mouseMove (const juce::MouseEvent& e)
{
    over = grabAt (e.position);
    setMouseCursor (over < 0 ? juce::MouseCursor::NormalCursor : over == 2 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::LeftRightResizeCursor);
}

void Display::mouseDown (const juce::MouseEvent& e)
{
    held = -1;
    if (e.mods.isPopupMenu())
    {
        juce::PopupMenu m;
        m.setLookAndFeel (&getLookAndFeel());
        Levels::scales (m, processor);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
        return;
    }
    held = grabAt (e.position);
    if (held < 0) return;
    from = e.position.x;
    low = edge (0);
    high = edge (1);
    processor.undo.beginNewTransaction();
    for (auto* id : { "low", "high" }) processor.tree.getParameter (id)->beginChangeGesture();
}

void Display::mouseDrag (const juce::MouseEvent& e)
{
    if (held < 0) return;
    const auto a = lower();
    const float left = in.toX (a, 2000), right = in.toX (a, 20000), gap = 14, shift = e.position.x - from;
    const auto write = [&] (const char* id, float x) { processor.put (id, juce::jlimit (2000.0f, 20000.0f, (float) in.toHz (a, x))); };
    if (held == 0) write ("low", juce::jlimit (left, high - gap, low + shift));
    if (held == 1) write ("high", juce::jlimit (low + gap, right, high + shift));
    if (held == 2)
    {
        const float d = juce::jlimit (left - low, right - high, shift);
        write ("low", low + d);
        write ("high", high + d);
    }
}

void Display::mouseUp (const juce::MouseEvent&)
{
    if (held >= 0) for (auto* id : { "low", "high" }) processor.tree.getParameter (id)->endChangeGesture();
    held = -1;
}

void Display::advance (double passed)
{
    history.advance (passed, upper().getWidth());
    in.advance (processor.before, passed);
    out.advance (processor.after, passed);
    ear.advance (processor.ear, passed);
    const auto near = [passed] (float& v, float to, double time) { v += (to - v) * (float) (1 - std::exp (-passed / time)); };
    near (even, processor.evenly, processor.evenly > even ? 0.02 : 0.5);
    for (size_t i = 0; i < level.size(); ++i)
    {
        const float now = processor.bandLevel[i], down = processor.bandCut[i];
        near (level[i], now, now > level[i] ? 0.02 : 0.5);
        near (cut[i], down, down > cut[i] ? 0.02 : 0.5);
    }
}

// The bands of the S against the line that Threshold and Colour set

void Display::drawShape (juce::Graphics& g, juce::Rectangle<float> a) const
{
    const auto s = processor.settings();
    if (s.shaping <= 0) return;
    const auto y = [&] (double db) { return juce::jmap ((float) juce::jlimit (-84.0, 0.0, db), -84.0f, 0.0f, a.getBottom(), a.getY() + 14); };
    const auto wanted = [&] (double hz) { return Shaper::line (s.colour, hz, juce::jmax (-72.0, s.threshold)); };
    const double step = std::exp2 (1.0 / 6);
    for (size_t i = 0; i < level.size(); ++i)
    {
        const double hz = Shaper::hertz ((int) i);
        if (hz < s.low / 1.2 || hz > s.high * 1.2) continue;
        const float left = in.toX (a, hz / step) + 2, right = in.toX (a, hz * step) - 2, top = y (level[i]), line = y (wanted (hz));
        g.setColour (Skin::glass (4).withAlpha (0.35f));
        g.fillRect (juce::Rectangle<float> (left, juce::jmax (top, line), right - left, a.getBottom() - juce::jmax (top, line)));
        if (top < line)
        {
            g.setColour (Skin::glass (2).withAlpha (0.55f));
            g.fillRect (juce::Rectangle<float> (left, top, right - left, line - top));
        }
        if (cut[i] < 0.05f) continue;
        const float down = y (level[i] - cut[i]);
        g.setColour (Skin::ivory);
        g.fillRect (left, down - 1, right - left, 2.0f);
        g.setFont (Skin::font (12));
        g.drawText ("-" + juce::String (cut[i], 1), juce::Rectangle<float> (left - 10, juce::jmax (a.getY() + 2, top - 17), right - left + 20, 14), juce::Justification::centred);
    }
    size_t worst = 0, bands = 0;
    float others = 0;
    for (size_t i = 0; i < cut.size(); ++i)
    {
        if (cut[i] > cut[worst]) worst = i;
        others += cut[i];
        const double hz = Shaper::hertz ((int) i);
        bands += hz >= s.low / 1.2 && hz <= s.high * 1.2;
    }
    if (cut[worst] >= 0.05f && bands > 1)
    {
        const auto text = "Worst peak " + juce::String (Shaper::hertz ((int) worst) / 1000, 1) + " kHz  -" + juce::String (cut[worst] + even, 1) + " dB     Rest of the S  -" + juce::String ((others - cut[worst]) / (float) (bands - 1) + even, 1) + " dB";
        g.setColour (Skin::ivory.withAlpha (0.85f));
        g.setFont (Skin::font (13));
        g.drawText (text, a.withHeight (22).translated (14, 6), juce::Justification::centredLeft);
    }
    juce::Path wish, dashed;
    const float from2 = in.toX (a, juce::jmax (2200.0, s.low / 1.2)), to2 = in.toX (a, juce::jmin (18000.0, s.high * 1.2));
    wish.startNewSubPath (from2, y (wanted (in.toHz (a, from2))));
    wish.lineTo (to2, y (wanted (in.toHz (a, to2))));
    const float dashes[] { 6, 5 };
    juce::PathStrokeType (1.8f).createDashedStroke (dashed, wish, dashes, 2);
    g.setColour (Skin::ivory.withAlpha (0.9f));
    g.fillPath (dashed);
}

void Display::draw (juce::Graphics& g, juce::Rectangle<float> area, float)
{
    g.setGradientFill (juce::ColourGradient (Skin::dusk, area.getCentreX(), 0, Skin::night, area.getCentreX(), area.getBottom(), false));
    g.fillRect (area);
    history.draw (g, upper(), false, Skin::glass (4), Skin::glass (3), (float) processor.view ("depth", 60), true);

    const auto a = lower();
    const double rate = juce::jmax (8000.0, processor.getSampleRate());
    g.setColour (Skin::night.withAlpha (0.6f));
    g.fillRect (a);
    in.grid (g, a);
    g.setColour (Skin::glass (4).withAlpha (0.3f));
    g.fillPath (in.path (a, rate, true));
    g.setColour (Skin::glass (0).withAlpha (0.22f));
    g.fillPath (ear.path (a, rate, true));
    g.setColour (Skin::glass (3).brighter (0.2f).withAlpha (0.9f));
    g.strokePath (out.path (a, rate, false), juce::PathStrokeType (1.3f));

    if (rate != shapedRate) shape.prepare (shapedRate = rate);
    shape.set (processor.settings());
    float most = 0;
    for (float x = a.getX(); x <= a.getRight(); x += 3) most = juce::jmax (most, (float) shape.heard (juce::jmin (rate * 0.49, in.toHz (a, x))));
    juce::Path band;
    band.startNewSubPath (a.getX(), a.getBottom());
    for (float x = a.getX(); x <= a.getRight(); x += 3) band.lineTo (x, juce::jmap (juce::jlimit (-48.0f, 0.0f, (float) shape.heard (juce::jmin (rate * 0.49, in.toHz (a, x))) - most), -48.0f, 0.0f, a.getBottom(), a.getY() + 14));
    band.lineTo (a.getRight(), a.getBottom());
    band.closeSubPath();
    const float push = juce::jlimit (0.0f, 1.0f, processor.now / juce::jmax (1.0f, processor.value ("range")));
    g.setGradientFill (juce::ColourGradient (Skin::glass (0).withAlpha (0.16f + 0.3f * push), 0, a.getY(), Skin::glass (0).withAlpha (0.03f), 0, a.getBottom(), false));
    g.fillPath (band);
    g.setColour (Skin::glass (0).withAlpha (0.9f));
    g.strokePath (band, juce::PathStrokeType (1.4f));
    drawShape (g, a);
    for (int i = 0; i < 2; ++i)
    {
        const float x = edge (i);
        g.setColour (Skin::glass (0).withAlpha (0.5f));
        g.fillRect (x - 0.5f, a.getY() + 8, 1.0f, a.getHeight() - 8);
        const auto grip = Skin::lozenge ({ x, a.getY() + a.getHeight() * 0.45f }, 9);
        g.setColour (Skin::night);
        g.fillPath (grip);
        g.setColour (over == i ? Skin::ivory : Skin::glass (0));
        g.strokePath (grip, juce::PathStrokeType (2.2f));
    }
    g.setColour (Skin::rim);
    g.fillRect (a.getX(), a.getY(), a.getWidth(), 1.0f);
}

// Editor

DeEsserEditor::DeEsserEditor (DeEsserProcessor& p)
    : Frame (p, "Softens sharp S sounds and harsh highs", { "De-ess", "Sidechain and balance", "Thumps", "Colour" },
             { { "mode", "Mode", "Voice reacts only when the highs stand out, as they do in an S. Everything reacts to all highs. Voice at any level looks only at how far the highs stand out, so a whispered S counts like a shouted one", 0, 0 },
               { "cut", "Turns down", "The whole sound stays natural on a single voice. Only the highs is better for a full mix. It keeps the phase as it is and adds 4 ms of delay, the choice without delay turns the phase a little", 0, 0 },
               { "input", "Input", "Level coming in, before the threshold", 3, 0 }, { "threshold", "Threshold", "Highs louder than this are turned down. The louder they are, the more. All the way down, every S is turned down alike", 0, 0 }, { "contrast", "Stands out", "Voice only: how far the highs must stand out from the vowels to count as an S. Turn it up for a bright voice, down for a dark one", 0, 0 }, { "range", "Range", "The most that is ever taken away", 2, 0 },
               { "low", "Low edge", "Where the band it listens to begins", 3, 0 }, { "high", "High edge", "Where that band ends. At 20 kHz it stays open", 3, 0 },
               { "look", "Lookahead", "Starts turning down this much before the S. Works when Look ahead is on", 5, 0 }, { "ahead", "Look ahead", "Lets it start before the S. Adds 15 ms of delay, which the host makes up for", 5, 0, Item::left }, { "output", "Output", "Level going out", 3, 0 },
               { "listen", "Hear band", "Hear only the highs it listens to", 3, 0 }, { "caught", "Hear caught", "Hear every sound that sets it off, at full level. Range must be above zero", 0, 0 }, { "removed", "Removed", "Hear only what is taken away", 2, 0 },
               { "external", "Sidechain input", "Listen to the sidechain input instead of this track", 3, 1, Item::left },
               { "side", "Level", "Turns up what it listens to", 0, 1 }, { "link", "Stereo link", "At 100 % both sides hear the middle of the sound and always turn down together", 5, 1 }, { "only", "Sides or middle", "Turn it right to work more and more on the middle only, left for the sides only. In the centre it works on both", 5, 1 }, { "inputbalance", "Input balance", "Turns down the left or right side on the way in", 3, 1 }, { "outputbalance", "Output balance", "Turns down the left or right side on the way out", 3, 1 },
               { "colour", "Colour", "The shape the S should have. Soft falls towards the highs, Sharp rises, Balanced stays level", 2, 3 },
               { "shaping", "Shaping", "At 0 % every S is turned down evenly. Turned up, only what sticks out of the wanted shape is, so whistling peaks go first and the S keeps its air. It only cuts, by at most Range. Threshold moves the line", 2, 3 },
               { "thumps", "Thumps", "The most the lows are turned down when a P or T blows into the microphone. At zero it is off. Made for a single voice: drums and bass set it off too", 2, 2 }, { "thumpsbelow", "Below", "Only sound below this is turned down", 3, 2 }, { "thumpsmargin", "Stands out", "How far the lows must stand out from the rest of the voice to count as a thump. Turn it up if a deep voice sets it off", 0, 2 } }),
      display (p), suggest (p, skin)
{
    add (display);
    addAndMakeVisible (suggest.door);
    addChildComponent (suggest);
    suggest.changed = [this] { follow(); };
    for (const char* id : { "listen", "caught", "removed" })
        if (auto* b = dynamic_cast<juce::Button*> (&control (id)))
            b->onClick = [this, id, b]
            {
                if (! b->getToggleState()) return;
                for (const char* other : { "listen", "caught", "removed" })
                    if (juce::StringRef (other) != juce::StringRef (id)) base.put (other, 0);
            };
    showsAll = true;
    slim = { 1040, 340 };
    briefly ({ "listen" });
    trade ("input", "output");
    begin (1120, 680);
}

void DeEsserEditor::place (juce::Rectangle<int> area)
{
    display.setBounds (area);
    strip.removeFromRight (6);
    suggest.door.setBounds (strip.removeFromRight (76));
    suggest.setBounds (area);
}

void DeEsserEditor::follow()
{
    display.follow();
    for (const char* id : { "inputbalance", "outputbalance", "only" }) enable (id, ! alone());
    enable ("link", ! alone() && std::abs (base.value ("only")) < 0.5f);
    enable ("look", base.on ("ahead"));
    enable ("threshold", base.pick ("mode") != 2 || base.value ("shaping") > 0);
    enable ("colour", base.value ("shaping") > 0);
    enable ("contrast", base.pick ("mode") != 1);
    if (compact()) suggest.turn (false);
    suggest.door.setVisible (! compact());
    display.setVisible (! compact() && ! suggest.open());
    span.setVisible (! compact());
}

void DeEsserEditor::moved (double) { suggest.advance(); ring ("threshold", static_cast<DeEsserProcessor&> (base).loud); }

juce::String DeEsserEditor::note() { return {}; }
