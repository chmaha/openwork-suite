#include "Editor.h"

using namespace openwork::eq;
using juce::Colour;

// Meter

void Meter::feed (float left, float right, double passed)
{
    const float now[] { left, right };
    for (size_t c = 0; c < 2; ++c)
    {
        const float db = juce::Decibels::gainToDecibels (now[c], -80.0f);
        level[c] = juce::jmax (db, level[c] - (float) (44 * passed));
        hold[c] = juce::jmax (db, hold[c] - (float) (10 * passed));
    }
    repaint();
}

void Meter::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    const float wide = (area.getWidth() - 3) / 2;
    for (size_t c = 0; c < 2; ++c)
    {
        const auto bar = juce::Rectangle<float> (area.getX() + (float) c * (wide + 3), area.getY(), wide, area.getHeight());
        const auto place = [&] (float db) { return juce::jmap (juce::jlimit (-60.0f, 3.0f, db), -60.0f, 3.0f, bar.getBottom(), bar.getY()); };
        g.setColour (Skin::raised);
        g.fillRoundedRectangle (bar, 2.5f);
        juce::ColourGradient light (Skin::glass (2), 0, bar.getY(), Skin::glass (3), 0, bar.getBottom(), false);
        light.addColour (0.12, Skin::glass (0));
        light.addColour (0.35, Skin::glass (3));
        g.setGradientFill (light);
        g.fillRoundedRectangle (bar.withTop (place (level[c])), 2.5f);
        if (hold[c] > -60)
        {
            g.setColour (hold[c] > 0 ? Skin::glass (2) : Skin::ivory.withAlpha (0.8f));
            g.fillRect (bar.withTop (place (hold[c])).withHeight (1.5f));
        }
    }
}

// Editor

EqEditor::EqEditor (EqProcessor& p) : AudioProcessorEditor (p), graph (p), processor (p), presets (p)
{
    setLookAndFeel (&skin);
    const char* names[] { "Frequency", "Gain", "Q", "Range", "Threshold", "Attack", "Release", "Density" };
    for (size_t i = 0; i < knobs.size(); ++i) setUp (knobs[i], names[i]);
    setUp (output, "Output");
    output.slider.setColour (juce::Slider::rotarySliderFillColourId, Skin::ivory);
    output.link = std::make_unique<Tree::SliderAttachment> (p.tree, "output", output.slider);
    output.slider.setDoubleClickReturnValue (true, 0);
    setUp (scale, "Gain scale");
    scale.slider.setColour (juce::Slider::rotarySliderFillColourId, Skin::ivory);
    scale.slider.setTooltip ("Strengthens or softens every band at once");
    scale.link = std::make_unique<Tree::SliderAttachment> (p.tree, "scale", scale.slider);
    scale.slider.setDoubleClickReturnValue (true, 100);

    const auto fill = [&] (juce::ComboBox& box, const juce::StringArray& items) { box.addItemList (items, 1); addAndMakeVisible (box); };
    fill (shape, p.parameter (0, EqProcessor::shape).getAllValueStrings());
    fill (slope, p.parameter (0, EqProcessor::slope).getAllValueStrings());
    fill (place, p.parameter (0, EqProcessor::place).getAllValueStrings());
    fill (phase, p.tree.getParameter ("mode")->getAllValueStrings());
    fill (resolution, p.tree.getParameter ("resolution")->getAllValueStrings());
    fill (character, p.tree.getParameter ("character")->getAllValueStrings());
    characterLink = std::make_unique<Tree::ComboBoxAttachment> (p.tree, "character", character);
    character.setTooltip ("Subtle rounds off peaks above full scale. Warm adds second harmonics, most in the bass");
    phaseLink = std::make_unique<Tree::ComboBoxAttachment> (p.tree, "mode", phase);
    resolutionLink = std::make_unique<Tree::ComboBoxAttachment> (p.tree, "resolution", resolution);
    resolution.setTooltip ("Higher settings are more exact in the bass and add more latency");

    for (auto* b : { &undo, &redo, &bypass, &invert, &back, &next, &sideA, &sideB, &preset, &autoGain, &spectral, &sloped, &external, &listen, &remove, &power, &analyser, &span }) addAndMakeVisible (*b);
    for (auto* b : { &undo, &redo, &bypass, &listen, &remove, &power }) b->setTooltip (b->getName());
    for (auto* b : { &bypass, &invert, &autoGain, &spectral, &sloped, &listen, &power }) b->setClickingTogglesState (true);
    for (auto* b : { &sideA, &sideB }) b->setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
    autoGain.setColour (juce::TextButton::buttonOnColourId, Skin::glass (3));
    bypass.setColour (juce::TextButton::buttonOnColourId, Skin::glass (2));
    autoGain.setTooltip ("Balances the output level against the drawn curve");
    spectral.setTooltip ("Moves only the frequencies that pass the threshold, not the whole band. Adds latency");
    sloped.setTooltip ("Lowers the spectral threshold by 3 dB per octave, so highs react as readily as lows");
    knobs[7].slider.setTooltip ("How narrow the spectral cuts are");
    external.setTooltip ("What the band listens to");
    external.onClick = [this] { sideMenu(); };
    invert.setTooltip ("Invert phase");
    invert.setColour (juce::TextButton::buttonOnColourId, Skin::glass (2));
    invertLink = std::make_unique<Tree::ButtonAttachment> (p.tree, "invert", invert);
    undo.onClick = [&p] { p.undo.undo(); };
    redo.onClick = [&p] { p.undo.redo(); };
    back.onClick = [this] { presets.step (-1); };
    next.onClick = [this] { presets.step (1); };
    preset.onClick = [this] { presetMenu(); };
    sideA.onClick = [&p] { p.chooseSide (0); };
    sideB.onClick = [&p] { p.chooseSide (1); };
    remove.onClick = [this] { graph.removeGroup(); };
    analyser.onClick = [this] { analyserMenu(); };
    span.onClick = [this] { spanMenu(); };
    span.setTooltip ("Height of the graph");
    listen.onClick = [this] { processor.listen = listen.getToggleState() ? graph.chosen() : -1; };
    bypassLink = std::make_unique<Tree::ButtonAttachment> (p.tree, "bypass", bypass);
    autoLink = std::make_unique<Tree::ButtonAttachment> (p.tree, "auto", autoGain);

    hint.setText ("Click the line and drag to shape the sound, or double-click anywhere", juce::dontSendNotification);
    hint.setFont (Skin::font (17, Skin::light));
    hint.setColour (juce::Label::textColourId, Skin::muted);
    hint.setJustificationType (juce::Justification::centred);
    for (auto* c : std::initializer_list<juce::Component*> { &hint, &meter, &graph }) addAndMakeVisible (*c);
    title.attach (*this);
    graph.changed = [this] { follow(); };
    shape.onChange = [this] { if (graph.chosen() >= 0) follow(); };
    follow();
    setResizable (true, true);
    setResizeLimits (980, 560, 2800, 1800);
    setSize (1180, 740);
    timerCallback();
    startTimerHz (20);
}

EqEditor::~EqEditor()
{
    stopTimer();
    processor.listen = -1;
    processor.hear = -1;
    for (auto& k : knobs) k.slider.setLookAndFeel (nullptr);
    output.slider.setLookAndFeel (nullptr);
    scale.slider.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void EqEditor::setUp (Knob& k, const juce::String& name)
{
    k.slider.setLookAndFeel (&skin);
    k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 86, 22);
    k.slider.setMouseDragSensitivity (220);
    k.slider.setTitle (name);
    k.label.setText (name, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.setFont (Skin::font (13));
    k.label.setColour (juce::Label::textColourId, Skin::muted);
    addAndMakeVisible (k.slider);
    addAndMakeVisible (k.label);
}

void EqEditor::presetMenu()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&skin);
    const auto names = presets.factory();
    for (int i = 0; i < names.size(); ++i) m.addItem (names[i], true, names[i] == presets.name(), [this, i] { presets.load (i); });
    const auto files = presets.saved();
    if (! files.isEmpty()) m.addSeparator();
    for (const auto& f : files) m.addItem (f.getFileNameWithoutExtension(), true, f.getFileNameWithoutExtension() == presets.name(), [this, f] { presets.load (f); });
    m.addSeparator();
    m.addItem ("Save as...", [this]
    {
        Presets::folder().createDirectory();
        chooser = std::make_unique<juce::FileChooser> ("Save preset", Presets::folder().getChildFile ("My preset.openworkeq"), "*.openworkeq");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [this] (const juce::FileChooser& c)
        {
            if (const auto file = c.getResult(); file != juce::File()) presets.save (file.withFileExtension ("openworkeq"));
        });
    });
    m.addItem ("Open...", [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Open preset", Presets::folder(), "*.openworkeq");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& c) { if (c.getResult().existsAsFile()) presets.load (c.getResult()); });
    });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (preset));
}

void EqEditor::analyserMenu()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&skin);
    auto& p = processor;
    m.addItem ("Show before EQ", true, p.view ("before", 1) != 0, [&p] { p.setView ("before", p.view ("before", 1) == 0); });
    m.addItem ("Show after EQ", true, p.view ("after", 1) != 0, [&p] { p.setView ("after", p.view ("after", 1) == 0); });
    m.addItem ("Freeze", true, graph.frozen, [this] { graph.frozen = ! graph.frozen; });
    m.addSeparator();
    const auto choices = [&] (const char* title, const char* key, int normal, std::initializer_list<std::pair<const char*, int>> items)
    {
        juce::PopupMenu sub;
        for (const auto& [text, v] : items) sub.addItem (text, true, p.view (key, normal) == v, [&p, key, v = v] { p.setView (key, v); });
        m.addSubMenu (title, sub);
    };
    choices ("Speed", "speed", 1, { { "Slow", 0 }, { "Medium", 1 }, { "Fast", 2 } });
    choices ("Range", "range", 90, { { "60 dB", 60 }, { "90 dB", 90 }, { "120 dB", 120 } });
    choices ("Tilt", "tilt", 45, { { "None", 0 }, { "3 dB/oct", 30 }, { "4.5 dB/oct", 45 }, { "6 dB/oct", 60 } });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (analyser));
}

void EqEditor::spanMenu()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&skin);
    for (int v : { 0, 3, 6, 12, 30 }) m.addItem (v == 0 ? juce::String ("Automatic") : juce::String (v) + " dB", true, processor.view ("span", 0) == v, [this, v] { processor.setView ("span", v); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (span));
}

using P = EqProcessor;

void EqEditor::sideMenu()
{
    const int b = graph.chosen();
    if (b < 0) return;
    juce::PopupMenu m;
    m.setLookAndFeel (&skin);
    const auto toggle = [this, b] (P::Field f, float v) { processor.undo.beginNewTransaction(); auto& q = processor.parameter (b, f); q.setValueNotifyingHost (q.convertTo0to1 (v)); };
    const bool outside = processor.value (b, P::external) > 0.5f, free = processor.value (b, P::ranged) > 0.5f, heard = processor.hear == b;
    m.addItem ("Listen to the main signal", true, ! outside, [toggle] { toggle (P::external, 0); });
    m.addItem ("Listen to the sidechain input", true, outside, [toggle] { toggle (P::external, 1); });
    m.addSeparator();
    m.addItem ("Only around the band", true, ! free, [toggle] { toggle (P::ranged, 0); });
    m.addItem ("Choose the range on the graph", true, free, [toggle] { toggle (P::ranged, 1); });
    m.addSeparator();
    m.addItem ("Hear what the band hears", true, heard, [this, b, heard] { processor.hear = heard ? -1 : b; });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (external));
}

void EqEditor::timerCallback()
{
    if (const int b = graph.chosen(); b >= 0) external.setToggleState (processor.value (b, P::external) > 0.5f || processor.value (b, P::ranged) > 0.5f || processor.hear == b, juce::dontSendNotification);
    graph.follow();
    graph.cover (title.about.isVisible());
    const auto name = presets.name() + (presets.edited() ? "  (edited)" : "");
    if (preset.getButtonText() != name) preset.setButtonText (name);
    const int tall = processor.view ("span", 0);
    span.setButtonText (tall == 0 ? juce::String ("Auto") : juce::String (tall) + " dB");
    analyser.setButtonText (graph.frozen ? "Frozen" : "Analyser");
    sideA.setToggleState (processor.side() == 0, juce::dontSendNotification);
    sideB.setToggleState (processor.side() == 1, juce::dontSendNotification);
    undo.setEnabled (processor.undo.canUndo());
    redo.setEnabled (processor.undo.canRedo());
    resolution.setEnabled (processor.linearPhase());
}

void EqEditor::frame (double passed)
{
    graph.refresh (passed);
    meter.feed (processor.peak (2), processor.peak (3), passed);
}

void EqEditor::follow()
{
    const int b = graph.chosen();
    const bool any = b >= 0;
    const auto kind = any ? processor.band (b).shape : Shape::bell;
    constexpr P::Field which[] { P::frequency, P::gain, P::q, P::range, P::threshold, P::attack, P::release, P::density };
    const auto tint = Skin::glass (b);
    for (size_t i = 0; i < knobs.size(); ++i)
    {
        auto& k = knobs[i];
        const auto wanted = any ? P::id (b, which[i]) : juce::String();
        if (k.slider.getComponentID() != wanted)
        {
            k.link.reset();
            if (any)
            {
                k.link = std::make_unique<Tree::SliderAttachment> (processor.tree, wanted, k.slider);
                k.slider.setDoubleClickReturnValue (true, processor.parameter (b, which[i]).convertFrom0to1 (processor.parameter (b, which[i]).getDefaultValue()));
            }
            k.slider.setComponentID (wanted);
        }
        k.slider.setColour (juce::Slider::rotarySliderFillColourId, tint);
        k.slider.setVisible (any);
        k.label.setVisible (any);
        k.slider.setEnabled (i == 0 || i == 2 || hasGain (kind));
    }
    juce::ComboBox* boxes[] { &shape, &slope, &place };
    constexpr P::Field kinds[] { P::shape, P::slope, P::place };
    for (size_t i = 0; i < 3; ++i)
    {
        const auto wanted = any ? P::id (b, kinds[i]) : juce::String();
        if (boxes[i]->getComponentID() != wanted)
        {
            choices[i].reset();
            boxes[i]->setComponentID (wanted);
            if (any) choices[i] = std::make_unique<Tree::ComboBoxAttachment> (processor.tree, wanted, *boxes[i]);
        }
        boxes[i]->setVisible (any);
    }
    const auto bandNow = any ? P::id (b, P::spectral) : juce::String();
    if (spectral.getComponentID() != bandNow)
    {
        spectralLink.reset();
        slopedLink.reset();
        powerLink.reset();
        if (any)
        {
            spectralLink = std::make_unique<Tree::ButtonAttachment> (processor.tree, bandNow, spectral);
            slopedLink = std::make_unique<Tree::ButtonAttachment> (processor.tree, P::id (b, P::sloped), sloped);
            powerLink = std::make_unique<Tree::ButtonAttachment> (processor.tree, P::id (b, P::active), power);
        }
        spectral.setComponentID (bandNow);
        if (! any) listen.setToggleState (false, juce::dontSendNotification);
        processor.listen = listen.getToggleState() ? b : -1;
        processor.hear = -1;
    }
    for (auto* t : { &spectral, &sloped, &external, &listen, &remove, &power })
    {
        t->setVisible (any);
        t->setColour (juce::TextButton::buttonOnColourId, tint);
    }
    spectral.setEnabled (hasGain (kind));
    sloped.setEnabled (hasGain (kind) && spectral.getToggleState());
    knobs[7].slider.setEnabled (sloped.isEnabled());
    external.setEnabled (hasGain (kind));
    slope.setEnabled (hasSlope (kind));
    const bool cut = kind == Shape::lowCut || kind == Shape::highCut, whole = isBand (kind) || kind == Shape::allPass;
    slope.setItemEnabled (1, ! isBand (kind) || kind == Shape::bandPass);
    for (int id : { 2, 4, 6 }) slope.setItemEnabled (id, ! whole);
    slope.setItemEnabled (13, cut);
    if (any)
        if (const int id = slope.getSelectedId(); id > 0 && ! slope.isItemEnabled (id)) slope.setText (slope.getItemText (id == 13 ? 11 : id == 1 ? 2 : id), juce::dontSendNotification);
    hint.setVisible (! any);
    repaint (dock);
}

void EqEditor::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (Colour (0xff1b1d2f), 0, 0, Skin::panel, 0, 54, false));
    g.fillRect (0, 0, getWidth(), 54);
    g.setGradientFill (juce::ColourGradient (Colour (0xff191b2c), 0, (float) dock.getY(), Colour (0xff10121d), 0, (float) dock.getBottom(), false));
    g.fillRect (dock);
    g.setColour (Skin::night);
    g.fillRect (0, graph.getBottom(), getWidth(), dock.getY() - graph.getBottom());
    g.setColour (Skin::rim.withAlpha (0.8f));
    g.fillRect (0, 53, getWidth(), 1);
    g.fillRect (dock.withHeight (1));

    g.setColour (Skin::rim);
    for (int x : dividers)
        if (x > 0 && (graph.chosen() >= 0 || x == dividers[1])) g.fillRect (x, dock.getY() + 22, 1, dock.getHeight() - 44);
    if (const int b = graph.chosen(); b >= 0)
    {
        const auto c = badge.toFloat().getCentre();
        const auto tint = Skin::glass (b);
        g.setGradientFill (juce::ColourGradient (tint.withAlpha (0.35f), c.x, c.y, tint.withAlpha (0.0f), c.x + 30, c.y, true));
        g.fillEllipse (juce::Rectangle<float> (60, 60).withCentre (c));
        g.setGradientFill (juce::ColourGradient (tint.brighter (0.45f), c.x, c.y - 17, tint.darker (0.12f), c.x, c.y + 17, false));
        g.fillPath (Skin::lozenge (c, 17));
        g.setColour (Skin::night);
        g.setFont (Skin::font (15, Skin::bold));
        g.drawText (juce::String (b + 1), badge, juce::Justification::centred);
    }
}

void EqEditor::resized()
{
    auto area = getLocalBounds();
    auto top = area.removeFromTop (54).reduced (14, 11);
    title.setBounds (top.withWidth (title.idealWidth()));
    const auto right = [&] (juce::Component& c, int wide, int gap) { c.setBounds (top.removeFromRight (wide)); top.removeFromRight (gap); };
    right (bypass, 34, 4);
    right (invert, 30, 10);
    right (resolution, 96, 6);
    right (phase, 124, 12);
    right (sideB, 30, 4);
    right (sideA, 30, 12);
    right (redo, 34, 4);
    right (undo, 34, 12);
    auto centre = juce::Rectangle<int> (280, 32).withCentre ({ juce::jmin (getWidth() / 2 - 60, top.getRight() - 150), 27 });
    back.setBounds (centre.removeFromLeft (32));
    next.setBounds (centre.removeFromRight (32));
    preset.setBounds (centre.reduced (4, 0));

    dock = area.removeFromBottom (164);
    auto strip = area.removeFromBottom (38).reduced (18, 5);
    graph.setBounds (area);
    analyser.setBounds (strip.removeFromLeft (84));
    span.setBounds (strip.removeFromRight (60));
    auto d = dock.reduced (18, 16);
    auto end = d.removeFromRight (206);
    meter.setBounds (end.removeFromRight (15).reduced (0, 4));
    end.removeFromRight (10);
    auto row = end.removeFromBottom (28);
    character.setBounds (row.removeFromLeft (row.getWidth() / 2).withTrimmedRight (3));
    autoGain.setBounds (row.withTrimmedLeft (3));
    const auto put = [] (Knob& k, juce::Rectangle<int> r) { k.label.setBounds (r.removeFromTop (18)); k.slider.setBounds (r); };
    end.removeFromBottom (2);
    put (scale, end.removeFromLeft (end.getWidth() / 2));
    put (output, end);
    dividers[1] = d.getRight() - 8;
    d.removeFromRight (22);
    hint.setBounds (d);

    auto left = d.removeFromLeft (190);
    auto head = left.removeFromTop (38);
    badge = head.removeFromLeft (42);
    remove.setBounds (head.removeFromRight (34).withSizeKeepingCentre (34, 30));
    head.removeFromRight (6);
    listen.setBounds (head.removeFromRight (34).withSizeKeepingCentre (34, 30));
    head.removeFromRight (6);
    power.setBounds (head.removeFromRight (34).withSizeKeepingCentre (34, 30));
    left.removeFromTop (8);
    shape.setBounds (left.removeFromTop (32));
    left.removeFromTop (8);
    slope.setBounds (left.removeFromLeft (100).withHeight (32));
    left.removeFromLeft (6);
    place.setBounds (left.withHeight (32));
    d.removeFromLeft (14);
    auto flags = d.removeFromRight (90);
    flags = flags.withSizeKeepingCentre (90, 104);
    spectral.setBounds (flags.removeFromTop (30));
    external.setBounds (flags.removeFromBottom (30));
    sloped.setBounds (flags.withSizeKeepingCentre (90, 30));
    d.removeFromRight (10);
    const int each = (d.getWidth() - 20) / 8;
    for (size_t i = 0; i < knobs.size(); ++i)
    {
        if (i == 3) { dividers[0] = d.getX() + 10; d.removeFromLeft (20); }
        put (knobs[i], d.removeFromLeft (each).reduced (0, 6));
    }
}
