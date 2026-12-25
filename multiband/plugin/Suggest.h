#pragma once
#include "Advise.h"
#include "Adviser.h"
#include "Processor.h"

class Suggest : public Adviser
{
public:
    using P = MultibandProcessor;
    Suggest (P& p, Skin& skin) : Adviser (p, skin, p.caught, &p.aside, { "Listens to every band and proposes thresholds, so that all of them work equally often", "Only loud moments", "Most of the time", "Set thresholds", "Click a band to leave it alone. Nothing changes until you press the button." }), processor (p) {}
    ~Suggest() override { stop(); }
    bool ready() const override { return advice.ready && ! mine().empty(); }
    const openwork::multiband::Advice& result() const { return advice; }
    double threshold (int band) const { return std::round (advice.at (band, way()) * 10) / 10; }
    void lock (int band) { locked[(size_t) band] = ! locked[(size_t) band]; repaint(); }
    bool isLocked (int band) const { return locked[(size_t) band]; }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto all = mine();
        if (! ready() || ! canvas().contains (e.position)) return;
        lock (all[(size_t) juce::jlimit (0, (int) all.size() - 1, (int) (e.position.y / canvas().getHeight() * (float) all.size()))]);
    }

private:
    std::vector<int> mine() const
    {
        std::vector<int> all;
        for (int i = 0; i < P::bands; ++i) if (processor.is (i, P::used)) all.push_back (i);
        std::sort (all.begin(), all.end(), [this] (int a, int b) { return processor.value (a, P::low) < processor.value (b, P::low); });
        return all;
    }
    Work work() override
    {
        return [this, s = processor.settings()] (const std::vector<float>& a, const std::vector<float>& b, double rate, const std::atomic<int>& turn, int number) -> Publish
        {
            auto found = std::make_shared<openwork::multiband::Advice> (openwork::multiband::advise (a, b, rate, s, turn, number));
            return [this, found] { advice = *found; };
        };
    }
    void forget() override { advice = {}; }
    bool takes (int band) const { return advice.heard[(size_t) band] && ! locked[(size_t) band]; }
    void write() override { for (int i : mine()) if (takes (i)) processor.put (i, P::threshold, (float) threshold (i)); }
    juce::String trouble() const override { return mine().empty() ? "Add a band first" : ""; }
    juce::String depends() const override
    {
        juce::String s;
        for (int i = 0; i < P::bands; ++i)
            for (auto f : { P::used, P::low, P::high, P::lowSlope, P::highSlope, P::external, P::ranged, P::sideLow, P::sideHigh, P::place, P::link }) s << processor.value (i, f) << "/";
        return s;
    }
    juce::String name (int i) const { return processor.parameter (i, P::low).getCurrentValueAsText() + " to " + processor.parameter (i, P::high).getCurrentValueAsText(); }
    std::vector<Row> rows() const override
    {
        std::vector<Row> all;
        for (int i : mine()) all.push_back ({ name (i), locked[(size_t) i] ? "left alone" : ! advice.heard[(size_t) i] ? "too quiet" : number (threshold (i)), takes (i) ? "dB" : "" });
        return all;
    }
    void picture (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        const auto all = mine();
        const float tall = a.getHeight() / (float) all.size();
        for (int i : all)
        {
            auto r = a.removeFromTop (tall).reduced (18, 6);
            const auto tint = Skin::glass (i).withMultipliedAlpha (takes (i) ? 1.0f : 0.4f);
            auto label = r.removeFromLeft (148);
            text (g, name (i), label.removeFromTop (label.getHeight() / 2 + 6), juce::Justification::bottomLeft, tint, 13, Skin::bold);
            if (! takes (i)) text (g, locked[(size_t) i] ? "Left alone" : "Too quiet", label.removeFromTop (20), juce::Justification::left, Skin::muted, 12);
            const float base = r.getBottom() - 16, top = r.getY() + 4;
            const auto x = [&] (double db) { return r.getX() + (float) ((db + 72) / 72) * r.getWidth(); };
            for (int db = -60; db <= -12; db += 12)
            {
                g.setColour (Skin::rim.withAlpha (0.55f));
                g.fillRect (x (db), top, 1.0f, base - top);
                text (g, juce::String (db), { x (db) - 20, base + 1, 40, 14 }, juce::Justification::centred, Skin::muted, 11);
            }
            const auto v = advice.counts[(size_t) i].smooth (1);
            const double most = juce::jmax (1e-9, *std::max_element (v.begin(), v.end()));
            juce::Path line;
            line.startNewSubPath (x (-72), base);
            for (int k = openwork::Counts::index (-72); k < openwork::Counts::bins; ++k) line.lineTo (x (openwork::Counts::level (k)), base - (float) (v[(size_t) k] / most) * (base - top) * 0.92f);
            auto body = line;
            body.lineTo (r.getRight(), base);
            body.closeSubPath();
            const float at = x (threshold (i));
            for (const bool worked : { false, true })
            {
                const juce::Graphics::ScopedSaveState keep (g);
                g.reduceClipRegion ((worked ? r.withLeft (at) : r.withRight (at)).toNearestInt());
                g.setColour (tint.withMultipliedAlpha (worked && takes (i) ? 0.55f : 0.16f));
                g.fillPath (body);
            }
            g.setColour (tint);
            g.strokePath (line, juce::PathStrokeType (1.6f));
            if (! takes (i)) continue;
            g.setColour (Skin::ivory);
            g.fillRect (at - 1, top, 2.0f, base - top);
            const bool late = at > r.getRight() - 80;
            text (g, number (threshold (i)) + " dB", { late ? at - 86 : at + 6, top, 80, 16 }, late ? juce::Justification::right : juce::Justification::left, Skin::ivory);
        }
    }

    P& processor;
    openwork::multiband::Advice advice;
    std::array<bool, P::bands> locked {};
};
