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
    heard.restart();
    again = true;
}

void MeterProcessor::pause (bool on) { dynamics.loud.paused = on; }

void MeterProcessor::begin (double rate, int)
{
    dynamics.loud.weigh (speakers().weights);
    dynamics.prepare (rate);
    heard.prepare (rate, speakers().weights);
    hiss.prepare (rate);
    hissed = 0;
    hissStep = 1 / (0.05 * rate);
    refer();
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
    for (int at = 0; at < b.count;)
    {
        const int n = juce::jmin (b.count - at, dynamics.left());
        const double* part[Speakers::most] {};
        for (int c = 0; c < juce::jmin (b.channels, (int) Speakers::most); ++c) part[c] = b.audio[c] + at;
        dynamics.process (part, b.channels, n);
        course.add (dynamics, part, b.channels, n);
        at += n;
    }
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
        if (hissed <= 0) again = true;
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

void MeterProcessor::close()
{
    dynamics.close();
    course.close (dynamics);
    digest();
}

Piece MeterProcessor::piece (const juce::String& name)
{
    const auto& l = dynamics.loud;
    Piece p { name, {}, speakers().labels, speed };
    p.trip = course.read();
    p.seconds = p.trip.seconds;
    p.whole = l.whole;
    p.range = l.range;
    p.low = l.rangeLow;
    p.high = l.rangeHigh;
    p.recent = l.topRecent;
    p.momentary = l.topMomentary;
    p.peak = highestPeak();
    p.dynamics = dynamics.overall();
    p.picture = picture();
    if (isNonRealtime()) p.tally = l.tally();
    for (int i = 0; i < openwork::Dynamics::levels; ++i) p.often[(size_t) i] = dynamics.countAt (i);
    if (speakers().surround()) p.loudest = speakers().labels[dynamics.loudest];
    return p;
}

juce::AudioProcessorEditor* MeterProcessor::createEditor() { return new MeterEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MeterProcessor(); }
