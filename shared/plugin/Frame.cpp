#include "Fft.h"
#include "Frame.h"

using juce::Colour;

static float decibels (float x) { return juce::Decibels::gainToDecibels (x, -100.0f); }

// Levels

Levels::Levels (Base& b, bool c) : base (b), showsChange (c)
{
    setTitle ("Levels");
    match.setTooltip ("Sets Output so that the result is as loud as the input, judged from what has been heard so far");
    match.onClick = [&b] { b.match(); };
    addAndMakeVisible (match);
}

void Levels::refresh (double passed)
{
    for (size_t c = 0; c < 4; ++c)
    {
        const float db = juce::jmax (-80.0f, decibels (base.peak ((int) c)));
        level[c] = juce::jmax (db, level[c] - (float) (44 * passed));
        hold[c] = juce::jmax (db, hold[c] - (float) (8 * passed));
    }
    match.setEnabled (base.canMatch());
    repaint();
}

void Levels::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat().reduced (16, 14);
    g.setGradientFill (juce::ColourGradient (Colour (0xff191b2c), 0, 0, Colour (0xff10121d), 0, (float) getHeight(), false));
    g.fillRect (getLocalBounds());
    g.setColour (Skin::rim);
    g.fillRect (0, 0, 1, getHeight());
    auto bars = area.removeFromLeft (62);
    g.setFont (Skin::font (12.5f));
    g.setColour (Skin::muted);
    auto names = bars.removeFromTop (20);
    g.drawText ("In", names.removeFromLeft (26), juce::Justification::centredTop);
    g.drawText ("Out", names.withTrimmedLeft (8), juce::Justification::centredTop);
    for (size_t c = 0; c < 4; ++c)
    {
        const auto bar = juce::Rectangle<float> (bars.getX() + (float) c * 14 + (c > 1 ? 7.0f : 0.0f), bars.getY(), 11, bars.getHeight());
        const auto at = [&] (float db) { return juce::jmap (juce::jlimit (-60.0f, 0.0f, db), -60.0f, 0.0f, bar.getBottom(), bar.getY()); };
        g.setColour (Skin::raised);
        g.fillRoundedRectangle (bar, 2.5f);
        juce::ColourGradient light (Skin::glass (2), 0, bar.getY(), Skin::glass (4), 0, bar.getBottom(), false);
        light.addColour (0.1, Skin::glass (0));
        light.addColour (0.35, Skin::glass (3));
        g.setGradientFill (light);
        g.fillRoundedRectangle (bar.withTop (at (level[c])), 2.5f);
        g.setColour (Skin::ivory.withAlpha (0.8f));
        if (hold[c] > -60) g.fillRect (bar.withTop (at (hold[c])).withHeight (1.5f));
    }
    area.removeFromLeft (16);
    const auto number = [] (float v) { return v <= -70 ? juce::String ("--") : juce::String (std::abs (v) < 0.05f ? 0.0f : v, 1); };
    const float in = base.loudIn.whole, out = base.loudOut.whole, down = -base.deepest;
    const auto change = [&] { if (in <= -70 || out <= -70) return juce::String ("--"); const float v = std::abs (out - in) < 0.05f ? 0.0f : out - in; return (v > 0 ? "+" : "") + juce::String (v, 1); };
    std::vector<std::tuple<const char*, juce::String, const char*>> rows { { "Loudness in", number (in), "LUFS" }, { "Loudness out", number (out), "LUFS" }, { "Difference", change(), "LU" } };
    if (showsChange) rows.push_back ({ "Largest change", (down > 0.05f ? "+" : "") + juce::String (std::abs (down) < 0.05f ? 0.0f : down, 1), "dB" });
    const float each = juce::jmin (62.0f, (area.getHeight() - 60) / 4);
    for (const auto& [name, text, unit] : rows)
    {
        auto row = area.removeFromTop (each);
        g.setColour (Skin::muted);
        g.setFont (Skin::font (12.5f));
        g.drawText (name, row.removeFromTop (16), juce::Justification::left);
        const auto line = row.removeFromTop (30);
        g.setColour (Skin::ivory);
        g.setFont (Skin::font (23, Skin::light));
        g.drawText (text, line, juce::Justification::left);
        g.setColour (Skin::faint);
        g.setFont (Skin::font (12));
        g.drawText (unit, line, juce::Justification::right);
    }
}

// History

void History::advance (double passed, float width)
{
    const int end = base.trace.written(), span = juce::jmin (seconds * Trace::perSecond, Trace::size - 2048);
    constexpr double behind = 12;
    const double ahead = clock + passed * Trace::perSecond, off = end - behind - ahead;
    clock = juce::jlimit (0.0, (double) end, std::abs (off) > Trace::perSecond / 2 ? end - behind : ahead + off * (1 - std::exp (-passed / 0.6)));
    const int each = juce::jmax (1, 2 * span / juce::jmax (10, (int) width)), first = juce::jmax (0, (int) clock - span) / each;
    const float scale = width / (float) span;
    wide = scale * (float) each;
    start = width - (float) (scale * (clock - first * each));
    shown.assign ((size_t) ((end + each - 1) / each - first), {});
    float deep = 0;
    for (int i = juce::jmax (first * each, end - Trace::size + 32); i < end; ++i)
    {
        const auto m = base.trace.at (i);
        auto& s = shown[(size_t) (i / each - first)];
        s = { juce::jmax (s.in, m.in), juce::jmax (s.out, m.out), std::abs (m.down) > std::abs (s.down) ? m.down : s.down, juce::jmax (s.loud, m.loud) };
        if (i > end - Trace::perSecond / 2 && std::abs (m.down) > std::abs (deep)) deep = m.down;
    }
    hold -= passed;
    if (std::abs (deep) >= std::abs (strongest) || hold < 0) { strongest = deep; hold = 1; }
}

void History::draw (juce::Graphics& g, juce::Rectangle<float> area, bool raises, Colour one, Colour two)
{
    const juce::Graphics::ScopedSaveState keep (g);
    g.reduceClipRegion (area.toNearestInt());
    const float base = area.getBottom(), top = area.getY(), tall = area.getHeight();
    g.setFont (Skin::font (12));
    for (int db = -12; db > -60; db -= 12)
    {
        g.setColour (Skin::rim.withAlpha (0.4f));
        g.fillRect (area.getX(), toY (area, db), area.getWidth(), 1.0f);
        g.setColour (Skin::faint);
        g.drawText (juce::String (db), juce::Rectangle<float> (area.getX() + 8, toY (area, db) + 2, 34, 14), juce::Justification::left);
    }
    if (shown.size() < 2) return;
    juce::Path in, out, down;
    const auto drop = [&] (float v) { return juce::jlimit (top, base, top + (raises ? tall * 0.25f : 0.0f) + v * tall / 60); };
    const float from = area.getX() + start;
    in.startNewSubPath (from, base);
    out.startNewSubPath (from, base);
    down.startNewSubPath (from, drop (0));
    for (size_t i = 0; i <= shown.size(); ++i)
    {
        const auto& m = shown[juce::jmin (i, shown.size() - 1)];
        const float x = i < shown.size() ? from + (float) i * wide : juce::jmax (area.getRight(), from + (float) i * wide);
        in.lineTo (x, toY (area, juce::jmax (-60.0f, decibels (m.in))));
        out.lineTo (x, toY (area, juce::jmax (-60.0f, decibels (m.out))));
        down.lineTo (x, drop (m.down));
    }
    const float last = in.getCurrentPosition().x;
    const auto rim = out;
    for (auto* p : { &in, &out }) { p->lineTo (last, base); p->closeSubPath(); }
    const auto edge = down;
    down.lineTo (last, drop (0));
    down.closeSubPath();
    g.setGradientFill (juce::ColourGradient (one.withAlpha (0.42f), 0, top, one.withAlpha (0.02f), 0, base, false));
    g.fillPath (in);
    g.setGradientFill (juce::ColourGradient (two.withAlpha (0.62f), 0, top, one.withAlpha (0.03f), 0, base, false));
    g.fillPath (out);
    g.setColour (two.brighter (0.3f).withAlpha (0.8f));
    g.strokePath (rim, juce::PathStrokeType (1.1f));
    g.setGradientFill (juce::ColourGradient (Skin::glass (2).withAlpha (0.75f), 0, top, Skin::glass (0).withAlpha (0.5f), 0, top + tall * 0.4f, false));
    g.fillPath (down);
    g.setColour (Skin::glass (0));
    g.strokePath (edge, juce::PathStrokeType (1.5f));
    g.setColour (Skin::ivory);
    g.setFont (Skin::font (28, Skin::light));
    g.drawText ((strongest < -0.05f ? "+" : "") + juce::String (std::abs (strongest) < 0.05f ? 0.0f : -strongest, 1) + " dB", juce::Rectangle<float> (area.getCentreX() - 100, base - 48, 200, 34), juce::Justification::centred);
}

// Analyser

void Analyser::advance (const Tap& tap, double passed)
{
    static const openwork::Fft fft (length);
    const int end = tap.written();
    for (int i = 0; i < length; ++i) work[(size_t) i] = tap.at (end - length + i) * (0.5 - 0.5 * std::cos (2 * std::numbers::pi * i / length));
    fft.forward (work.data());
    for (size_t i = 0; i < smooth.size(); ++i)
    {
        const float db = juce::Decibels::gainToDecibels ((float) std::abs (work[i]) * 4.0f / (float) length, -160.0f);
        smooth[i] += (db - smooth[i]) * (float) (1 - std::exp (-passed / (db > smooth[i] ? 0.04 : 0.22)));
    }
}

juce::Path Analyser::path (juce::Rectangle<float> a, double rate, bool closed, float low, float high) const
{
    juce::Path p;
    const double bin = rate / length;
    std::vector<juce::Point<float>> points;
    for (float x = a.getX(); x <= a.getRight() + 3; x += 3)
    {
        const double hz = toHz (a, x), centre = hz / bin, reach = std::max (1.4, centre * 0.03);
        if (centre + 1 >= length / 2) break;
        double sum = 0, weight = 0;
        for (int i = std::max (1, (int) std::ceil (centre - reach)); i < std::min (length / 2, (int) (centre + reach) + 1); ++i)
        {
            const double w = 0.5 + 0.5 * std::cos (std::numbers::pi * (i - centre) / reach);
            sum += w * smooth[(size_t) i];
            weight += w;
        }
        const double db = (weight > 0 ? sum / weight : -160) + 4.5 * std::log2 (hz / 1000);
        points.push_back ({ x, juce::jmap (juce::jlimit (low - 4, high, (float) db), low, high, a.getBottom(), a.getY()) });
    }
    if (points.size() < 3) return p;
    p.startNewSubPath (points[0]);
    for (size_t i = 1; i + 1 < points.size(); ++i) p.quadraticTo (points[i], (points[i] + points[i + 1]) / 2);
    p.lineTo (points.back());
    if (closed)
    {
        p.lineTo (points.back().x, a.getBottom() + 8);
        p.lineTo (a.getX(), a.getBottom() + 8);
        p.closeSubPath();
    }
    return p;
}

void Analyser::grid (juce::Graphics& g, juce::Rectangle<float> a) const
{
    g.setFont (Skin::font (12));
    const auto marks = from < 500 ? std::vector<int> { 50, 100, 200, 500, 1000, 2000, 5000, 10000 } : std::vector<int> { 2000, 3000, 4000, 6000, 8000, 10000, 15000, 20000 };
    for (int hz : marks)
    {
        const float x = toX (a, hz);
        g.setColour (Skin::rim.withAlpha (0.45f));
        g.fillRect (x, a.getY(), 1.0f, a.getHeight());
        g.setColour (Skin::faint);
        g.drawText (hz < 1000 ? juce::String (hz) : juce::String (hz / 1000) + "k", juce::Rectangle<float> (x + 4, a.getBottom() - 18, 40, 14), juce::Justification::left);
    }
}

// Values in a row

void Value::mouseDown (const juce::MouseEvent& e)
{
    if (id.isEmpty() || ! isEnabled() || e.getNumberOfClicks() > 1) return;
    from = base.tree.getParameter (id)->getValue();
    base.undo.beginNewTransaction();
    base.tree.getParameter (id)->beginChangeGesture();
    dragging = true;
}

void Value::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging) base.tree.getParameter (id)->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, from - (float) e.getDistanceFromDragStartY() / (e.mods.isShiftDown() ? 1500.0f : 300.0f)));
}

void Value::mouseUp (const juce::MouseEvent&)
{
    if (dragging) base.tree.getParameter (id)->endChangeGesture();
    dragging = false;
}

void Value::textWasEdited()
{
    if (id.isEmpty() || ! getText().containsAnyOf ("0123456789")) return;
    auto* p = base.tree.getParameter (id);
    base.undo.beginNewTransaction();
    p->setValueNotifyingHost (p->getValueForText (getText()));
}

// Meter

void Slim::feed (Base& b, double passed)
{
    for (size_t c = 0; c < 2; ++c) level[c] = juce::jmax (juce::Decibels::gainToDecibels (b.peak (2 + (int) c), -80.0f), level[c] - (float) (40 * passed));
    repaint();
}

void Slim::paint (juce::Graphics& g)
{
    const auto a = getLocalBounds().toFloat();
    for (size_t c = 0; c < 2; ++c)
    {
        const auto bar = juce::Rectangle<float> (a.getX() + (float) c * 10, a.getY(), 7, a.getHeight());
        g.setColour (Skin::raised);
        g.fillRoundedRectangle (bar, 3);
        juce::ColourGradient light (Skin::glass (2), 0, bar.getY(), Skin::glass (6), 0, bar.getBottom(), false);
        light.addColour (0.12, Skin::glass (0));
        light.addColour (0.35, Skin::glass (3));
        g.setGradientFill (light);
        g.fillRoundedRectangle (bar.withTop (juce::jmap (juce::jlimit (-60.0f, 0.0f, level[c]), -60.0f, 0.0f, bar.getBottom(), bar.getY())), 3);
    }
}

// Editor

Frame::Frame (Base& b, juce::String purpose, std::vector<Preset> presets, juce::StringArray names, std::vector<Item> items, bool showsChange, bool time)
    : AudioProcessorEditor (b), library (b.tree, b.product, std::move (presets)), base (b), title ({ b.product, JucePlugin_VersionString, purpose }), levels (b, showsChange), showsTime (time)
{
    setLookAndFeel (&skin);
    for (const auto& i : items)
    {
        auto& c = *controls.emplace_back (std::make_unique<Control>());
        c.item = i;
        if (i.id[0] != '*') link (c);
    }
    bypass.setClickingTogglesState (true);
    bypass.setTooltip ("Bypass");
    bypass.setColour (juce::TextButton::buttonOnColourId, Skin::glass (2));
    bypassLink = std::make_unique<Tree::ButtonAttachment> (b.tree, "bypass", bypass);
    for (auto* t : { &undo, &redo, &back, &next, &sideA, &sideB, &preset, &bypass }) addAndMakeVisible (*t);
    for (auto* t : { &undo, &redo, &back, &next }) t->setTooltip (t->getName());
    if (showsTime) addAndMakeVisible (span);
    for (auto* t : { &sideA, &sideB }) t->setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
    for (int i = 0; i < names.size(); ++i)
    {
        auto* t = pages.add (new Tool (names[i]));
        t->setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
        t->onClick = [this, i] { turnTo (i); };
        if (names.size() > 1) addAndMakeVisible (t);
    }
    undo.onClick = [&b] { b.undo.undo(); };
    redo.onClick = [&b] { b.undo.redo(); };
    back.onClick = [this] { library.step (-1); };
    next.onClick = [this] { library.step (1); };
    preset.onClick = [this] { library.showMenu (preset, skin); };
    span.setTooltip ("How much time the display shows");
    span.onClick = [this]
    {
        juce::PopupMenu m;
        m.setLookAndFeel (&skin);
        for (int s : { 5, 10, 20, 60, 300 }) m.addItem (s < 60 ? juce::String (s) + " seconds" : s == 60 ? juce::String ("1 minute") : juce::String ("5 minutes"), true, base.view ("seconds", 10) == s, [this, s] { base.show ("seconds", s); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (span));
    };
    sideA.onClick = [&b] { b.chooseSide (0); };
    sideB.onClick = [&b] { b.chooseSide (1); };
    notes.setFont (Skin::font (13));
    notes.setColour (juce::Label::textColourId, Skin::muted);
    notes.setJustificationType (juce::Justification::topLeft);
    notes.setMinimumHorizontalScale (1);
    addAndMakeVisible (notes);
    addAndMakeVisible (levels);
    title.attach (*this);
}

Frame::~Frame()
{
    stopTimer();
    for (auto& c : controls)
    {
        c->slider.reset();
        c->box.reset();
        c->button.reset();
        if (c->body != nullptr) c->body->setLookAndFeel (nullptr);
    }
    setLookAndFeel (nullptr);
}

void Frame::begin (int width, int height, int leastWidth, int leastHeight)
{
    setResizable (true, true);
    setResizeLimits (leastWidth, leastHeight, 2600, 1600);
    setSize (width, height);
    timerCallback();
    startTimerHz (20);
}

void Frame::link (Control& c)
{
    const juce::String id = c.item.id[0] == '*' ? prefix + juce::String (c.item.id + 1) : juce::String (c.item.id);
    auto* p = base.tree.getParameter (id);
    jassert (p != nullptr);
    c.slider.reset();
    c.box.reset();
    c.button.reset();
    if (dynamic_cast<juce::AudioParameterChoice*> (p) != nullptr)
    {
        if (c.body == nullptr)
        {
            auto box = std::make_unique<juce::ComboBox>();
            box->addItemList (p->getAllValueStrings(), 1);
            box->setTooltip (c.item.help);
            box->setTitle (c.item.name);
            c.body = std::move (box);
            addChildComponent (*c.body);
        }
        c.box = std::make_unique<Tree::ComboBoxAttachment> (base.tree, id, static_cast<juce::ComboBox&> (*c.body));
    }
    else if (dynamic_cast<juce::AudioParameterBool*> (p) != nullptr)
    {
        if (c.body == nullptr)
        {
            auto b = std::make_unique<Tool> (c.item.name);
            b->setTooltip (c.item.help);
            b->setClickingTogglesState (true);
            b->setColour (juce::TextButton::buttonOnColourId, Skin::glass (c.item.tint));
            c.body = std::move (b);
            addChildComponent (*c.body);
        }
        c.button = std::make_unique<Tree::ButtonAttachment> (base.tree, id, static_cast<Tool&> (*c.body));
    }
    else
    {
        if (c.body == nullptr)
        {
            auto s = std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow);
            s->setLookAndFeel (&skin);
            s->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 86, 22);
            s->setMouseDragSensitivity (220);
            s->setTitle (c.item.name);
            s->setTooltip (c.item.help);
            s->setColour (juce::Slider::rotarySliderFillColourId, Skin::glass (c.item.tint));
            c.label.setText (c.item.name, juce::dontSendNotification);
            c.label.setJustificationType (juce::Justification::centred);
            c.label.setFont (Skin::font (13));
            c.label.setColour (juce::Label::textColourId, Skin::muted);
            c.body = std::move (s);
            addChildComponent (*c.body);
            addChildComponent (c.label);
        }
        auto& s = static_cast<juce::Slider&> (*c.body);
        c.slider = std::make_unique<Tree::SliderAttachment> (base.tree, id, s);
        s.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    }
}

void Frame::bind (const juce::String& p)
{
    if (p == prefix) return;
    prefix = p;
    for (auto& c : controls)
        if (c->item.id[0] == '*') link (*c);
    shownPage = -1;
    if (! getBounds().isEmpty()) resized();
}

juce::Component& Frame::control (const juce::String& id)
{
    for (auto& c : controls)
        if (id == c->item.id) return *c->body;
    jassertfalse;
    return levels;
}

void Frame::set (const juce::String& id, juce::Rectangle<int> area)
{
    for (auto& c : controls)
        if (id == c->item.id)
        {
            if (dynamic_cast<juce::Slider*> (c->body.get()) != nullptr) c->label.setBounds (area.removeFromTop (18));
            c->body->setBounds (area);
        }
}

void Frame::show (const juce::String& id, bool visible)
{
    for (auto& c : controls)
        if (id == c->item.id)
        {
            c->body->setVisible (visible);
            c->label.setVisible (visible && dynamic_cast<juce::Slider*> (c->body.get()) != nullptr);
        }
}

void Frame::turnTo (int page)
{
    base.show ("page", page);
    timerCallback();
}

void Frame::frame (double passed)
{
    for (auto* s : stages) s->refresh (passed);
    if (levels.isVisible()) levels.refresh (passed);
    moved (passed);
}

void Frame::timerCallback()
{
    follow();
    for (auto* s : stages) s->cover (title.about.isVisible());
    if (const int p = juce::jlimit (0, pages.size() - 1, base.view ("page", 0)); p != shownPage)
    {
        shownPage = p;
        for (auto& c : controls)
        {
            if (c->body == nullptr) continue;
            c->body->setVisible (c->item.page == p);
            c->label.setVisible (c->item.page == p);
        }
        for (int i = 0; i < pages.size(); ++i) pages[i]->setToggleState (i == p, juce::dontSendNotification);
        notes.setVisible (p == 0);
    }
    const int seconds = base.view ("seconds", 10);
    span.setButtonText (seconds < 60 ? juce::String (seconds) + " s" : juce::String (seconds / 60) + " min");
    const auto name = library.name() + (library.edited() ? "  (edited)" : "");
    if (preset.getButtonText() != name) preset.setButtonText (name);
    notes.setText (note(), juce::dontSendNotification);
    sideA.setToggleState (base.side() == 0, juce::dontSendNotification);
    sideB.setToggleState (base.side() == 1, juce::dontSendNotification);
    undo.setEnabled (base.undo.canUndo());
    redo.setEnabled (base.undo.canRedo());
}

void Frame::paint (juce::Graphics& g)
{
    g.fillAll (Skin::night);
    g.setGradientFill (juce::ColourGradient (Colour (0xff1b1d2f), 0, 0, Skin::panel, 0, 54, false));
    g.fillRect (0, 0, getWidth(), 54);
    g.setGradientFill (juce::ColourGradient (Colour (0xff191b2c), 0, (float) dock.getY(), Colour (0xff10121d), 0, (float) dock.getBottom(), false));
    g.fillRect (dock);
    g.setColour (Skin::rim.withAlpha (0.8f));
    g.fillRect (0, 53, getWidth(), 1);
    g.fillRect (dock.withHeight (1));
}

void Frame::resized()
{
    auto area = getLocalBounds();
    auto bar = area.removeFromTop (54).reduced (14, 11);
    title.setBounds (bar.withWidth (title.idealWidth()));
    const auto right = [&] (juce::Component& c, int wide, int gap) { c.setBounds (bar.removeFromRight (wide)); bar.removeFromRight (gap); };
    right (bypass, 34, 12);
    right (sideB, 30, 4);
    right (sideA, 30, 12);
    right (redo, 34, 4);
    right (undo, 34, 12);
    auto centre = juce::Rectangle<int> (320, 32).withCentre ({ getWidth() / 2 + 20, 27 });
    back.setBounds (centre.removeFromLeft (32));
    next.setBounds (centre.removeFromRight (32));
    preset.setBounds (centre.reduced (4, 0));
    if (arrange (area)) return;
    dock = area.removeFromBottom (152);
    strip = area.removeFromBottom (38).reduced (18, 5);
    if (pages.size() > 1)
        for (auto* p : pages)
        {
            p->setBounds (strip.removeFromLeft (juce::jmax (80, 24 + juce::roundToInt (juce::GlyphArrangement::getStringWidth (Skin::font (13.5f), p->getButtonText())))));
            strip.removeFromLeft (6);
        }
    if (showsTime) span.setBounds (strip.removeFromRight (60));
    levels.setBounds (area.removeFromRight (228));
    place (area);

    for (int page = 0; page < pages.size(); ++page)
    {
        const auto isKnob = [] (const Control& c) { return dynamic_cast<juce::Slider*> (c.body.get()) != nullptr; };
        const auto onLeft = [] (const Control& c) { return c.item.left || dynamic_cast<juce::ComboBox*> (c.body.get()) != nullptr; };
        int count = 0, lefts = 0, rights = 0;
        for (auto& c : controls)
        {
            if (c->item.page != page || c->body == nullptr) continue;
            if (isKnob (*c)) ++count;
            else ++(onLeft (*c) ? lefts : rights);
        }
        auto d = dock.reduced (18, 14);
        auto left = lefts > 0 || page == 0 ? d.removeFromLeft (170) : juce::Rectangle<int>(), end = rights > 0 ? d.removeFromRight (124) : juce::Rectangle<int>();
        d.reduce (12, 0);
        end = end.withSizeKeepingCentre (end.getWidth(), rights * 43 - 9);
        const auto stack = [] (juce::Rectangle<int>& column, juce::Component& c) { c.setBounds (column.removeFromTop (34)); column.removeFromTop (9); };
        const int each = juce::jmin (120, d.getWidth() / juce::jmax (1, count));
        auto row = d.withSizeKeepingCentre (each * count, d.getHeight());
        for (auto& c : controls)
        {
            if (c->item.page != page || c->body == nullptr) continue;
            if (! isKnob (*c)) { stack (onLeft (*c) ? left : end, *c->body); continue; }
            auto r = row.removeFromLeft (each).reduced (0, 4);
            c->label.setBounds (r.removeFromTop (18));
            c->body->setBounds (r);
        }
        if (page == 0) notes.setBounds (left.expanded (4, 0));
    }
}
