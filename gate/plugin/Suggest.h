#pragma once
#include "Advise.h"
#include "Adviser.h"
#include "Processor.h"

class Suggest : public Adviser
{
public:
    Suggest (GateProcessor& p, Skin& skin) : Adviser (p, skin, p.caught, nullptr, { "Listens to your sound and proposes a threshold between background and wanted sound", "Keeps more", "Cuts more", "Set threshold", "Nothing changes until you press the button. One undo takes it back." }), processor (p) {}
    ~Suggest() override { stop(); }
    bool ready() const override { return advice.ready && advice.apart; }
    const openwork::gate::Advice& result() const { return advice; }
    double threshold() const { return std::round (advice.at (way()) * 10) / 10; }

private:
    Work work() override
    {
        return [this, s = processor.settings()] (const std::vector<float>& a, const std::vector<float>&, double rate, const std::atomic<int>& turn, int mine) -> Publish
        {
            auto found = std::make_shared<openwork::gate::Advice> (openwork::gate::advise (a, rate, s, turn, mine));
            return [this, found] { advice = *found; };
        };
    }
    void forget() override { advice = {}; }
    void write() override { processor.put (processor.threshold(), (float) threshold()); }
    juce::String trouble() const override { return advice.ready ? "The quiet and the wanted sound overlap too much to suggest a threshold" : ""; }
    juce::String depends() const override
    {
        juce::String s;
        for (const char* id : { "style", "target", "external", "side", "side2", "hears1", "hears2", "lowcut", "highcut" }) s << processor.value (id) << "/";
        return s;
    }
    std::vector<Row> rows() const override
    {
        const auto whole = [] (double v) { return juce::String (juce::roundToInt (v * 100)); };
        const double t = threshold();
        return { { "Threshold", number (t), "dB" }, { "Now", number (processor.value (processor.threshold())), "dB" }, { "Quiet part below it", whole (advice.closed (t)), "%" }, { "Wanted part above it", whole (advice.kept (t)), "%" }, { "Distance between them", number (advice.wanted - advice.quiet, 0), "dB" } };
    }
    void picture (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        const float base = a.getBottom() - 34, top = a.getY() + 74;
        const double lowest = juce::jmin (-70.0, advice.quiet - 10);
        const auto x = [&] (double db) { return a.getX() + (float) ((db - lowest) / -lowest) * a.getWidth(); };
        for (int db = -80; db < 0; db += 10)
        {
            if (db <= lowest) continue;
            g.setColour (Skin::rim.withAlpha (0.55f));
            g.fillRect (x (db), a.getY(), 1.0f, base - a.getY());
            text (g, juce::String (db) + " dB", { x (db) + 5, base + 6, 60, 18 }, juce::Justification::left, Skin::muted, 12);
        }
        const auto v = advice.counts.smooth (1.2);
        const double most = juce::jmax (1e-9, *std::max_element (v.begin(), v.end()));
        juce::Path line;
        bool begun = false;
        for (int i = 0; i < openwork::Counts::bins; ++i)
        {
            const double db = openwork::Counts::level (i);
            if (db < lowest) continue;
            const juce::Point<float> at (x (db), base - (float) (v[(size_t) i] / most) * (base - top));
            begun ? line.lineTo (at) : line.startNewSubPath (at);
            begun = true;
        }
        auto body = line;
        body.lineTo (a.getRight(), base);
        body.lineTo (x (lowest), base);
        body.closeSubPath();
        const float at = x (threshold());
        for (const bool wanted : { false, true })
        {
            const juce::Graphics::ScopedSaveState keep (g);
            g.reduceClipRegion ((wanted ? a.withLeft (at) : a.withRight (at)).toNearestInt());
            g.setColour (Skin::glass (wanted ? 3 : 2).withAlpha (0.28f));
            g.fillPath (body);
        }
        g.setColour (Skin::ivory);
        g.strokePath (line, juce::PathStrokeType (2, juce::PathStrokeType::curved));
        g.setColour (Skin::glass (0).withAlpha (0.1f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x (advice.low), a.getY() + 38, x (advice.high), base));
        g.setColour (Skin::glass (0));
        g.fillRect (at - 1.2f, a.getY() + 38, 2.4f, base - a.getY() - 38);
        text (g, "Threshold " + number (threshold()) + " dB", { at - 90, a.getY() + 14, 180, 20 }, juce::Justification::centred, Skin::glass (0), 14, Skin::bold);
        const auto name = [&] (const char* t, double db, juce::Colour c) { text (g, t, juce::Rectangle<float> (170, 18).withCentre ({ juce::jlimit (a.getX() + 88, a.getRight() - 88, x (db)), top - 14 }), juce::Justification::centred, c); };
        name ("Pauses and background", advice.quiet, Skin::glass (2));
        name ("Wanted sound", advice.wanted, Skin::glass (3));
    }

    GateProcessor& processor;
    openwork::gate::Advice advice;
};
