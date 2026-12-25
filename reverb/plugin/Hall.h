#pragma once
#include "Processor.h"
#include "Skin.h"

// The page for the room around the listener: what the pairs share, what differs between front and rear, and each row of speakers

class Hall : public juce::Component
{
public:
    explicit Hall (ReverbProcessor& p) : processor (p)
    {
        for (auto* s : { &share, &lean, &level, &delay, &width })
        {
            s->setSliderStyle (juce::Slider::LinearHorizontal);
            s->setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
            s->setColour (juce::Slider::trackColourId, Skin::glass (4));
            s->setColour (juce::Slider::backgroundColourId, Skin::rim);
            s->setColour (juce::Slider::thumbColourId, Skin::ivory);
            addAndMakeVisible (s);
        }
        share.setTooltip ("How much each pair of speakers hears of the others. At 0 % every pair has a reverb of its own");
        lean.setTooltip ("Left: more at the front, less at the rear. Right: the other way round. Double-click to make them equal");
        level.setTooltip ("Level of the reverb in these speakers. All the way left switches it off");
        delay.setTooltip ("Starts the reverb in these speakers later");
        width.setTooltip ("Width of the reverb in these speakers, on top of Width");
        links[0] = std::make_unique<Link> (p.tree, "share", share);
        share.getProperties().set ("parameter", "share");
        for (size_t i = 0; i < knobs.size(); ++i)
        {
            auto& k = knobs[i];
            k.setButtonText (P::tilts[i].name);
            k.setTooltip (P::tilts[i].tip);
            k.setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
            k.onClick = [this, i] { knob = i; bind(); };
            addAndMakeVisible (k);
        }
        bind();
    }

    void choose (Speakers::Row r) { chosen = r; bind(); }
    Speakers::Row row() const { return chosen; }
    size_t tilt() const { return knob; }
    void tilt (size_t i) { knob = i; bind(); }

    void follow()
    {
        if (! processor.speakers().has (chosen)) choose (processor.speakers().has (Speakers::rear) ? Speakers::rear : Speakers::front);
        if (isShowing()) repaint();
    }

    juce::String mark (int pair) const
    {
        const auto toward = processor.towards();
        if (pair >= (int) toward.size()) return {};
        const auto s = processor.settings (processor.speakers().pairs[(size_t) pair], toward[(size_t) pair]);
        if (s.idle) return "off";
        const auto percent = [] (double v) { return juce::String (juce::roundToInt (100 * v)) + " %"; };
        switch (knob)
        {
            case 0: return juce::String (s.decay * s.pace, 1) + " s";
            case 1: return percent (s.distance);
            case 2: { const double db = juce::Decibels::gainToDecibels (s.trim); return (db > 0.05 ? "+" : "") + juce::String (std::abs (db) < 0.05 ? 0.0 : db, 1) + " dB"; }
            case 3: return percent (s.width);
            case 4: return juce::String (juce::roundToInt (s.predelay)) + " ms";
            case 5: return percent (s.build);
            case 6: return percent (s.brightness);
            case 7: return percent (s.body);
            case 8: return juce::String (s.ducking, 1) + " dB";
            default: return percent (s.movement);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds();
        r.removeFromTop (22);
        share.setBounds (r.removeFromTop (24));
        r.removeFromTop (10);
        const int wide = (r.getWidth() - 12) / 3;
        for (size_t i = 0; i < knobs.size(); ++i) knobs[i].setBounds (r.getX() + (int) (i % 3) * (wide + 6), r.getY() + (int) (i / 3) * 28, wide, 25);
        r.removeFromTop (114);
        lean.setBounds (r.removeFromTop (24));
        r.removeFromTop (18 + 12 + 24);
        for (auto* s : { &level, &delay, &width }) s->setBounds (r.removeFromTop (28).withTrimmedLeft (52).withTrimmedRight (64));
    }

    void paint (juce::Graphics& g) override
    {
        const auto say = [&g] (const juce::String& t, juce::Rectangle<int> at, juce::Justification how, juce::Colour c, Skin::Weight w = Skin::medium)
        {
            g.setColour (c);
            g.setFont (Skin::font (13, w));
            g.drawText (t, at, how);
        };
        const auto text = [this] (const juce::String& id) { return processor.tree.getParameter (id)->getCurrentValueAsText(); };
        const auto head = getLocalBounds().withHeight (22);
        say ("Share between pairs", head, juce::Justification::centredLeft, Skin::ivory, Skin::bold);
        say (text ("share"), head, juce::Justification::centredRight, Skin::ivory);
        const auto ends = lean.getBounds().withY (lean.getBottom()).withHeight (18);
        const int v = juce::roundToInt (processor.value (juce::String ("tilt_") + P::tilts[knob].id));
        say ("More at the front", ends, juce::Justification::centredLeft, Skin::muted);
        say ("More at the rear", ends, juce::Justification::centredRight, Skin::muted);
        say (v == 0 ? juce::String ("Even") : juce::String (std::abs (v)) + " %", ends, juce::Justification::centred, Skin::ivory);
        const auto title = level.getBounds().withX (0).withWidth (getWidth()).translated (0, -26).withHeight (24);
        say (juce::String (Speakers::names[chosen]) + (chosen == Speakers::centre || chosen == Speakers::lfe ? " speaker" : " speakers"), title, juce::Justification::centredLeft, Skin::ivory, Skin::bold);
        say ("Click one to choose", title, juce::Justification::centredRight, Skin::muted);
        for (const auto& [s, name, what] : std::initializer_list<std::tuple<const juce::Slider*, const char*, const char*>> { { &level, "Level", "level" }, { &delay, "Delay", "delay" }, { &width, "Width", "width" } })
        {
            if (! s->isVisible()) continue;
            const auto line = s->getBounds().withX (0).withWidth (getWidth());
            say (name, line, juce::Justification::centredLeft, Skin::muted);
            say (text (P::rowId (chosen, what)), line, juce::Justification::centredRight, Skin::ivory);
        }
    }

private:
    using P = ReverbProcessor;
    using Link = juce::AudioProcessorValueTreeState::SliderAttachment;

    void bind()
    {
        const auto tie = [this] (size_t slot, const juce::String& id, juce::Slider& s)
        {
            links[slot].reset();
            links[slot] = std::make_unique<Link> (processor.tree, id, s);
            s.getProperties().set ("parameter", id);
        };
        tie (1, juce::String ("tilt_") + P::tilts[knob].id, lean);
        tie (2, P::rowId (chosen, "level"), level);
        tie (3, P::rowId (chosen, "delay"), delay);
        width.setVisible (chosen != Speakers::centre && chosen != Speakers::lfe);
        if (width.isVisible()) tie (4, P::rowId (chosen, "width"), width);
        else links[4].reset();
        for (size_t i = 0; i < knobs.size(); ++i) knobs[i].setToggleState (i == knob, juce::dontSendNotification);
        repaint();
    }

    ReverbProcessor& processor;
    juce::Slider share, lean, level, delay, width;
    std::array<Tool, 10> knobs { Tool (""), Tool (""), Tool (""), Tool (""), Tool (""), Tool (""), Tool (""), Tool (""), Tool (""), Tool ("") };
    std::array<std::unique_ptr<Link>, 5> links;
    size_t knob = 0;
    Speakers::Row chosen = Speakers::rear;
};
