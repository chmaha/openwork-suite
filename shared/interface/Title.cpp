#include "Title.h"

namespace
{
float widthOf (const juce::Font& f, const juce::String& text) { return juce::GlyphArrangement::getStringWidth (f, text); }

float drawName (juce::Graphics& g, const juce::String& name, float height, float x, juce::Rectangle<int> row)
{
    const auto thin = Skin::font (height, Skin::light), thick = Skin::font (height, Skin::bold);
    g.setColour (Skin::ivory);
    g.setFont (thin);
    g.drawText ("Openwork", row.withX ((int) x).withWidth (400), juce::Justification::centredLeft, false);
    x += widthOf (thin, "Openwork") + height * 0.3f;
    g.setFont (thick);
    g.drawText (name, row.withX ((int) x).withWidth (400), juce::Justification::centredLeft, false);
    return x + widthOf (thick, name);
}

float nameWidth (const juce::String& name, float height)
{
    return widthOf (Skin::font (height, Skin::light), "Openwork") + height * 0.3f + widthOf (Skin::font (height, Skin::bold), name);
}
}

// Title

Title::Title (const Product& p) : juce::Button ("About Openwork " + p.name), about (p), product (p)
{
    setTooltip ("About Openwork " + p.name);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    onClick = [this] { about.open(); };
}

int Title::idealWidth() const
{
    return (int) std::ceil (33 + nameWidth (product.name, 20) + 8 + widthOf (Skin::font (12.5f), product.version) + 6);
}

void Title::drawMark (juce::Graphics& g, juce::Point<float> centre, float size)
{
    constexpr int panes[] { 0, 2, 4, 1 };
    for (int i = 0; i < 4; ++i)
    {
        g.setColour (Skin::glass (panes[i]));
        g.fillPath (Skin::lozenge (centre.getPointOnCircumference (size * 1.18f, (float) i * juce::MathConstants<float>::halfPi), size));
    }
}

void Title::paintButton (juce::Graphics& g, bool over, bool)
{
    const auto row = getLocalBounds();
    drawMark (g, { 14, (float) row.getCentreY() }, over ? 6.0f : 5.6f);
    const auto name = (float) getWidth() < 33 + nameWidth (product.name, 20) ? product.name.fromLastOccurrenceOf (" ", false, false) : product.name;
    const float end = drawName (g, name, 20, 33, row);
    if (getWidth() < idealWidth()) return;
    g.setColour (over ? Skin::ivory : Skin::muted);
    g.setFont (Skin::font (12.5f));
    g.drawText (product.version, row.withX ((int) end + 8).withWidth (80).translated (0, 2), juce::Justification::centredLeft, false);
}

// About

About::About (const Product& p) : product (p)
{
    setWantsKeyboardFocus (true);
    addAndMakeVisible (done);
    done.onClick = [this] { close(); };
    const std::pair<const char*, const char*> places[] { { "Source code and updates", "https://github.com/chmaha/openwork-suite" }, { "Report a problem", "https://github.com/chmaha/openwork-suite/issues" }, { "GNU General Public License, version 3", "https://www.gnu.org/licenses/gpl-3.0.html" } };
    for (const auto& [text, address] : places)
    {
        auto* link = links.add (new juce::HyperlinkButton (text, juce::URL (address)));
        link->setFont (Skin::font (14.5f), false, juce::Justification::centred);
        link->setColour (juce::HyperlinkButton::textColourId, Skin::glass (1).brighter (0.25f));
        addAndMakeVisible (link);
    }
}

void About::open()
{
    if (auto* parent = getParentComponent()) setBounds (parent->getLocalBounds());
    setVisible (true);
    toFront (true);
    grabKeyboardFocus();
}

void About::close()
{
    setVisible (false);
}

void About::parentSizeChanged()
{
    if (auto* parent = getParentComponent()) setBounds (parent->getLocalBounds());
}

void About::mouseDown (const juce::MouseEvent& e)
{
    if (! card().contains (e.getPosition())) close();
}

bool About::keyPressed (const juce::KeyPress& k)
{
    if (k != juce::KeyPress::escapeKey && k != juce::KeyPress::returnKey) return false;
    close();
    return true;
}

void About::paint (juce::Graphics& g)
{
    g.fillAll (Skin::night.withAlpha (0.78f));
    auto box = card();
    g.setGradientFill (juce::ColourGradient (Skin::raised, 0, (float) box.getY(), Skin::panel, 0, (float) box.getBottom(), false));
    g.fillRoundedRectangle (box.toFloat(), 12);
    g.setColour (Skin::rim);
    g.drawRoundedRectangle (box.toFloat().reduced (0.5f), 12, 1);
    box.removeFromTop (26);
    Title::drawMark (g, box.removeFromTop (44).toFloat().getCentre(), 13);
    box.removeFromTop (12);
    const auto name = box.removeFromTop (34);
    drawName (g, product.name, 28, (float) name.getCentreX() - nameWidth (product.name, 28) / 2, name);
    const auto line = [&] (const juce::String& text, int height, float size, juce::Colour colour)
    {
        g.setColour (colour);
        g.setFont (Skin::font (size));
        g.drawText (text, box.removeFromTop (height), juce::Justification::centred);
    };
    line ("Version " + product.version, 24, 14.5f, Skin::muted);
    line (product.purpose, 24, 14.5f, Skin::ivory);
    line (juce::String::fromUTF8 ("\xc2\xa9 2026 chmaha. Free, open source software."), 24, 13.5f, Skin::muted);
    box.removeFromTop (84);
    line ("Made with JUCE, clap-juce-extensions and the Figtree typeface.", 20, 12.5f, Skin::muted);
}

void About::resized()
{
    auto box = card();
    done.setBounds (box.removeFromBottom (54).withSizeKeepingCentre (96, 32).translated (0, -6));
    box.removeFromTop (26 + 44 + 12 + 34 + 72 + 6);
    for (auto* link : links) link->setBounds (box.removeFromTop (25).withSizeKeepingCentre (280, 24));
}
