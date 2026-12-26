#include "Picker.h"

using namespace openwork::gate;

Picker::Picker (GateProcessor& p, Skin& skin) : processor (p)
{
    setLookAndFeel (&skin);
    setTitle ("Opens for");
    setTooltip ("Every hit becomes a dot. Click the ones the gate should open for, and click again to take one back");
    door.setTooltip ("Click a few hits, and the gate opens only for hits that sound like them");
    door.setColour (juce::TextButton::buttonOnColourId, Skin::glass (3));
    door.onClick = [this] { turn (! open()); };
    power.setClickingTogglesState (true);
    power.setTooltip ("The gate opens only for hits like your examples. Adds 12 ms of delay, which the host makes up for");
    power.setColour (juce::TextButton::buttonOnColourId, Skin::glass (3));
    clear.setTooltip ("Removes the dots. Your examples stay");
    clear.onClick = [this] { dots.clear(); over = {}; repaint(); };
    forget.setTooltip ("Removes your examples");
    forget.onClick = [this] { processor.teach ({}); };
    slider.setSliderStyle (juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    slider.setColour (juce::Slider::trackColourId, Skin::glass (3));
    slider.setColour (juce::Slider::backgroundColourId, Skin::rim);
    slider.setColour (juce::Slider::thumbColourId, Skin::ivory);
    slider.setTitle ("Only close matches to anything similar");
    slider.setTooltip ("How much a hit may differ from your examples");
    for (auto* c : std::initializer_list<juce::Component*> { &power, &clear, &forget, &slider }) addAndMakeVisible (c);
    powers = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.tree, "picks", power);
    slides = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.tree, "near", slider);
    setVisible (false);
}

Picker::~Picker()
{
    processor.looks = false;
    setLookAndFeel (nullptr);
}

void Picker::turn (bool on)
{
    if (on == open()) return;
    setVisible (on);
    if (on) { toFront (false); advance(); }
    if (changed) changed();
}

void Picker::advance()
{
    const bool now = processor.on ("picks");
    processor.looks = open();
    door.setToggleState (open() || now, juce::dontSendNotification);
    examples = processor.taught();
    reach = processor.value ("near");
    processor.collect ([this] (const Print& p)
    {
        if (! open()) return;
        if (dots.size() >= most) { dots.erase (dots.begin()); over = {}; }
        dots.push_back ({ p, 0 });
    });
    if (! open()) return;
    for (auto& d : dots) d.age += 0.025f;
    forget.setEnabled (examples.count > 0);
    clear.setEnabled (! dots.empty());
    repaint();
}

// Dots: dark to bright, quiet to loud

juce::Point<float> Picker::place (const Print& p) const
{
    const auto a = canvas().reduced (46, 44);
    return { a.getX() + (float) juce::jlimit (0.0, 1.0, p.bright()) * a.getWidth(), juce::jmap (juce::jlimit (deepest, 0.0f, p.loud), deepest, 0.0f, a.getBottom(), a.getY()) };
}

Picker::Found Picker::find (juce::Point<float> at) const
{
    Found f;
    float least = 14;
    for (int i = 0; i < examples.count; ++i)
        if (const float d = place (examples.print[(size_t) i]).getDistanceFrom (at); d < least) { least = d; f = { -1, i }; }
    if (f.example >= 0) return f;
    for (int i = (int) dots.size(); --i >= 0;)
        if (const float d = place (dots[(size_t) i].print).getDistanceFrom (at); d < least) { least = d; f = { i, -1 }; }
    return f;
}

void Picker::mouseMove (const juce::MouseEvent& e)
{
    over = find (e.position);
    setMouseCursor (over.dot >= 0 || over.example >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void Picker::mouseExit (const juce::MouseEvent&) { over = {}; }

void Picker::mouseDown (const juce::MouseEvent& e)
{
    examples = processor.taught();
    const auto f = find (e.position);
    auto next = examples;
    if (f.example >= 0)
    {
        for (int i = f.example; i + 1 < next.count; ++i) next.print[(size_t) i] = next.print[(size_t) i + 1];
        --next.count;
    }
    else if (f.dot >= 0 && next.count < Examples::most) next.print[(size_t) next.count++] = dots[(size_t) f.dot].print;
    else return;
    processor.undo.beginNewTransaction();
    processor.teach (next);
    examples = next;
    over = {};
    repaint();
}

void Picker::resized()
{
    auto r = getLocalBounds().removeFromRight (side).reduced (16, 14);
    r.removeFromTop (26);
    power.setBounds (r.removeFromTop (30));
    r.removeFromTop (8);
    slider.setBounds (r.removeFromTop (24));
    auto foot = getLocalBounds().removeFromRight (side).reduced (16, 14).removeFromBottom (110).removeFromTop (30);
    clear.setBounds (foot.removeFromLeft (foot.getWidth() / 2 - 4));
    foot.removeFromLeft (8);
    forget.setBounds (foot);
}

void Picker::paint (juce::Graphics& g)
{
    const auto left = juce::Justification::centredLeft, right = juce::Justification::centredRight;
    const auto write = [&] (const juce::String& t, juce::Rectangle<float> at, juce::Justification how, juce::Colour c, float size, Skin::Weight weight = Skin::medium)
    {
        g.setColour (c);
        g.setFont (Skin::font (size, weight));
        g.drawText (t, at, how);
    };
    const auto area = canvas();
    g.fillAll (Skin::night);
    g.setGradientFill (juce::ColourGradient (Skin::dusk, area.getCentreX(), 0, Skin::night, area.getCentreX(), area.getBottom(), false));
    g.fillRect (area);
    const auto plot = area.reduced (46, 44);
    for (int db = -48; db < 0; db += 12)
    {
        const float y = juce::jmap ((float) db, deepest, 0.0f, plot.getBottom(), plot.getY());
        g.setColour (Skin::rim.withAlpha (0.5f));
        g.fillRect (area.getX(), y, area.getWidth(), 1.0f);
        write (juce::String (db), { area.getX() + 8, y + 2, 34, 14 }, left, Skin::faint, 12);
    }
    write ("Dark", { plot.getX(), area.getBottom() - 26, 80, 18 }, left, Skin::muted, 12);
    write ("Bright", { plot.getRight() - 80, area.getBottom() - 26, 80, 18 }, right, Skin::muted, 12);
    write ("Loud", { plot.getX(), area.getY() + 10, 80, 18 }, left, Skin::muted, 12);

    int passing = 0, unsure = 0;
    const auto wanted = Skin::glass (3), other = Skin::glass (2);
    for (size_t i = 0; i < dots.size(); ++i)
    {
        const auto& d = dots[i];
        const double apart = examples.apart (d.print);
        const bool in = examples.count > 0 && apart <= reach, close = examples.count > 0 && std::abs (apart - reach) < 0.5;
        passing += in;
        unsure += close;
        const auto at = place (d.print);
        const auto colour = examples.count == 0 ? Skin::ivory : in ? wanted : other;
        const float fresh = juce::jmax (0.0f, 1 - d.age / 0.4f), size = 8 + 8 * fresh + (over.dot == (int) i ? 4.0f : 0.0f);
        const auto ball = juce::Rectangle<float> (size, size).withCentre (at);
        g.setColour (colour.withAlpha (juce::jmin (1.0f, (in || examples.count == 0 ? 0.65f : 0.35f) + fresh)));
        if (close) g.drawEllipse (ball, 1.6f);
        else g.fillEllipse (ball);
    }
    for (int i = 0; i < examples.count; ++i)
    {
        const auto at = place (examples.print[(size_t) i]);
        g.setColour (wanted);
        g.fillEllipse (juce::Rectangle<float> (9, 9).withCentre (at));
        g.setColour (over.example == i ? Skin::ivory : wanted);
        g.drawEllipse (juce::Rectangle<float> (21, 21).withCentre (at), 2.2f);
    }
    if (dots.empty() && examples.count == 0)
    {
        g.setColour (Skin::muted);
        g.setFont (Skin::font (20, Skin::light));
        g.drawFittedText ("Play the drums. Every hit becomes a dot, and you click the ones you want", area.toNearestInt().reduced (60, 30), juce::Justification::centred, 3, 1.0f);
    }

    auto panel = getLocalBounds().toFloat().removeFromRight ((float) side);
    g.setColour (Skin::panel);
    g.fillRect (panel);
    g.setColour (Skin::rim);
    g.fillRect (panel.withWidth (1));
    auto r = panel.reduced (16, 14);
    write ("Opens for", r.removeFromTop (22), left, Skin::ivory, 14, Skin::bold);
    r.removeFromTop (66);
    auto ends = r.removeFromTop (18);
    write ("Only close matches", ends, left, Skin::muted, 12);
    write ("Anything similar", ends, right, Skin::muted, 12);
    r.removeFromTop (6);
    auto foot = r.removeFromBottom (110).withTrimmedTop (36);
    g.setColour (Skin::muted);
    g.setFont (Skin::font (12));
    g.drawFittedText ("Click three or four hits, soft and loud ones. A hit must also pass the threshold. When two drums hit at once, the bleed gets through.", foot.toNearestInt(), juce::Justification::topLeft, 4, 1.0f);
    const juce::String all (dots.size());
    const std::array<std::pair<const char*, juce::String>, 4> rows { { { "Examples", juce::String (examples.count) + " of " + juce::String (Examples::most) }, { "Hits like them", examples.count == 0 ? juce::String ("-") : juce::String (passing) + " of " + all }, { "Unsure", examples.count == 0 ? juce::String ("-") : juce::String (unsure) }, { "Added delay", processor.on ("picks") ? "12 ms" : "none" } } };
    const float tall = juce::jmin (27.0f, r.getHeight() / (float) rows.size());
    for (const auto& [name, value] : rows)
    {
        auto line = r.removeFromTop (tall);
        write (name, line, left, Skin::muted, 13);
        write (value, line, right, Skin::ivory, 18, Skin::light);
    }
}
