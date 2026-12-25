#pragma once
#include "Frame.h"
#include "Processor.h"

class Where : public Stage, public juce::SettableTooltipClient
{
public:
    explicit Where (CompressorProcessor&);
    ~Where() override { leave(); }
    float deepest() const { return most; }
    float fromHighs() const { return highs; }

private:
    using P = CompressorProcessor;
    void advance (double passed) override;
    void draw (juce::Graphics&, juce::Rectangle<float>, float scale) override;
    static constexpr float lowest = -84;
    float toX (double hz) const { return (float) (std::log (hz / 20) / std::log (1000.0) * getWidth()); }
    float toY (double db) const { return (float) juce::jmap (db, (double) lowest, 0.0, (double) getHeight() - 22, 26.0); }
    float deep (float reduction) const { return juce::jlimit (0.0f, (float) getHeight() * 0.45f, reduction * (float) getHeight() / 48); }
    P& processor;
    std::array<float, P::points> level {}, taken {};
    std::atomic<float> most { 0 }, highs { 0 };
};
