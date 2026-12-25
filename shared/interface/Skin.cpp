#include "Skin.h"
#include <BinaryData.h>

using juce::Colour;

const Colour Skin::night { 0xff0a0b13 }, Skin::dusk { 0xff191b2b }, Skin::panel { 0xff141624 }, Skin::raised { 0xff202338 }, Skin::rim { 0xff2e3250 }, Skin::ivory { 0xfffbf4e6 }, Skin::muted { 0xffa3a6c0 }, Skin::faint { 0xff6c7093 };

Skin::Skin()
{
    setColour (juce::Label::textColourId, ivory);
    setColour (juce::Label::textWhenEditingColourId, ivory);
    setColour (juce::Label::backgroundWhenEditingColourId, night);
    setColour (juce::Label::outlineWhenEditingColourId, rim);
    setColour (juce::ComboBox::textColourId, ivory);
    setColour (juce::Slider::textBoxTextColourId, ivory);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::TextEditor::textColourId, ivory);
    setColour (juce::TextEditor::backgroundColourId, night);
    setColour (juce::TextEditor::highlightColourId, rim);
    setColour (juce::TextEditor::highlightedTextColourId, ivory);
    setColour (juce::CaretComponent::caretColourId, ivory);
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::textColourId, ivory);
    setColour (juce::ScrollBar::thumbColourId, rim.brighter (0.25f));
    setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::TextEditor::outlineColourId, rim);
    setColour (juce::TextEditor::focusedOutlineColourId, glass (4));
}

juce::Font Skin::font (float height, Weight weight)
{
    static const juce::Typeface::Ptr faces[] {
        juce::Typeface::createSystemTypefaceFor (BinaryData::FigtreeLight_ttf, BinaryData::FigtreeLight_ttfSize),
        juce::Typeface::createSystemTypefaceFor (BinaryData::FigtreeMedium_ttf, BinaryData::FigtreeMedium_ttfSize),
        juce::Typeface::createSystemTypefaceFor (BinaryData::FigtreeSemiBold_ttf, BinaryData::FigtreeSemiBold_ttfSize) };
    return juce::FontOptions (faces[weight]).withHeight (height);
}

Colour Skin::glass (int band)
{
    static const juce::uint32 jewels[] { 0xfff4b13f, 0xff4c9dff, 0xfff2587f, 0xff35d49a, 0xffa574ff, 0xffff7a4d, 0xff36d3ea, 0xffc3dc4a };
    return Colour (jewels[band < 0 ? 0 : band % 8]);
}

juce::Path Skin::lozenge (juce::Point<float> c, float r)
{
    juce::Path p;
    p.addQuadrilateral (c.x, c.y - r, c.x + r, c.y, c.x, c.y + r, c.x - r, c.y);
    return p.createPathWithRoundedCorners (r * 0.22f);
}

juce::Path Skin::icon (Icon kind, juce::Rectangle<float> a)
{
    juce::Path p;
    const float pi = juce::MathConstants<float>::pi;
    if (kind == Icon::undo || kind == Icon::redo)
    {
        p.startNewSubPath (0.34f, 0.12f);
        p.lineTo (0.1f, 0.36f);
        p.lineTo (0.34f, 0.6f);
        p.startNewSubPath (0.1f, 0.36f);
        p.lineTo (0.62f, 0.36f);
        p.addCentredArc (0.62f, 0.62f, 0.26f, 0.26f, 0, 0, pi);
        p.lineTo (0.4f, 0.88f);
        if (kind == Icon::redo) p.applyTransform (juce::AffineTransform::scale (-1, 1).translated (1, 0));
    }
    else if (kind == Icon::back || kind == Icon::next)
    {
        p.startNewSubPath (0.62f, 0.15f);
        p.lineTo (0.3f, 0.5f);
        p.lineTo (0.62f, 0.85f);
        if (kind == Icon::next) p.applyTransform (juce::AffineTransform::scale (-1, 1).translated (1, 0));
    }
    else if (kind == Icon::down)
    {
        p.startNewSubPath (0.1f, 0.32f);
        p.lineTo (0.5f, 0.72f);
        p.lineTo (0.9f, 0.32f);
    }
    else if (kind == Icon::link)
    {
        p.addRoundedRectangle (0.0f, 0.3f, 0.58f, 0.4f, 0.2f);
        p.addRoundedRectangle (0.42f, 0.3f, 0.58f, 0.4f, 0.2f);
    }
    else if (kind == Icon::listen)
    {
        p.addCentredArc (0.5f, 0.55f, 0.4f, 0.42f, 0, -pi / 2, pi / 2, true);
        p.addRoundedRectangle (0.06f, 0.55f, 0.18f, 0.34f, 0.07f);
        p.addRoundedRectangle (0.76f, 0.55f, 0.18f, 0.34f, 0.07f);
    }
    else if (kind == Icon::remove)
    {
        p.startNewSubPath (0.12f, 0.24f);
        p.lineTo (0.88f, 0.24f);
        p.startNewSubPath (0.38f, 0.22f);
        p.lineTo (0.4f, 0.08f);
        p.lineTo (0.6f, 0.08f);
        p.lineTo (0.62f, 0.22f);
        p.startNewSubPath (0.22f, 0.26f);
        p.lineTo (0.28f, 0.92f);
        p.lineTo (0.72f, 0.92f);
        p.lineTo (0.78f, 0.26f);
    }
    else if (kind == Icon::power)
    {
        p.addCentredArc (0.5f, 0.54f, 0.38f, 0.38f, 0, pi * 0.2f, pi * 1.8f, true);
        p.startNewSubPath (0.5f, 0.06f);
        p.lineTo (0.5f, 0.48f);
    }
    else if (kind == Icon::size)
    {
        for (const auto& [x, y] : { std::pair { 0.08f, 0.08f }, std::pair { 0.92f, 0.08f }, std::pair { 0.92f, 0.92f }, std::pair { 0.08f, 0.92f } })
        {
            p.startNewSubPath (x, y + (y < 0.5f ? 0.26f : -0.26f));
            p.lineTo (x, y);
            p.lineTo (x + (x < 0.5f ? 0.26f : -0.26f), y);
        }
    }
    else if (kind == Icon::star || kind == Icon::starred) p.addStar ({ 0.5f, 0.52f }, 5, 0.23f, 0.52f);
    else if (kind == Icon::close)
    {
        p.startNewSubPath (0.18f, 0.18f);
        p.lineTo (0.82f, 0.82f);
        p.startNewSubPath (0.82f, 0.18f);
        p.lineTo (0.18f, 0.82f);
    }
    p.applyTransform (juce::AffineTransform::scale (a.getWidth(), a.getHeight()).translated (a.getX(), a.getY()));
    return p;
}

juce::Font Skin::getLabelFont (juce::Label& l) { return dynamic_cast<juce::Slider*> (l.getParentComponent()) != nullptr ? font (15, bold) : l.getFont(); }

juce::Slider::SliderLayout Skin::getSliderLayout (juce::Slider& s)
{
    auto area = s.getLocalBounds();
    juce::Slider::SliderLayout l;
    if (s.getTextBoxPosition() != juce::Slider::NoTextBox) l.textBoxBounds = area.removeFromBottom (22);
    l.sliderBounds = area;
    return l;
}

void Skin::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float at, float, float, juce::Slider& s)
{
    const float from = -0.75f * juce::MathConstants<float>::pi, sweep = 1.5f * juce::MathConstants<float>::pi;
    const auto c = juce::Rectangle<int> (x, y, w, h).toFloat().getCentre().translated (0, 2);
    const float u = (float) juce::jmin (w, h) / 100, fade = s.isEnabled() ? 1.0f : 0.28f;
    const auto tint = s.findColour (juce::Slider::rotarySliderFillColourId);
    const bool lit = s.isEnabled() && (s.isMouseOverOrDragging());
    const auto arc = [&] (float a, float b, Colour colour, float width)
    {
        juce::Path p;
        p.addCentredArc (c.x, c.y, 44 * u, 44 * u, 0, from + sweep * a, from + sweep * juce::jmax (b, a + 0.001f), true);
        g.setColour (colour.withMultipliedAlpha (fade));
        g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    const float zero = s.getMinimum() < 0 && s.getMaximum() > 0 && s.getTextFromValue (s.getMinimum()) != "Off" ? (float) s.valueToProportionOfLength (0) : 0.0f;
    arc (0, 1, raised.brighter (0.12f), 5.5f * u);
    if (s.isEnabled())
    {
        arc (juce::jmin (zero, at), juce::jmax (zero, at), tint.withAlpha (lit ? 0.3f : 0.16f), 13 * u);
        arc (juce::jmin (zero, at), juce::jmax (zero, at), tint, 5.5f * u);
    }
    if (const float level = s.getProperties().getWithDefault ("level", 0.0f); level > 0.004f)
    {
        juce::Path p;
        p.addCentredArc (c.x, c.y, 37.5f * u, 37.5f * u, 0, from, from + sweep * level, true);
        g.setColour (glass (3).withMultipliedAlpha (fade));
        g.strokePath (p, juce::PathStrokeType (2 * u));
    }
    if (const float now = s.getProperties().getWithDefault ("now", -1.0f); now >= 0 && std::abs (now - zero) > 0.004f) arc (juce::jmin (zero, now), juce::jmax (zero, now), glass (0), 2.5f * u);
    const auto face = juce::Rectangle<float> (66 * u, 66 * u).withCentre (c);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.55f * fade), c.x, c.y + 6 * u, juce::Colours::transparentBlack, c.x, c.y + 46 * u, true));
    g.fillEllipse (face.expanded (9 * u).translated (0, 5 * u));
    g.setGradientFill (juce::ColourGradient (Colour (lit ? 0xff474c72 : 0xff3c4063).withMultipliedAlpha (fade), c.x, face.getY(), Colour (0xff1d2033).withMultipliedAlpha (fade), c.x, face.getBottom(), false));
    g.fillEllipse (face);
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.28f * fade), c.x, face.getY(), juce::Colours::white.withAlpha (0.02f), c.x, face.getBottom(), false));
    g.drawEllipse (face.reduced (0.5f), 1);
    juce::Path mark;
    mark.startNewSubPath (c.getPointOnCircumference (15 * u, from + sweep * at));
    mark.lineTo (c.getPointOnCircumference (27 * u, from + sweep * at));
    g.setColour (ivory.withMultipliedAlpha (fade));
    g.strokePath (mark, juce::PathStrokeType (4 * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void Skin::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto area = juce::Rectangle<int> (w, h).toFloat().reduced (0.5f);
    const float fade = box.isEnabled() ? 1.0f : 0.35f;
    g.setColour ((box.isMouseOver (true) ? raised.brighter (0.08f) : raised).withMultipliedAlpha (fade));
    g.fillRoundedRectangle (area, 8);
    g.setColour (rim.withMultipliedAlpha (fade));
    g.drawRoundedRectangle (area, 8, 1);
    juce::Path arrow;
    arrow.startNewSubPath ((float) w - 20, (float) h / 2 - 2);
    arrow.lineTo ((float) w - 15.5f, (float) h / 2 + 2.5f);
    arrow.lineTo ((float) w - 11, (float) h / 2 - 2);
    g.setColour (muted.withMultipliedAlpha (fade));
    g.strokePath (arrow, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void Skin::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (6, 0, box.getWidth() - 28, box.getHeight());
    label.setFont (font (14));
}

void Skin::drawButtonBackground (juce::Graphics& g, juce::Button& b, const Colour&, bool over, bool down)
{
    const auto area = b.getLocalBounds().toFloat().reduced (0.5f);
    const auto tint = b.findColour (juce::TextButton::buttonOnColourId);
    const float fade = b.isEnabled() ? 1.0f : 0.35f;
    if (b.getToggleState())
    {
        g.setColour (tint.withAlpha (0.24f * fade));
        g.fillRoundedRectangle (area, 8);
        g.setColour (tint.withAlpha (0.85f * fade));
        g.drawRoundedRectangle (area, 8, 1.2f);
        return;
    }
    g.setColour ((down || over ? raised.brighter (0.12f) : raised).withMultipliedAlpha (fade));
    g.fillRoundedRectangle (area, 8);
    g.setColour (rim.withMultipliedAlpha (fade));
    g.drawRoundedRectangle (area, 8, 1);
}

void Skin::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool over, bool)
{
    const auto* tool = dynamic_cast<Tool*> (&b);
    g.setColour ((b.getToggleState() || over ? ivory : muted).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.35f));
    if (tool != nullptr && tool->icon != Icon::none)
    {
        g.strokePath (icon (tool->icon, juce::Rectangle<float> (14, 14).withCentre (b.getLocalBounds().toFloat().getCentre())), juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        return;
    }
    g.setFont (font (13.5f));
    g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
    if (tool == nullptr || ! tool->dot) return;
    g.setColour (glass (0));
    g.fillEllipse ((float) b.getWidth() - 12, 6, 5, 5);
}

void Skin::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (panel);
    g.setColour (rim);
    g.drawRect (0, 0, w, h);
}

void Skin::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool separator, bool active, bool over, bool ticked, bool more, const juce::String& text, const juce::String&, const juce::Drawable*, const Colour*)
{
    if (separator)
    {
        g.setColour (rim);
        g.fillRect (area.reduced (10, 0).withSizeKeepingCentre (area.getWidth() - 20, 1));
        return;
    }
    if (over && active)
    {
        g.setColour (raised.brighter (0.1f));
        g.fillRoundedRectangle (area.toFloat().reduced (4, 1), 6);
    }
    if (ticked)
    {
        g.setColour (glass (0));
        g.fillPath (lozenge ({ (float) area.getX() + 15, (float) area.getCentreY() }, 4.5f));
    }
    if (more)
    {
        g.setColour (muted);
        g.strokePath (icon (Icon::next, juce::Rectangle<float> (9, 9).withCentre ({ (float) area.getRight() - 14, (float) area.getCentreY() })), juce::PathStrokeType (1.5f));
    }
    g.setColour (active ? ivory : faint);
    g.setFont (font (14.5f));
    g.drawText (text, area.withTrimmedLeft (28).withTrimmedRight (10), juce::Justification::centredLeft);
}

// Hiding the pointer during a drag

void Grip::press (const juce::MouseEvent& e)
{
    home = e.source.getScreenPosition();
    held = false;
}

void Grip::drag (const juce::MouseEvent& e)
{
    if (held || ! e.source.canDoUnboundedMovement()) return;
    e.source.enableUnboundedMouseMovement (true, false);
    held = e.source.isUnboundedMouseMovementEnabled();
}

void Grip::release (juce::Component& c, const juce::MouseEvent& e)
{
    if (! std::exchange (held, false)) return;
    const auto shape = c.getMouseCursor();
    c.setMouseCursor (juce::MouseCursor::NoCursor);
    e.source.enableUnboundedMouseMovement (false, true);
    auto source = e.source;
    source.setScreenPosition (home);
    c.setMouseCursor (shape);
}

// Knobs

void Dial::mouseDown (const juce::MouseEvent& e)
{
    last = slow = e.position;
    grip.press (e);
    if (isEnabled() && e.mods.isCommandDown() && isDoubleClickReturnEnabled())
    {
        const ScopedDragNotification drag (*this);
        setValue (getDoubleClickReturnValue(), juce::sendNotificationSync);
        return;
    }
    juce::Slider::mouseDown (e);
}

void Dial::mouseDrag (const juce::MouseEvent& e)
{
    slow += (e.position - last) * (e.mods.isShiftDown() ? 0.1f : 1.0f);
    last = e.position;
    juce::Slider::mouseDrag (e.withNewPosition (slow));
    if (isEnabled()) grip.drag (e);
}

void Dial::mouseUp (const juce::MouseEvent& e)
{
    grip.release (*this, e);
    juce::Slider::mouseUp (e);
}

void Dial::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    auto less = w;
    if (e.mods.isShiftDown())
    {
        less.deltaX *= 0.1f;
        less.deltaY *= 0.1f;
    }
    juce::Slider::mouseWheelMove (e, less);
}

// A value with steps, that also moves freely

void Stepper::paint (juce::Graphics& g)
{
    const auto box = getLocalBounds().toFloat().reduced (0.5f);
    const float fade = isEnabled() ? 1.0f : 0.4f;
    g.setColour (Skin::raised.withMultipliedAlpha (fade));
    g.fillRoundedRectangle (box, 7);
    g.setColour (Skin::rim.brighter (isMouseOverOrDragging() && isEnabled() ? 0.3f : 0.0f).withMultipliedAlpha (fade));
    g.drawRoundedRectangle (box, 7, 1);
    g.setColour (Skin::ivory.withMultipliedAlpha (fade));
    g.setFont (Skin::font (13.5f));
    g.drawText (words != nullptr ? words() : getTextFromValue (getValue()), getLocalBounds().withTrimmedLeft (10).withTrimmedRight (20), juce::Justification::centredLeft);
    g.setColour (Skin::muted.withMultipliedAlpha (fade));
    g.strokePath (Skin::icon (Skin::Icon::down, juce::Rectangle<float> (9, 9).withCentre ({ box.getRight() - 14, box.getCentreY() })), juce::PathStrokeType (1.5f));
}

void Stepper::put (double v)
{
    const ScopedDragNotification whole (*this);
    setValue (v, juce::sendNotificationSync);
}

double Stepper::inside (double v) const
{
    double low = getMaximum(), high = getMinimum();
    for (double s : steps)
        if (fits == nullptr || fits (s)) { low = std::min (low, s); high = std::max (high, s); }
    return low <= high ? juce::jlimit (low, high, v) : v;
}

void Stepper::menu()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&getLookAndFeel());
    const juce::Component::SafePointer<Stepper> me (this);
    for (double v : steps)
        if (fits == nullptr || fits (v)) m.addItem (getTextFromValue (v), true, std::abs (v - inside (getValue())) < 0.05, [me, v] { if (me != nullptr) me->put (v); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
}

void Stepper::mouseDown (const juce::MouseEvent& e)
{
    if (! isEnabled()) return;
    if (e.mods.isCommandDown() && isDoubleClickReturnEnabled()) return put (getDoubleClickReturnValue());
    grip.press (e);
    last = e.position;
    from = valueToProportionOfLength (inside (getValue()));
}

void Stepper::mouseDrag (const juce::MouseEvent& e)
{
    if (! isEnabled() || (drag == nullptr && (e.mods.isCommandDown() || e.getDistanceFromDragStart() < 4))) return;
    if (drag == nullptr) drag = std::make_unique<ScopedDragNotification> (*this);
    grip.drag (e);
    const auto by = e.position - last;
    last = e.position;
    from = juce::jlimit (0.0, 1.0, from + (by.x - by.y) * (e.mods.isShiftDown() ? 0.1 : 1.0) / 300);
    const double v = inside (proportionOfLengthToValue (from));
    from = juce::jlimit (valueToProportionOfLength (inside (getMinimum())), valueToProportionOfLength (inside (getMaximum())), from);
    setValue (v, juce::sendNotificationSync);
}

void Stepper::mouseUp (const juce::MouseEvent& e)
{
    grip.release (*this, e);
    if (drag != nullptr) drag.reset();
    else if (isEnabled() && ! e.mods.isCommandDown()) menu();
}

void Stepper::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (! isEnabled() || steps.empty()) return;
    const float turn = std::abs (w.deltaY) > std::abs (w.deltaX) ? w.deltaY : w.deltaX;
    if (e.mods.isShiftDown()) return put (inside (inside (getValue()) + (turn > 0 ? 0.5 : -0.5)));
    wheel += turn * 4;
    if (std::abs (wheel) < 1) return;
    const bool up = wheel > 0;
    wheel = 0;
    const double now = inside (getValue());
    double best = now;
    for (double v : steps)
    {
        if (fits != nullptr && ! fits (v)) continue;
        if (up && v > now + 0.05) { best = v; break; }
        if (! up && v < now - 0.05) best = v;
    }
    if (best != now) put (best);
}

void Choice::showPopup()
{
    if (more == nullptr || ! isEnabled()) return juce::ComboBox::showPopup();
    juce::PopupMenu m;
    m.setLookAndFeel (&getLookAndFeel());
    for (int i = 0; i < getNumItems(); ++i) m.addItem (getItemId (i), getItemText (i), true, getItemId (i) == getSelectedId());
    m.addSeparator();
    more (m);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withItemThatMustBeVisible (getSelectedId()).withMinimumWidth (getWidth()).withMaximumNumColumns (1).withStandardItemHeight (getHeight()),
                     [box = juce::Component::SafePointer<Choice> (this)] (int picked)
                     {
                         if (box == nullptr) return;
                         box->hidePopup();
                         if (picked > 0) box->setSelectedId (picked);
                     });
}
