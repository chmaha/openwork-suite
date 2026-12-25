#pragma once
#include "Advise.h"
#include "Adviser.h"
#include "Processor.h"

class Suggest : public Adviser
{
public:
    Suggest (DeEsserProcessor& p, Skin& skin) : Adviser (p, skin, p.caught, nullptr, { "Finds the S sounds in your recording and proposes a threshold and a band", "Only the loudest", "Every S", "Set threshold and band", "Nothing changes until you press the button. One undo takes it back." }), processor (p) {}
    ~Suggest() override { stop(); }
    bool ready() const override { return advice.ready && advice.enough(); }
    const openwork::deesser::Advice& result() const { return advice; }
    double threshold() const { return std::round (advice.at (way()) * 10) / 10; }

private:
    Work work() override
    {
        return [this, s = processor.settings()] (const std::vector<float>& a, const std::vector<float>&, double rate, const std::atomic<int>& turn, int mine) -> Publish
        {
            auto found = std::make_shared<openwork::deesser::Advice> (openwork::deesser::advise (a, rate, s, turn, mine));
            return [this, found] { advice = *found; };
        };
    }
    void forget() override { advice = {}; }
    void write() override
    {
        processor.put ("threshold", (float) threshold());
        processor.put ("low", (float) advice.low);
        processor.put ("high", (float) advice.high);
    }
    juce::String trouble() const override { return ! advice.ready ? "" : advice.hits.empty() ? "No S sounds found in this part" : "Only " + juce::String ((int) advice.hits.size()) + " S sounds found. Play a longer part"; }
    juce::String depends() const override
    {
        juce::String s;
        for (const char* id : { "external", "side", "link", "only" }) s << processor.value (id) << "/";
        return s;
    }
    std::vector<Row> rows() const override
    {
        const auto kilo = [] (double hz) { return number (hz / 1000); };
        return { { "S sounds found", juce::String ((int) advice.hits.size()), {} }, { "Threshold", number (threshold()), "dB" }, { "Band from", kilo (advice.low), "kHz" }, { "Band to", kilo (advice.high), "kHz" }, { "S sounds reached", juce::String (advice.reached (threshold())), "of " + juce::String ((int) advice.sorted.size()) } };
    }
    void picture (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        using Advice = openwork::deesser::Advice;
        const auto lower = a.removeFromBottom (a.getHeight() * 0.32f);
        const float base = a.getBottom() - 24, top = a.getY() + 44;
        const auto x = [&] (double hz) { return a.getX() + (float) (std::log (hz / 100) / std::log (200.0)) * a.getWidth(); };
        for (int hz : { 200, 500, 1000, 2000, 5000, 10000 })
        {
            g.setColour (Skin::rim.withAlpha (0.55f));
            g.fillRect (x (hz), a.getY(), 1.0f, base - a.getY());
            text (g, hz < 1000 ? juce::String (hz) : juce::String (hz / 1000) + "k", { x (hz) + 5, base + 4, 50, 18 }, juce::Justification::left, Skin::muted, 12);
        }
        g.setColour (Skin::glass (6).withAlpha (0.1f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x (advice.low), a.getY(), x (advice.high), base));
        const auto draw = [&] (const std::array<double, Advice::points>& v, juce::Colour c, float wide)
        {
            juce::Path line;
            for (int i = 0; i < Advice::points; ++i)
            {
                const juce::Point<float> at (x (Advice::hertz (i)), base - (float) (v[(size_t) i] / 45 + 1 < 0 ? 0 : v[(size_t) i] / 45 + 1) * (base - top));
                i == 0 ? line.startNewSubPath (at) : line.lineTo (at);
            }
            auto body = line;
            body.lineTo (a.getRight(), base);
            body.lineTo (a.getX(), base);
            body.closeSubPath();
            g.setColour (c.withAlpha (0.17f));
            g.fillPath (body);
            g.setColour (c);
            g.strokePath (line, juce::PathStrokeType (wide, juce::PathStrokeType::curved));
        };
        draw (advice.rest, Skin::glass (4), 1.5f);
        draw (advice.ess, Skin::glass (2), 2);
        g.setColour (Skin::glass (6));
        for (double hz : { advice.low, advice.high }) g.fillRect (x (hz) - 1, a.getY(), 2.0f, base - a.getY());
        text (g, "Band", { x (advice.low), a.getY() + 6, x (advice.high) - x (advice.low), 18 }, juce::Justification::centred, Skin::glass (6));
        text (g, "S sounds", { x (advice.low) - 108, a.getY() + 26, 100, 18 }, juce::Justification::right, Skin::glass (2));
        text (g, "The voice without S", { x (150), a.getY() + 26, 180, 18 }, juce::Justification::left, Skin::glass (4));

        const auto dots = lower.withTrimmedLeft (86).reduced (12, 16);
        const double high = advice.sorted.front() + 2, low = juce::jmin (high - 12, advice.sorted.back() - 3);
        const auto y = [&] (double db) { return juce::jmap ((float) juce::jlimit (low, high, db), (float) low, (float) high, dots.getBottom(), dots.getY()); };
        const size_t n = advice.hits.size();
        for (size_t i = 0; i < n; ++i)
        {
            const float size = n > 80 ? 6.0f : 10.0f;
            g.setColour (advice.hits[i].level > threshold() ? Skin::glass (2) : Skin::faint);
            g.fillEllipse (juce::Rectangle<float> (size, size).withCentre ({ dots.getX() + dots.getWidth() * ((float) i + 0.5f) / (float) n, y (advice.hits[i].level) }));
        }
        g.setColour (Skin::glass (0));
        g.fillRect (dots.getX(), y (threshold()) - 1, dots.getWidth(), 2.0f);
        text (g, "Threshold", { lower.getX() + 12, y (threshold()) - 9, 80, 18 }, juce::Justification::left, Skin::glass (0));
    }

    DeEsserProcessor& processor;
    openwork::deesser::Advice advice;
};
