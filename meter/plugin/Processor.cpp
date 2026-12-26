#include "Editor.h"

static juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    Controls c;
    c.flag ("bypass", "Bypass");
    return std::move (c.all);
}

MeterProcessor::MeterProcessor() : Studio ("Meter", layout(), { { "Default", {} } }, false) {}

void MeterProcessor::restartMeters()
{
    Studio::restartMeters();
    heard.restart();
}

void MeterProcessor::pause (bool on) { dynamics.loud.paused = on; }

void MeterProcessor::begin (double rate, int)
{
    heard.prepare (rate, speakers().weights);
    hiss.prepare (rate);
    hissed = 0;
    hissStep = 1 / (0.05 * rate);
    refer();
    trace.story.restart();
    ready (rate);
}

void MeterProcessor::work (const Block& b)
{
    study (b);
    if (listens.load (std::memory_order_relaxed) && ! hissing && hissed <= 0 && ! paused()) heard.process (b.audio, b.channels, b.count, seat.load (std::memory_order_relaxed));
    if (isNonRealtime()) hissing = false;
    if (hissing || hissed > 0)
    {
        if (! hissing || hissed <= 0) hissLeft = (int) (90 * speed);
        for (int i = 0; i < b.count; ++i)
        {
            if (hissing && --hissLeft <= 0) hissing = false;
            hissed = juce::jlimit (0.0, 1.0, hissed + (hissing ? hissStep : -hissStep));
            for (int c = 0; c < b.channels; ++c) b.audio[c][i] = b.audio[c][i] * (1 - hissed) + (c < 2 ? hissed * hiss.next ((size_t) c) : 0);
        }
        if (hissed <= 0) afresh = true;
    }
    std::fill_n (b.extra, b.count, (double) dynamics.loud.recent.load (std::memory_order_relaxed));
}

void MeterProcessor::refer()
{
    seat = (float) view ("seat", 0) / 10;
    listens = seat > 0 && view ("page", 0) == 2;
}

void MeterProcessor::sitAt (float decibels)
{
    show ("seat", juce::roundToInt (juce::jlimit (30.0f, 110.0f, decibels) * 10));
    refer();
    heard.restart();
}

juce::AudioProcessorEditor* MeterProcessor::createEditor() { return new MeterEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MeterProcessor(); }
