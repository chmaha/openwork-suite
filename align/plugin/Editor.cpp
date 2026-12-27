#include "Editor.h"
#include "Numbers.h"

using juce::Rectangle;
using namespace openwork::align;

static constexpr int gap = 8;

static void card (juce::Graphics& g, Rectangle<float> r)
{
    g.setColour (Skin::panel);
    g.fillRoundedRectangle (r, 10);
    g.setColour (Skin::rim.withAlpha (0.7f));
    g.drawRoundedRectangle (r.reduced (0.5f), 10, 1);
}

// Hills

void Hills::mouseDrag (const juce::MouseEvent& e)
{
    if (processor.view()->answer.passages.empty() || e.getNumberOfClicks() > 1) return;
    processor.place (juce::jlimit (first, last(), first + (e.position.x - edge) / ((float) getWidth() - 2 * edge) * (last() - first)));
}

void Hills::mouseDoubleClick (const juce::MouseEvent&) { processor.byFinder(); }

void Hills::advance (double)
{
    view = processor.view();
    mark = processor.mark();
    later = processor.value ("later");
    taking = processor.listening();
    deaf = processor.deaf();
    end = juce::jmax (mark + later, view->tape / metre) > 58 ? latest : 60;
}

void Hills::draw (juce::Graphics& g, Rectangle<float> all, float)
{
    g.fillAll (Skin::panel);
    if (view == nullptr) return;
    const auto& a = view->answer;
    const float top = 44, base = all.getHeight() * 0.66f, rows = base + 62, low = all.getHeight() - 18, right = all.getWidth() - edge;
    const auto words = [&g] (const juce::String& t, float x, float y, float wide, juce::Colour c, float size, juce::Justification j = juce::Justification::centredLeft)
    {
        g.setColour (c);
        g.setFont (Skin::font (size));
        g.drawText (t, Rectangle<float> (j == juce::Justification::centred ? x - wide / 2 : x, y - 8, wide, 16), j);
    };
    if (a.passages.empty())
    {
        g.setColour (Skin::ivory);
        g.setFont (Skin::font (20, Skin::light));
        g.drawText (deaf ? "The main pair does not arrive" : taking ? "Listening. " + juce::String (juce::roundToInt (100 * view->part)) + " % of the first passage" : juce::String ("Press Listen and play a passage where this instrument is heard"), all.withTrimmedBottom (30), juce::Justification::centred);
        g.setColour (Skin::muted);
        g.setFont (Skin::font (14));
        g.drawText (taking && ! deaf ? "Silence is left out" : "Send the main pair to the sidechain of this plugin", all.withTrimmedTop (30), juce::Justification::centred);
        return;
    }
    g.setColour (Skin::ivory.withAlpha (0.03f));
    g.fillRect (edge, top, toX (0) - edge, base - top);
    g.fillRect (edge, rows - 18, toX (0) - edge, low - rows + 18);
    const auto upright = [&] (float x, float wide)
    {
        g.fillRect (x, top, wide, base - top);
        g.fillRect (x, rows - 18, wide, low - rows + 18);
    };
    words ("Main pair hears it first", edge + 6, 24, 180, Skin::faint, 12);
    words ("Sound reaching the main pair after this microphone", toX (0) + 8, 24, 380, Skin::muted, 13);
    if (view->tape > 0)
    {
        const float x = toX (juce::jmin (last(), view->tape / metre));
        g.setColour (Skin::glass (1).withAlpha (0.1f));
        g.fillRect (toX (0), top, x - toX (0), base - top);
        g.setColour (Skin::glass (1));
        g.fillRect (x, top, 1.4f, base - top);
        words ("tape: " + fixed (view->tape, 1) + " m", x + 6, top + 10, 100, Skin::glass (1), 12);
    }
    for (int t = -20; t <= (int) last(); t += 10)
    {
        g.setColour (Skin::rim.withAlpha (t == 0 ? 0.9f : 0.35f));
        upright (toX (t) - 0.5f, 1);
    }

    juce::Path hill;
    for (float x = edge; x <= right; x += 1.5f)
    {
        const double p = (first + (x - edge) / (right - edge) * (last() - first) - earliest) / grain;
        const auto i = (size_t) juce::jlimit (0, points - 2, (int) p);
        const float v = a.curve[i] + (float) (p - (double) i) * (a.curve[i + 1] - a.curve[i]);
        const float y = base - juce::jlimit (0.0f, 1.0f, v) * (base - top) * 0.94f;
        if (x == edge) hill.startNewSubPath (x, y); else hill.lineTo (x, y);
    }
    auto body = hill;
    body.lineTo (right, base);
    body.lineTo (edge, base);
    body.closeSubPath();
    g.setColour (Skin::glass (4).withAlpha (0.16f));
    g.fillPath (body);
    g.setColour (Skin::glass (4));
    g.strokePath (hill, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved));
    g.setColour (Skin::rim);
    g.fillRect (edge, base, right - edge, 1.0f);

    if (mark >= 0)
    {
        g.setColour (Skin::glass (1));
        upright (toX (mark + later) - 0.7f, 1.4f);
    }
    g.setColour (Skin::ivory);
    upright (toX (mark) - 0.9f, 1.8f);
    g.fillEllipse (Rectangle<float> (12, 12).withCentre ({ toX (mark), top - 6 }));

    const auto label = [&] (const juce::String& t, double ms, float y, juce::Colour c) { words (t, toX (ms), y, 46, c, 12, juce::Justification::centred); };
    for (int t = -20; t <= (int) last(); t += 10) label (juce::String (t) + " ms", t, base + 14, Skin::muted);
    for (int m = 0; m / metre < last() - 1; m += last() > 60 ? 4 : 2) label (juce::String (m) + " m", m / metre, base + 31, Skin::faint);
    words ("Each passage", edge + 6, rows - 6, 120, Skin::faint, 12);
    const auto many = (float) a.passages.size();
    for (size_t i = 0; i < a.passages.size(); ++i)
    {
        const double p = a.passages[i];
        if (p < first || p > last()) continue;
        g.setColour (Skin::glass (std::abs (p - mark) < 2 ? 3 : 0));
        g.fillEllipse (Rectangle<float> (8, 8).withCentre ({ toX (p), rows + ((float) i + 0.5f) / many * (low - rows) }));
    }
}

// What it means

void Board::refresh()
{
    const auto v = processor.view();
    const auto& a = v->answer;
    const double ms = processor.mark();
    const auto verdict = judge (a, ms);
    const auto share = juce::String (agreeing (a, ms)) + " of " + juce::String ((int) a.passages.size()) + " passages agree. ";
    juce::String t;
    int c = 0;
    switch (verdict)
    {
        case Verdict::nothing: t = processor.deaf() ? "Only this microphone is heard. In your host, send the main pair to the sidechain of this plugin." : processor.listening() ? "Keep playing. The first answer comes after 15 seconds of sound." : "Nothing was heard yet. Nothing is delayed."; c = -1; break;
        case Verdict::few: t = share + "Keep playing until there are at least three."; c = -1; break;
        case Verdict::clear: t = "Clear. " + share; c = 3; break;
        case Verdict::likely: t = "Likely, but not certain. " + share + (a.passages.size() < 6 ? "Keep playing until there are at least six." : "Listen to a part where this instrument plays alone."); break;
        case Verdict::unclear: t = "Not clear. " + share + "Many players, or a lot of other sound in this microphone. Measure with a tape, or set the line by ear."; break;
        case Verdict::room: t = "The main pair hears this sound first. " + share + "It looks like a room microphone. Better leave it as it is."; break;
    }
    t = t.trim();
    const bool any = verdict != Verdict::nothing;
    const auto n = any ? fixed (std::abs (ms), 1) : juce::String ("--"), f = any ? "about " + fixed (std::abs (ms) * metre, 1) + " m" : juce::String();
    const juce::String h = any && ms < 0 ? "The main pair is earlier by" : "The main pair is later by";
    if (t == text && n == number && f == far && h == head && c == tint) return;
    text = t; number = n; far = f; head = h; tint = c;
    repaint();
}

void Board::paint (juce::Graphics& g)
{
    auto r = getLocalBounds();
    g.setColour (Skin::muted);
    g.setFont (Skin::font (13, Skin::bold));
    g.drawText (head, r.removeFromTop (18), juce::Justification::centredLeft);
    auto big = r.removeFromTop (58);
    const auto f = Skin::font (48, Skin::light);
    g.setColour (Skin::ivory);
    g.setFont (f);
    g.drawText (number, big, juce::Justification::bottomLeft);
    if (number != "--")
    {
        g.setColour (Skin::muted);
        g.setFont (Skin::font (17));
        g.drawText ("ms", big.withTrimmedLeft ((int) juce::GlyphArrangement::getStringWidth (f, number) + 8).withTrimmedBottom (6), juce::Justification::bottomLeft);
    }
    g.setColour (Skin::muted);
    g.setFont (Skin::font (15));
    g.drawText (far, r.removeFromTop (22), juce::Justification::centredLeft);
    r.removeFromTop (8);
    const auto b = r.withHeight (juce::jmin (r.getHeight(), 84));
    g.setColour (Skin::raised.withAlpha (0.7f));
    g.fillRoundedRectangle (b.toFloat(), 8);
    g.setColour (tint < 0 ? Skin::faint : Skin::glass (tint));
    g.fillRoundedRectangle (b.toFloat().withWidth (3), 1.5f);
    g.setColour (Skin::ivory);
    g.setFont (Skin::font (13.5f));
    g.drawFittedText (text, b.reduced (12, 6), juce::Justification::centredLeft, 4, 1);
}

// Window

AlignEditor::AlignEditor (AlignProcessor& p)
    : Frame (p, "Lines a close microphone up with the main pair", {},
             { { "delay", "Delay", "How long this microphone waits for the main pair. Click the number to type it in", 4, 0 },
               { "later", "Later on purpose", "Added to the delay, so this microphone never arrives before the main pair. It counts only while Delay is on", 1, 0 },
               { "tape", "Distance", "The distance from this microphone to the main pair, if you measured it. The finder then looks no further. Click the number to type it in", 1, 0 },
               { "output", "Level", "Level of this microphone", 3, 0 },
               { "reverse", "Reverse", "Turns the wave upside down. Try both and keep the fuller sound", 0, 0 } },
             false, false),
      hills (p), board (p), processor (p)
{
    levels.setVisible (false);
    notes.setVisible (false);
    add (hills);
    addAndMakeVisible (board);
    ear.setColour (juce::TextButton::buttonOnColourId, Skin::glass (3));
    ear.setTooltip ("Press this and play. A minute with this instrument clearly heard is enough, a whole piece is better");
    ear.onClick = [&p] { p.listen (! p.listening()); };
    apply.setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
    apply.setTooltip ("Sets Delay to the white line");
    apply.onClick = [&p] { p.use(); };
    forget.setTooltip ("Forgets what was heard. Delay stays as it is");
    forget.onClick = [&p] { p.forget(); };
    for (auto* t : { &ear, &apply, &forget }) addAndMakeVisible (t);
    for (size_t i = 0; i < others.size(); ++i)
    {
        others[i].setTooltip ("Moves the white line to this hill");
        others[i].onClick = [this, i] { processor.place (places[i]); };
        addChildComponent (others[i]);
    }
    for (auto* l : { &about, &level })
    {
        l->setFont (Skin::font (13));
        l->setColour (juce::Label::textColourId, Skin::muted);
        l->setMinimumHorizontalScale (1);
        addAndMakeVisible (l);
    }
    about.setText ("Only if you know it. The finder then looks no further than this distance allows.", juce::dontSendNotification);
    begin (1240, 760, 1060, 600);
}

bool AlignEditor::arrange (Rectangle<int> area)
{
    dock = strip = {};
    area.reduce (gap, gap);
    auto below = area.removeFromBottom (170);
    area.removeFromBottom (gap);
    side = area.removeFromRight (316);
    area.removeFromRight (gap);
    hills.setBounds (area);
    auto r = side.reduced (12);
    auto row = r.removeFromBottom (30);
    ear.setBounds (row.removeFromLeft (76));
    row.removeFromLeft (6);
    forget.setBounds (row.removeFromRight (72));
    row.removeFromRight (6);
    apply.setBounds (row);
    r.removeFromBottom (8);
    board.setBounds (r.removeFromTop (board.bottom()));
    r.removeFromTop (30);
    for (size_t i = 0; i < others.size(); ++i) others[i].setBounds (r.getX() + (int) i * 73, r.getY(), 69, 28);
    const auto cut = [&] (int wide) { auto one = below.removeFromLeft (wide); below.removeFromLeft (gap); return one; };
    line = cut (330);
    tape = cut (300);
    mic = below;
    const auto inside = [] (Rectangle<int> c) { return c.reduced (6, 0).withTrimmedTop (34).withTrimmedBottom (10); };
    auto l = inside (line);
    set ("delay", l.removeFromLeft (l.getWidth() / 2).withSizeKeepingCentre (110, l.getHeight()));
    set ("later", l.withSizeKeepingCentre (118, l.getHeight()));
    l = inside (tape);
    set ("tape", l.removeFromLeft (120));
    about.setBounds (l.reduced (4, 8));
    l = inside (mic);
    set ("output", l.removeFromLeft (120));
    control ("reverse").setBounds (l.removeFromLeft (92).withSizeKeepingCentre (80, 30));
    level.setBounds (l.reduced (10, 8));
    return true;
}

void AlignEditor::paint (juce::Graphics& g)
{
    Frame::paint (g);
    card (g, side.toFloat());
    const auto name = [&g] (const char* words, Rectangle<int> r)
    {
        card (g, r.toFloat());
        g.setColour (Skin::muted);
        g.setFont (Skin::font (13, Skin::bold));
        g.drawText (words, r.reduced (13, 0).withTrimmedTop (9).withHeight (20), juce::Justification::centredLeft);
    };
    name ("Line up", line);
    name ("Measured with a tape", tape);
    name ("Microphone", mic);
    if (! others[0].isVisible()) return;
    g.setColour (Skin::muted);
    g.setFont (Skin::font (13));
    g.drawText ("Other hills", others[0].getBounds().translated (0, -24).withWidth (200).withHeight (18), juce::Justification::centredLeft);
}

void AlignEditor::follow()
{
    for (const char* id : { "delay", "later", "tape", "output", "reverse" }) show (id, true);
    enable ("later", processor.value ("delay") >= 0.005f);
    const auto v = processor.view();
    const bool any = ! v->answer.passages.empty(), on = processor.listening();
    const double ms = processor.mark();
    ear.setToggleState (on, juce::dontSendNotification);
    if (const juce::String words = on ? "Stop" : any ? "Listen on" : "Listen"; ear.getButtonText() != words) ear.setButtonText (words);
    const bool used = any && processor.inUse();
    apply.setEnabled (any && ms >= 0 && ! used);
    apply.setToggleState (used, juce::dontSendNotification);
    if (const juce::String words = used ? "In use" : "Use this delay"; apply.getButtonText() != words) apply.setButtonText (words);
    forget.setEnabled (any || on);
    size_t n = 0;
    for (const auto& h : v->answer.hills)
        if (ms >= -1 && n < others.size() && std::abs (h.ms - ms) > 1)
        {
            places[n] = h.ms;
            if (const auto t = fixed (h.ms, 1) + " ms"; others[n].getButtonText() != t) others[n].setButtonText (t);
            ++n;
        }
    const bool had = others[0].isVisible();
    for (size_t i = 0; i < others.size(); ++i) others[i].setVisible (i < n);
    if (had != others[0].isVisible()) repaint (side);
    const auto words = any ? fixed (std::abs (v->level), 1) + (v->level < 0 ? " dB below" : " dB above") + " the main pair, before any fader" : juce::String();
    if (level.getText() != words) level.setText (words, juce::dontSendNotification);
    board.refresh();
}
