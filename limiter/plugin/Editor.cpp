#include "Editor.h"

using juce::Colour;

namespace
{
std::vector<Preset> factory()
{
    return { { "Default", {} },
             { "Streaming master", { { "gain", 4 }, { "ceiling", -1 }, { "style", 0 }, { "look", 1 } } },
             { "Loud master", { { "gain", 8 }, { "ceiling", -1 }, { "style", 0 }, { "look", 0.3f }, { "attack", 400 }, { "release", 250 } } },
             { "Safety net", { { "ceiling", -1 }, { "style", 5 }, { "look", 3 } } },
             { "Drum bus", { { "gain", 5 }, { "ceiling", -0.5f }, { "style", 2 }, { "attack", 600 }, { "release", 120 } } },
             { "Mix glue", { { "gain", 3 }, { "ceiling", -1 }, { "style", 4 }, { "look", 3 }, { "attack", 100 }, { "release", 300 } } },
             { "Soft and clean", { { "gain", 3 }, { "ceiling", -1 }, { "style", 3 }, { "look", 4 } } },
             { "16-bit delivery", { { "gain", 3 }, { "ceiling", -1 }, { "bits", 4 }, { "shaped", 1 } } } };
}

float decibels (float x) { return juce::Decibels::gainToDecibels (x, -100.0f); }
}

// Display

Display::Display (LimiterProcessor& p) : processor (p) { setTooltip ("Drag the white line to move the ceiling. Click anywhere else to read a peak, and click it again to clear it"); }

void Display::choose (bool covered)
{
    seconds = processor.seconds();
    aim = processor.loudnessTarget();
    const bool wanted = isShowing() && ! covered && ! failed;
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

void Display::renderOpenGL()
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
    advance (passed, getWidth());
    if (const auto target = juce::createOpenGLGraphicsContext (context, across, tall))
    {
        juce::Graphics g (*target);
        g.addTransform (juce::AffineTransform::scale (scale));
        draw (g, { (float) across / scale, (float) tall / scale });
    }
    ++drawn;
}

void Display::advance (double passed, int width)
{
    const int end = processor.trace.written(), span = total();
    constexpr double behind = 12;
    const double ahead = clock + passed * Trace::perSecond, off = end - behind - ahead;
    const double now = juce::jlimit (0.0, (double) end, std::abs (off) > Trace::perSecond / 2 ? end - behind : ahead + off * (1 - std::exp (-passed / 0.6)));
    clock = now;
    const int each = juce::jmax (1, 2 * span / juce::jmax (1, width)), first = juce::jmax (0, (int) now - span) / each;
    const float scale = (float) width / (float) span;
    wide = scale * (float) each;
    start = (float) width - (float) (scale * (now - first * each));
    shown.assign ((size_t) ((end + each - 1) / each - first), {});
    float deep = 0;
    for (int i = juce::jmax (first * each, end - Trace::size + 32); i < end; ++i)
    {
        const auto m = processor.trace.at (i);
        auto& s = shown[(size_t) (i / each - first)];
        s = { juce::jmax (s.in, m.in), juce::jmax (s.out, m.out), juce::jmax (s.down, m.down), m.loud };
        if (i > end - Trace::perSecond / 2) deep = juce::jmax (deep, m.down);
    }
    hold -= passed;
    if (deep >= strongest || hold < 0) { strongest = deep; hold = 1; }
}

void Display::paint (juce::Graphics& g) { draw (g, getLocalBounds().toFloat()); }

void Display::draw (juce::Graphics& g, juce::Rectangle<float> area)
{
    g.setGradientFill (juce::ColourGradient (Skin::dusk, area.getCentreX(), 0, Skin::night, area.getCentreX(), area.getBottom(), false));
    g.fillRect (area);
    g.setFont (Skin::font (12));
    for (int db = 0; db > (int) bottom; db -= 6)
    {
        g.setColour (Skin::rim.withAlpha (db == 0 ? 0.9f : 0.4f));
        g.fillRect (0.0f, place ((float) db), area.getWidth(), 1.0f);
        g.setColour (Skin::faint);
        g.drawText (juce::String (db), juce::Rectangle<float> (8, place ((float) db) + (db == 0 ? -15.0f : 2.0f), 40, 14), juce::Justification::left);
    }
    if (shown.size() > 1)
    {
        juce::Path in, out, down;
        const float base = area.getBottom();
        in.startNewSubPath (start, base);
        out.startNewSubPath (start, base);
        down.startNewSubPath (start, 0);
        for (size_t i = 0; i < shown.size(); ++i)
        {
            const float x = start + (float) i * wide;
            in.lineTo (x, place (decibels (shown[i].in)));
            out.lineTo (x, place (decibels (shown[i].out)));
            down.lineTo (x, juce::jmin (base, shown[i].down * area.getHeight() / 39));
        }
        const float last = juce::jmax (area.getRight(), start + (float) shown.size() * wide);
        in.lineTo (last, place (decibels (shown.back().in)));
        out.lineTo (last, place (decibels (shown.back().out)));
        down.lineTo (last, juce::jmin (base, shown.back().down * area.getHeight() / 39));
        for (auto* p : { &in, &out }) { p->lineTo (last, base); p->closeSubPath(); }
        down.lineTo (last, 0);
        down.closeSubPath();
        g.setColour (Skin::glass (4).withAlpha (0.34f));
        g.fillPath (in);
        g.setGradientFill (juce::ColourGradient (Skin::glass (3).withAlpha (0.62f), 0, place (0), Skin::glass (4).withAlpha (0.03f), 0, base, false));
        g.fillPath (out);
        g.setColour (Skin::glass (3).brighter (0.3f).withAlpha (0.8f));
        g.strokePath (out, juce::PathStrokeType (1.1f));
        g.setGradientFill (juce::ColourGradient (Skin::glass (2).withAlpha (0.80f), 0, 0, Skin::glass (0).withAlpha (0.55f), 0, area.getHeight() * 0.4f, false));
        g.fillPath (down);
        g.setColour (Skin::glass (0));
        g.strokePath (down, juce::PathStrokeType (1.3f));
        juce::Path loud;
        bool drawing = false;
        for (size_t i = 0; i < shown.size(); ++i)
        {
            const juce::Point<float> p (start + (float) i * wide, place (shown[i].loud));
            if (shown[i].loud < bottom) { drawing = false; continue; }
            if (drawing) loud.lineTo (p);
            else loud.startNewSubPath (p);
            drawing = true;
        }
        g.setColour (Skin::night.withAlpha (0.55f));
        g.strokePath (loud, juce::PathStrokeType (4.0f));
        g.setColour (Skin::ivory);
        g.strokePath (loud, juce::PathStrokeType (1.8f));
    }
    if (const float t = aim; t < 0 && t > bottom)
    {
        const float line[] { 5, 5 };
        g.setColour (Skin::ivory.withAlpha (0.55f));
        g.drawDashedLine ({ 0, place (t), area.getWidth(), place (t) }, line, 2, 1.0f);
        g.setFont (Skin::font (12));
        g.drawText ("Target " + juce::String (t, std::abs (t - std::round (t)) < 0.01f ? 0 : 1) + " LUFS", juce::Rectangle<float> (area.getRight() - 170, place (t) - 18, 160, 16), juce::Justification::right);
    }
    const float y = place (processor.value ("ceiling"));
    g.setGradientFill (juce::ColourGradient (Skin::ivory.withAlpha (0.0f), 0, y - 14, Skin::ivory.withAlpha (held ? 0.2f : 0.08f), 0, y, false));
    g.fillRect (0.0f, y - 14, area.getWidth(), 14.0f);
    g.setColour (Skin::ivory);
    g.fillRect (0.0f, y - 0.75f, area.getWidth(), 1.5f);
    g.setFont (Skin::font (13));
    g.drawText ("Ceiling " + processor.tree.getParameter ("ceiling")->getCurrentValueAsText(), juce::Rectangle<float> (area.getRight() - 170, y + 4, 160, 18), juce::Justification::right);
    if (const int spot = pinned; spot >= 0)
    {
        const float x = across (spot);
        if (x < 0) pinned = -1;
        else
        {
            auto m = processor.trace.at (spot);
            for (int i = juce::jmax (0, spot - 2); i <= spot + 2; ++i) m.down = juce::jmax (m.down, processor.trace.at (i).down);
            g.setColour (Skin::ivory.withAlpha (0.8f));
            g.fillRect (x - 0.5f, 0.0f, 1.0f, area.getHeight());
            auto card = juce::Rectangle<float> (150, 72).withPosition (x + 162 > area.getWidth() ? x - 160 : x + 10, area.getHeight() * 0.42f);
            g.setColour (Skin::night.withAlpha (0.88f));
            g.fillRoundedRectangle (card, 7);
            g.setColour (Skin::rim);
            g.drawRoundedRectangle (card, 7, 1);
            card.reduce (12, 8);
            g.setFont (Skin::font (13.5f));
            const std::pair<const char*, float> rows[] { { "Driven to", decibels (m.in) }, { "Came out at", decibels (m.out) }, { "Turned down", -m.down } };
            for (const auto& [name, v] : rows)
            {
                const auto row = card.removeFromTop (18.6f);
                g.setColour (Skin::muted);
                g.drawText (name, row, juce::Justification::left);
                g.setColour (Skin::ivory);
                g.drawText (v < -90 ? juce::String ("--") : juce::String (std::abs (v) < 0.05f ? 0.0f : v, 1) + " dB", row, juce::Justification::right);
            }
        }
    }
    g.setColour (Skin::ivory);
    g.setFont (Skin::font (28, Skin::light));
    g.drawText (juce::String (strongest < 0.05f ? 0.0f : -strongest, 1) + " dB", juce::Rectangle<float> (area.getCentreX() - 100, area.getBottom() - 52, 200, 34), juce::Justification::centred);
}

float Display::across (int moment) const { return (float) getWidth() * (float) (1 - (clock - moment) / total()); }

void Display::mouseMove (const juce::MouseEvent& e) { setMouseCursor (near (e.position.y) ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor); }

void Display::mouseDown (const juce::MouseEvent& e)
{
    held = near (e.position.y);
    if (! held)
    {
        if (pinned >= 0 && std::abs (across (pinned) - e.position.x) < 10) { pinned = -1; return; }
        const double step = (double) total() / juce::jmax (1, getWidth());
        const int at = (int) (clock - (getWidth() - e.position.x) * step), reach = juce::jmax (2, (int) (6 * step)), end = processor.trace.written();
        int best = -1;
        float most = 0;
        for (int i = juce::jmax (0, at - reach); i <= juce::jmin (end - 1, at + reach); ++i)
            if (const auto m = processor.trace.at (i); m.in > most) { most = m.in; best = i; }
        pinned = best;
        return;
    }
    processor.undo.beginNewTransaction();
    processor.tree.getParameter ("ceiling")->beginChangeGesture();
}

void Display::mouseDrag (const juce::MouseEvent& e)
{
    if (! held) return;
    auto* p = processor.tree.getParameter ("ceiling");
    const float db = juce::jmap (e.position.y, (float) getHeight(), 0.0f, bottom, 3.0f);
    p->setValueNotifyingHost (p->convertTo0to1 (juce::jlimit (-30.0f, 0.0f, (float) juce::roundToInt (db * 10) / 10)));
}

void Display::mouseUp (const juce::MouseEvent&)
{
    if (held) processor.tree.getParameter ("ceiling")->endChangeGesture();
    held = false;
}

// Levels

Levels::Levels (LimiterProcessor& p) : processor (p) { setTitle ("Levels"); setMouseCursor (juce::MouseCursor::PointingHandCursor); }

void Levels::refresh (double passed)
{
    for (size_t c = 0; c < 2; ++c)
    {
        const float db = juce::jmax (-80.0f, decibels (processor.peak ((int) c)));
        level[c] = juce::jmax (db, level[c] - (float) (44 * passed));
        hold[c] = juce::jmax (db, hold[c] - (float) (8 * passed));
    }
    peak = decibels (processor.highest);
    down = processor.deepest;
    repaint();
}

void Levels::mouseDown (const juce::MouseEvent&)
{
    processor.restartMeters();
}

void Levels::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat().reduced (16, 14);
    g.setGradientFill (juce::ColourGradient (Colour (0xff191b2c), 0, 0, Colour (0xff10121d), 0, (float) getHeight(), false));
    g.fillRect (getLocalBounds());
    g.setColour (Skin::rim);
    g.fillRect (0, 0, 1, getHeight());
    auto bars = area.removeFromLeft (30);
    for (size_t c = 0; c < 2; ++c)
    {
        const auto bar = juce::Rectangle<float> (bars.getX() + (float) c * 16, bars.getY(), 13, bars.getHeight());
        const auto place = [&] (float db) { return juce::jmap (juce::jlimit (-60.0f, 0.0f, db), -60.0f, 0.0f, bar.getBottom(), bar.getY()); };
        g.setColour (Skin::raised);
        g.fillRoundedRectangle (bar, 2.5f);
        juce::ColourGradient light (Skin::glass (2), 0, bar.getY(), Skin::glass (4), 0, bar.getBottom(), false);
        light.addColour (0.1, Skin::glass (0));
        light.addColour (0.35, Skin::glass (3));
        g.setGradientFill (light);
        g.fillRoundedRectangle (bar.withTop (place (level[c])), 2.5f);
        g.setColour (Skin::ivory.withAlpha (0.8f));
        if (hold[c] > -60) g.fillRect (bar.withTop (place (hold[c])).withHeight (1.5f));
    }
    area.removeFromLeft (16);
    const auto number = [] (float v) { return v <= -70 ? juce::String ("--") : juce::String (std::abs (v) < 0.05f ? 0.0f : v, 1); };
    const std::array<std::tuple<const char*, juce::String, const char*>, 5> rows { { { "Integrated", number (processor.loudness.whole), "LUFS" }, { "Short term", number (processor.loudness.recent), "LUFS" }, { "Momentary", number (processor.loudness.momentary), "LUFS" },
        { "True peak", number (peak), "dBTP" }, { "Most reduction", juce::String (down < 0.05f ? 0.0f : -down, 1), "dB" } } };
    const float each = juce::jmin (66.0f, (area.getHeight() - 76) / 5);
    for (size_t i = 0; i < rows.size(); ++i)
    {
        auto row = area.removeFromTop (each);
        g.setColour (Skin::muted);
        g.setFont (Skin::font (12.5f));
        g.drawText (std::get<0> (rows[i]), row.removeFromTop (16), juce::Justification::left);
        g.setColour (i == 3 && peak > 0.005f ? Skin::glass (2) : Skin::ivory);
        g.setFont (Skin::font (i == 0 ? 30.0f : 23.0f, i == 0 ? Skin::medium : Skin::light));
        const auto line = row.removeFromTop (32);
        g.drawText (std::get<1> (rows[i]), line, juce::Justification::left);
        g.setColour (Skin::faint);
        g.setFont (Skin::font (12));
        g.drawText (std::get<2> (rows[i]), line, juce::Justification::right);
    }
    g.setColour (Skin::faint);
    g.setFont (Skin::font (12));
    g.drawText ("Click to restart", getLocalBounds().toFloat().reduced (16, 14).withTrimmedLeft (46).removeFromBottom (28), juce::Justification::centredLeft);
}

// Target

Target::Target (LimiterProcessor& p) : processor (p)
{
    addAndMakeVisible (choice);
    addAndMakeVisible (match);
    choice.setTooltip ("The loudness you are aiming for. It is drawn as a dashed line");
    match.setTooltip ("Sets Gain from what has been heard so far to reach the target. Play a loud part first, and press it again to get closer");
    choice.onClick = [this] { menu(); };
    match.onClick = [this] { processor.match(); };
}

void Target::menu()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&getLookAndFeel());
    const float now = processor.loudnessTarget();
    for (auto [v, name] : { std::pair { -9.0f, "-9 LUFS, loud" }, std::pair { -14.0f, "-14 LUFS, most streaming" }, std::pair { -16.0f, "-16 LUFS, podcasts and Apple Music" }, std::pair { -23.0f, "-23 LUFS, European broadcast" }, std::pair { -24.0f, "-24 LUFS, American broadcast" } })
        m.addItem (name, true, std::abs (now - v) < 0.01f, [this, v = v] { processor.aimFor (v); });
    m.addSeparator();
    m.addItem ("Other...", [this] { ask(); });
    m.addItem ("No target", true, now >= 0, [this] { processor.aimFor (0); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (choice));
}

void Target::ask()
{
    box = std::make_unique<juce::AlertWindow> ("Loudness target", "In LUFS, from -40 to -5", juce::MessageBoxIconType::NoIcon, this);
    box->addTextEditor ("lufs", juce::String (juce::jmin (-5.0f, processor.loudnessTarget()), 1));
    box->addButton ("Set", 1, juce::KeyPress (juce::KeyPress::returnKey));
    box->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    box->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<Target> (this)] (int chosen)
    {
        if (safe == nullptr || safe->box == nullptr) return;
        if (const float v = safe->box->getTextEditorContents ("lufs").getFloatValue(); chosen == 1 && v < 0) safe->processor.aimFor (juce::jlimit (-40.0f, -5.0f, v));
        safe->box->setVisible (false);
    }));
}

void Target::refresh()
{
    const float t = processor.loudnessTarget(), now = processor.loudnessNow();
    juce::String text = "No target";
    if (t < 0)
    {
        text = juce::String (t, std::abs (t - std::round (t)) < 0.01f ? 0 : 1) + " LUFS";
        if (now > -70) text << "  " << (now - t >= 0.05f ? "+" : "") << juce::String (std::abs (now - t) < 0.05f ? 0.0f : now - t, 1);
    }
    if (choice.getButtonText() != text) choice.setButtonText (text);
    match.setEnabled (t < 0 && processor.canMatch());
}

void Target::resized()
{
    auto r = getLocalBounds();
    match.setBounds (r.removeFromRight (56));
    r.removeFromRight (6);
    choice.setBounds (r);
}

// Editor

LimiterEditor::LimiterEditor (LimiterProcessor& p) : AudioProcessorEditor (p), library (p.tree, "Limiter", factory()), display (p), processor (p), levels (p), target (p)
{
    setLookAndFeel (&skin);
    constexpr std::array<std::tuple<const char*, const char*, const char*, int>, 7> all { { { "gain", "Gain", "Drives the sound into the ceiling", 0 }, { "look", "Lookahead", "How early the volume starts to dip before a peak. Longer is cleaner, shorter is louder", 4 },
        { "attack", "Attack", "How long the sound must stay loud before the slow recovery takes over", 4 }, { "release", "Release", "How fast the slow recovery returns to full volume", 4 },
        { "fast", "Link peaks", "How far a peak on one side also turns down the other", 5 }, { "slow", "Link recovery", "How closely the two sides recover together", 5 }, { "ceiling", "Ceiling", "The level the output never passes", 3 } } };
    for (size_t i = 0; i < all.size(); ++i)
    {
        auto& k = knobs[i];
        const auto [id, name, help, tint] = all[i];
        k.slider.setLookAndFeel (&skin);
        k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 86, 22);
        k.slider.setMouseDragSensitivity (220);
        k.slider.setTitle (name);
        k.slider.setTooltip (help);
        k.slider.setColour (juce::Slider::rotarySliderFillColourId, Skin::glass (tint));
        k.label.setText (name, juce::dontSendNotification);
        k.label.setJustificationType (juce::Justification::centred);
        k.label.setFont (Skin::font (13));
        k.label.setColour (juce::Label::textColourId, Skin::muted);
        k.link = std::make_unique<Tree::SliderAttachment> (p.tree, id, k.slider);
        auto* q = p.tree.getParameter (id);
        k.slider.setDoubleClickReturnValue (true, q->convertFrom0to1 (q->getDefaultValue()));
        addAndMakeVisible (k.slider);
        addAndMakeVisible (k.label);
    }
    for (auto [box, id] : { std::pair { &style, "style" }, std::pair { &bits, "bits" } })
    {
        box->addItemList (p.tree.getParameter (id)->getAllValueStrings(), 1);
        addAndMakeVisible (*box);
    }
    bits.changeItemText (1, "No dither");
    styleLink = std::make_unique<Tree::ComboBoxAttachment> (p.tree, "style", style);
    bitsLink = std::make_unique<Tree::ComboBoxAttachment> (p.tree, "bits", bits);
    bits.setTooltip ("Adds a trace of noise when exporting to a lower bit depth. Use it last");
    for (auto [button, id, help, tint] : { std::tuple { &truePeak, "true", "Also keeps peaks between samples under the ceiling", 3 }, std::tuple { &unity, "unity", "Takes the gain back off, so loudness does not sway your judgement. Turn off before export", 0 },
                                           std::tuple { &removed, "removed", "Hear only what the limiter takes away", 2 }, std::tuple { &offset, "offset", "Removes a constant offset below 4 Hz", 4 }, std::tuple { &shaped, "shaped", "Moves dither noise to where the ear is least sensitive. Works at 44.1 and 48 kHz", 5 },
                                           std::tuple { &bypass, "bypass", "Bypass", 2 } })
    {
        button->setClickingTogglesState (true);
        button->setTooltip (help);
        button->setColour (juce::TextButton::buttonOnColourId, Skin::glass (tint));
        links.push_back (std::make_unique<Tree::ButtonAttachment> (p.tree, id, *button));
        addAndMakeVisible (*button);
    }
    for (auto* b : { &undo, &redo, &back, &next, &sideA, &sideB, &preset }) addAndMakeVisible (*b);
    for (auto* b : { &undo, &redo }) b->setTooltip (b->getName());
    for (auto* b : { &sideA, &sideB }) b->setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
    undo.onClick = [&p] { p.undo.undo(); };
    redo.onClick = [&p] { p.undo.redo(); };
    back.onClick = [this] { library.step (-1); };
    next.onClick = [this] { library.step (1); };
    preset.onClick = [this] { library.showMenu (preset, skin); };
    span.setTooltip ("How much time the display shows");
    span.onClick = [this]
    {
        juce::PopupMenu m;
        m.setLookAndFeel (&skin);
        for (int s : { 5, 10, 20, 60, 300 }) m.addItem (s < 60 ? juce::String (s) + " seconds" : s == 60 ? juce::String ("1 minute") : juce::String ("5 minutes"), true, processor.seconds() == s, [this, s] { processor.showSeconds (s); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (span));
    };
    sideA.onClick = [&p] { p.chooseSide (0); };
    sideB.onClick = [&p] { p.chooseSide (1); };
    purpose.setFont (Skin::font (13));
    purpose.setColour (juce::Label::textColourId, Skin::muted);
    purpose.setJustificationType (juce::Justification::topLeft);
    purpose.setMinimumHorizontalScale (1);
    for (auto* c : std::initializer_list<juce::Component*> { &purpose, &display, &levels, &span, &target }) addAndMakeVisible (*c);
    title.attach (*this);
    setResizable (true, true);
    setResizeLimits (1000, 560, 2600, 1600);
    setSize (1120, 660);
    timerCallback();
    startTimerHz (20);
}

LimiterEditor::~LimiterEditor()
{
    stopTimer();
    for (auto& k : knobs) k.slider.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void LimiterEditor::frame (double passed)
{
    if (! display.ownThread()) display.refresh (passed);
    levels.refresh (passed);
}

void LimiterEditor::timerCallback()
{
    target.refresh();
    display.choose (title.about.isVisible());
    span.setButtonText (processor.seconds() < 60 ? juce::String (processor.seconds()) + " s" : juce::String (processor.seconds() / 60) + " min");
    const auto name = library.name() + (library.edited() ? "  (edited)" : "");
    if (preset.getButtonText() != name) preset.setButtonText (name);
    purpose.setText (openwork::limiter::styles[(size_t) juce::jlimit (0, 5, (int) processor.value ("style"))].purpose, juce::dontSendNotification);
    sideA.setToggleState (processor.side() == 0, juce::dontSendNotification);
    sideB.setToggleState (processor.side() == 1, juce::dontSendNotification);
    undo.setEnabled (processor.undo.canUndo());
    redo.setEnabled (processor.undo.canRedo());
    shaped.setEnabled (processor.value ("bits") > 0.5f && processor.canShape());
}

void LimiterEditor::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (Colour (0xff1b1d2f), 0, 0, Skin::panel, 0, 54, false));
    g.fillRect (0, 0, getWidth(), 54);
    g.setGradientFill (juce::ColourGradient (Colour (0xff191b2c), 0, (float) dock.getY(), Colour (0xff10121d), 0, (float) dock.getBottom(), false));
    g.fillRect (dock);
    g.setColour (Skin::rim.withAlpha (0.8f));
    g.fillRect (0, 53, getWidth(), 1);
    g.fillRect (dock.withHeight (1));
}

void LimiterEditor::resized()
{
    auto area = getLocalBounds();
    auto top = area.removeFromTop (54).reduced (14, 11);
    title.setBounds (top.withWidth (title.idealWidth()));
    const auto right = [&] (juce::Component& c, int wide, int gap) { c.setBounds (top.removeFromRight (wide)); top.removeFromRight (gap); };
    right (bypass, 34, 12);
    right (sideB, 30, 4);
    right (sideA, 30, 12);
    right (redo, 34, 4);
    right (undo, 34, 12);
    auto centre = juce::Rectangle<int> (300, 32).withCentre ({ getWidth() / 2, 27 });
    back.setBounds (centre.removeFromLeft (32));
    next.setBounds (centre.removeFromRight (32));
    preset.setBounds (centre.reduced (4, 0));
    dock = area.removeFromBottom (156);
    levels.setBounds (area.removeFromRight (240));
    display.setBounds (area);
    target.setBounds (levels.getX() + 62, levels.getBottom() - 78, 162, 28);
    span.setBounds (levels.getRight() - 70, levels.getBottom() - 42, 54, 28);

    auto d = dock.reduced (18, 16);
    auto left = d.removeFromLeft (170);
    style.setBounds (left.removeFromTop (34));
    left.removeFromTop (8);
    purpose.setBounds (left.expanded (4, 0));
    d.removeFromLeft (12);
    auto end = d.removeFromRight (206);
    const auto pair = [&] (juce::Component& a, juce::Component& b) { auto row = end.removeFromTop (34); end.removeFromTop (10); a.setBounds (row.removeFromLeft (100)); b.setBounds (row.removeFromRight (100)); };
    pair (truePeak, unity);
    pair (removed, offset);
    pair (bits, shaped);
    d.removeFromRight (12);
    const int each = d.getWidth() / (int) knobs.size();
    for (auto& k : knobs)
    {
        auto r = d.removeFromLeft (each).reduced (0, 4);
        k.label.setBounds (r.removeFromTop (18));
        k.slider.setBounds (r);
    }
}
