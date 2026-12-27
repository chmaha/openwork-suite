#pragma once
#include "Acoustics.h"
#include "Advise.h"
#include "Adviser.h"
#include "Processor.h"

class Suggest : public Adviser
{
public:
    Suggest (ReverbProcessor& p, Skin& skin) : Adviser (p, skin, p.caught, nullptr, { "Listens to your sound and proposes a decay, a predelay and a mix that suit it", "Close", "Far away", "Set the reverb", "The curve stays yours: every point can be moved afterwards. One undo takes it back." }), music (p, skin), processor (p) { addAndMakeVisible (music); music.follow(); }
    ~Suggest() override { stop(); }
    bool ready() const override { return advice.ready; }
    const openwork::reverb::Advice& result() const { return advice; }
    openwork::reverb::Settings settings() const { return advice.settings (processor.settings(), way(), processor.keepsMix(), MusicChoice::chosen (processor)); }
    void resized() override { Adviser::resized(); music.setBounds (more().withTrimmedLeft (52).withTrimmedTop (4).withHeight (30)); }
    void paint (juce::Graphics& g) override
    {
        Adviser::paint (g);
        text (g, "Music", more().withTrimmedTop (4).withHeight (30).toFloat(), juce::Justification::centredLeft, Skin::muted);
    }
    MusicChoice music;

private:
    Work work() override
    {
        return [this] (const std::vector<float>& a, const std::vector<float>&, double rate, const std::atomic<int>& turn, int mine) -> Publish
        {
            auto found = std::make_shared<openwork::reverb::Advice> (openwork::reverb::advise (a, rate, turn, mine));
            return [this, found] { advice = *found; };
        };
    }
    void forget() override { advice = {}; }
    void write() override { processor.suggest (settings(), processor.keepsMix()); }
    juce::String depends() const override { return {}; }
    int extra() const override { return 42; }
    std::vector<Row> rows() const override
    {
        const auto s = settings();
        return { { "Notes per second", number (advice.pace), "" }, { "Reverb already there", advice.heard ? number (advice.rings) : juce::String ("not heard"), advice.heard ? "s" : "" }, { "Decay", number (s.decay), "s" }, { "Predelay", number (s.predelay, 0), "ms" }, { processor.keepsMix() ? "Mix, stays as it is" : "Mix", number (100 * s.mix, 0), "%" } };
    }
    void picture (juce::Graphics& g, juce::Rectangle<float> a) override
    {
        const auto s = settings();
        openwork::reverb::Shape made;
        made.set (s, processor.getSampleRate() > 0 ? processor.getSampleRate() : 48000);
        const float base = a.getBottom() - 34, top = a.getY() + 50;
        const auto x = [&] (double hz) { return a.getX() + (float) (std::log (hz / 40) / std::log (400.0)) * a.getWidth(); };
        const auto hertz = [&] (float at) { return 40 * std::pow (400.0, (at - a.getX()) / a.getWidth()); };
        const auto before = [&] (double hz)
        {
            const double at = juce::jlimit (0.0, (double) advice.old.size() - 1.001, std::log2 (hz / 125));
            const auto i = (size_t) at;
            return advice.old[i] + (advice.old[i + 1] - advice.old[i]) * (at - (double) i);
        };
        double most = advice.heard ? *std::max_element (advice.old.begin(), advice.old.end()) : 0;
        for (double hz = 40; hz < 16000; hz *= 1.2) most = juce::jmax (most, made.seconds (hz));
        most = juce::jmax (1.0, most * 1.1);
        const auto y = [&] (double seconds) { return base - (float) (seconds / most) * (base - top); };
        for (const auto& [hz, name] : { std::pair { 100, "100" }, { 1000, "1k" }, { 10000, "10k" } })
        {
            g.setColour (Skin::rim.withAlpha (0.55f));
            g.fillRect (x (hz), a.getY(), 1.0f, base - a.getY());
            text (g, name, { x (hz) + 5, base + 6, 60, 18 }, juce::Justification::left, Skin::muted, 12);
        }
        const double each = most > 4 ? 2 : most > 1.6 ? 1 : 0.5;
        for (double t = each; t < most; t += each)
        {
            g.setColour (Skin::rim.withAlpha (0.55f));
            g.fillRect (a.getX(), y (t), a.getWidth(), 1.0f);
            text (g, juce::String (t, each < 1 ? 1 : 0) + " s", { a.getX() + 10, y (t) - 19, 58, 18 }, juce::Justification::left, Skin::muted, 12);
        }
        const auto curve = [&] (auto&& seconds, juce::Colour fill, juce::Colour line, float wide)
        {
            juce::Path p;
            for (float at = a.getX(); at <= a.getRight(); at += 3) at > a.getX() ? p.lineTo (at, y (seconds (hertz (at)))) : p.startNewSubPath (at, y (seconds (hertz (at))));
            auto body = p;
            body.lineTo (a.getRight(), base);
            body.lineTo (a.getX(), base);
            body.closeSubPath();
            g.setColour (fill);
            g.fillPath (body);
            g.setColour (line);
            g.strokePath (p, juce::PathStrokeType (wide, juce::PathStrokeType::curved));
        };
        curve ([&] (double hz) { return made.seconds (hz); }, Skin::glass (4).withAlpha (0.18f), Skin::ivory, 2.4f);
        if (advice.heard) curve (before, Skin::glass (6).withAlpha (0.25f), Skin::glass (6), 1.6f);
        for (const auto& b : s.times)
        {
            if (! b.on) continue;
            const auto gem = Skin::lozenge ({ x (b.frequency), y (made.seconds (b.frequency)) }, 9);
            g.setColour (Skin::glass (4));
            g.fillPath (gem);
            g.setColour (Skin::ivory);
            g.strokePath (gem, juce::PathStrokeType (1.6f));
        }
        text (g, "Suggested decay", { x (400), y (made.seconds (500)) - 26, 220, 20 }, juce::Justification::left, Skin::ivory, 13, Skin::bold);
        if (advice.heard) text (g, "Reverb already in the recording", { x (400), y (before (500)) - 24, 260, 20 }, juce::Justification::left, Skin::glass (6));
    }

    ReverbProcessor& processor;
    openwork::reverb::Advice advice;
};
