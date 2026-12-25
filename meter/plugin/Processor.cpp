#include "Editor.h"

static juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    Controls c;
    c.flag ("bypass", "Bypass");
    return std::move (c.all);
}

MeterProcessor::MeterProcessor() : Base ("Meter", layout(), { { "Default", {} } }, false) {}
MeterProcessor::~MeterProcessor() { worker.stopThread (4000); }

void MeterProcessor::restartMeters()
{
    Base::restartMeters();
    dynamics.restart();
    again = true;
}

void MeterProcessor::pause (bool on) { dynamics.loud.paused = on; }

void MeterProcessor::begin (double rate, int)
{
    dynamics.loud.weigh (speakers().weights);
    dynamics.prepare (rate);
    {
        const std::lock_guard lock (desk);
        balance.prepare (rate);
        seen = afterWide.written();
        for (auto& p : part) p.resize (Tap::size);
        number = balance.picture().number;
    }
    trace.story.restart();
    if (! worker.isThreadRunning()) worker.startThread (juce::Thread::Priority::low);
}

void MeterProcessor::work (const Block& b)
{
    if (isNonRealtime()) digest();
    dynamics.process (b.audio, b.channels, b.count);
    std::fill_n (b.extra, b.count, (double) dynamics.loud.recent.load (std::memory_order_relaxed));
}

void MeterProcessor::digest()
{
    const std::lock_guard lock (desk);
    if (part[0].empty()) return;
    const int end = afterWide.written();
    int count = (end - seen) & 0x3fffffff;
    if (std::exchange (watched, watching()) != watching()) again = true;
    if (again.exchange (false)) { balance.reset(); count = 0; }
    count = juce::jmin (count, Tap::size - 8192);
    for (int i = 0; i < count; ++i)
    {
        part[0][(size_t) i] = after.at (end - count + i);
        part[1][(size_t) i] = afterWide.at (end - count + i);
    }
    seen = end;
    balance.lately (latest);
    balance.add (part[0].data(), part[1].data(), count, ! paused());
    number = balance.picture().number;
}

openwork::meter::Picture MeterProcessor::picture()
{
    const std::lock_guard lock (desk);
    return balance.picture();
}

juce::AudioProcessorEditor* MeterProcessor::createEditor() { return new MeterEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MeterProcessor(); }
