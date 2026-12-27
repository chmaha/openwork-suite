#include "Adviser.h"

Adviser::Adviser (Base& b, Skin& skin, Catch& main, Catch* other, Words w) : base (b), caught (main), beside (other), words (w), apply (w.use)
{
    setLookAndFeel (&skin);
    setTitle ("Suggest");
    door.setTooltip (words.purpose);
    door.setColour (juce::TextButton::buttonOnColourId, Skin::glass (3));
    door.onClick = [this] { turn (! open()); };
    ear.setTooltip ("Play the part that matters most while this is on. Ten seconds are usually enough");
    ear.onClick = [this] { listen (! caught.listening()); };
    apply.setColour (juce::TextButton::buttonOnColourId, Skin::glass (3));
    apply.onClick = [this] { use(); };
    slider.setSliderStyle (juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    slider.setRange (0, 100, 1);
    slider.setDoubleClickReturnValue (true, 50);
    slider.setValue (50, juce::dontSendNotification);
    slider.setColour (juce::Slider::trackColourId, Skin::glass (3));
    slider.setColour (juce::Slider::backgroundColourId, Skin::rim);
    slider.setColour (juce::Slider::thumbColourId, Skin::ivory);
    slider.setTitle (juce::String (words.less) + " to " + words.more);
    slider.onValueChange = [this] { repaint(); };
    for (auto* c : std::initializer_list<juce::Component*> { &ear, &apply, &slider }) addAndMakeVisible (c);
    setVisible (false);
}

Adviser::~Adviser()
{
    stop();
    setLookAndFeel (nullptr);
}

void Adviser::stop()
{
    round = -1;
    caught.listen (false);
    if (beside != nullptr) beside->listen (false);
    pool.removeAllJobs (true, 10000);
    arrived = nullptr;
}

// Listening

void Adviser::turn (bool on)
{
    if (on == open()) return;
    if (! on && caught.listening()) listen (false);
    setVisible (on);
    door.setToggleState (on, juce::dontSendNotification);
    if (on)
    {
        toFront (false);
        advance();
    }
    if (changed) changed();
}

void Adviser::listen (bool on)
{
    message = {};
    caught.listen (on);
    if (beside != nullptr) beside->listen (on);
    if (on)
    {
        ++round;
        busy = false;
        sound = second = nullptr;
        forget();
        repaint();
        return;
    }
    hear (caught.take(), beside != nullptr ? beside->take() : std::vector<float> {}, caught.sampleRate());
}

void Adviser::hear (std::vector<float> main, std::vector<float> other, double hz)
{
    float top = 0;
    for (const auto* s : { &main, &other }) for (float v : *s) top = juce::jmax (top, std::abs (v));
    if ((double) main.size() / 2 < 5 * hz) message = "Listen for at least five seconds";
    else if (top < 1e-3f) message = "Nothing but silence came in";
    else
    {
        message = {};
        sound = std::make_shared<const std::vector<float>> (std::move (main));
        second = std::make_shared<const std::vector<float>> (std::move (other));
        rate = hz;
        begin();
    }
    repaint();
}

void Adviser::begin()
{
    if (sound == nullptr) return;
    around = depends();
    quiet = 0;
    const int mine = ++round;
    busy = true;
    pool.addJob ([this, mine, job = work(), a = sound, b = second, hz = rate]
    {
        if (round != mine) return;
        auto done = job (*a, *b, hz, round, mine);
        const std::lock_guard lock (desk);
        if (round == mine) arrived = std::move (done);
    });
}

void Adviser::advance()
{
    if (! open()) return;
    if (caught.listening())
    {
        if (caught.seconds() >= Catch::longest) listen (false);
        repaint();
    }
    if (sound != nullptr)
    {
        if (const auto now = depends(); now != around) { around = now; quiet = 8; }
        else if (quiet > 0 && --quiet == 0) begin();
    }
    Publish done;
    {
        const std::lock_guard lock (desk);
        std::swap (done, arrived);
    }
    if (done)
    {
        done();
        busy = false;
        repaint();
    }
    ear.setButtonText (caught.listening() ? "Stop" : sound != nullptr ? "Listen again" : "Listen");
    const bool good = sound != nullptr && ready();
    apply.setEnabled (good && quiet == 0 && ! busy);
    apply.setToggleState (apply.isEnabled(), juce::dontSendNotification);
    slider.setEnabled (good);
}

void Adviser::use()
{
    if (! ready()) return;
    base.tree.copyState();
    base.undo.beginNewTransaction();
    write();
    base.tree.copyState();
    turn (false);
}

// Drawing

void Adviser::text (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> at, juce::Justification how, juce::Colour c, float size, Skin::Weight weight)
{
    g.setColour (c);
    g.setFont (Skin::font (size, weight));
    g.drawText (t, at, how);
}

juce::String Adviser::number (double v, int digits)
{
    const juce::String s (v, digits);
    return s.containsAnyOf ("123456789") ? s : s.removeCharacters ("-");
}

void Adviser::resized()
{
    auto r = getLocalBounds().removeFromRight (side).reduced (16, 14);
    r.removeFromTop (26);
    ear.setBounds (r.removeFromTop (30));
    r.removeFromTop (8);
    slider.setBounds (r.removeFromTop (24));
    apply.setBounds (getLocalBounds().removeFromRight (side).reduced (16, 14).removeFromBottom (74).removeFromTop (30));
}

void Adviser::paint (juce::Graphics& g)
{
    const auto left = juce::Justification::centredLeft, right = juce::Justification::centredRight;
    const auto area = canvas();
    g.fillAll (Skin::night);
    g.setGradientFill (juce::ColourGradient (Skin::dusk, area.getCentreX(), 0, Skin::night, area.getCentreX(), area.getBottom(), false));
    g.fillRect (area);
    const bool heard = sound != nullptr && ready();
    if (heard) picture (g, area);
    else
    {
        const auto seconds = (int) caught.seconds();
        const auto say = message.isNotEmpty() ? message : caught.listening() ? "Listening, " + juce::String (seconds) + (seconds == 1 ? " second" : " seconds") : busy ? juce::String ("Working it out") : sound != nullptr && trouble().isNotEmpty() ? trouble() : juce::String ("Play the part that matters most and press Listen");
        g.setColour (Skin::muted);
        g.setFont (Skin::font (20, Skin::light));
        g.drawFittedText (say, area.toNearestInt().reduced (60, 30), juce::Justification::centred, 3, 1.0f);
    }
    auto panel = getLocalBounds().toFloat().removeFromRight ((float) side);
    g.setColour (Skin::panel);
    g.fillRect (panel);
    g.setColour (Skin::rim);
    g.fillRect (panel.withWidth (1));
    auto r = panel.reduced (16, 14);
    text (g, "Suggestion", r.removeFromTop (22), left, Skin::ivory, 14, Skin::bold);
    r.removeFromTop (66);
    auto ends = r.removeFromTop (18);
    text (g, words.less, ends, left, Skin::muted, 12);
    text (g, words.more, ends, right, Skin::muted, 12);
    r.removeFromTop (6 + (float) extra());
    auto foot = r.removeFromBottom (74).withTrimmedTop (36);
    g.setColour (Skin::muted);
    g.setFont (Skin::font (12));
    g.drawFittedText (words.note, foot.toNearestInt(), juce::Justification::topLeft, 3, 1.0f);
    if (! heard) return;
    const auto all = rows();
    const float tall = juce::jmin (27.0f, r.getHeight() / (float) juce::jmax ((size_t) 1, all.size()));
    for (const auto& row : all)
    {
        auto line = r.removeFromTop (tall);
        text (g, row.name, line, left, Skin::muted, 13);
        if (row.unit.isNotEmpty())
        {
            const float wide = juce::GlyphArrangement::getStringWidth (Skin::font (12), row.unit) + 5;
            text (g, row.unit, line.removeFromRight (wide), right, Skin::muted, 12);
        }
        text (g, row.value, line, right, Skin::ivory, 18, Skin::light);
    }
}
