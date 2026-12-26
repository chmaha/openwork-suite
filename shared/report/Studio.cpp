#include "Studio.h"

void Studio::restartMeters()
{
    Base::restartMeters();
    dynamics.restart();
    afresh = true;
}

void Studio::ready (double rate)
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
    if (! worker.isThreadRunning()) worker.startThread (juce::Thread::Priority::low);
}

void Studio::study (const Block& b)
{
    if (isNonRealtime()) digest();
    for (int at = 0; at < b.count;)
    {
        const int n = juce::jmin (b.count - at, dynamics.left());
        const double* parts[Speakers::most] {};
        for (int c = 0; c < juce::jmin (b.channels, (int) Speakers::most); ++c) parts[c] = b.audio[c] + at;
        dynamics.process (parts, b.channels, n);
        course.add (dynamics, parts, b.channels, n);
        if (dynamics.rounded()) beat();
        at += n;
    }
}

void Studio::digest()
{
    const std::lock_guard lock (desk);
    if (part[0].empty()) return;
    const int end = afterWide.written();
    int count = (end - seen) & 0x3fffffff;
    if (std::exchange (watched, watching()) != watching()) afresh = true;
    if (afresh.exchange (false)) { balance.reset(); count = 0; }
    count = juce::jmin (count, Tap::size - 8192);
    for (int i = 0; i < count; ++i)
    {
        part[0][(size_t) i] = after.at (end - count + i);
        part[1][(size_t) i] = afterWide.at (end - count + i);
    }
    seen = end;
    balance.lately (latest);
    balance.add (part[0].data(), part[1].data(), count, ! dynamics.loud.paused);
    number = balance.picture().number;
}

openwork::meter::Picture Studio::picture()
{
    const std::lock_guard lock (desk);
    return balance.picture();
}

void Studio::close()
{
    dynamics.close();
    course.close (dynamics);
    digest();
}

Piece Studio::piece (const juce::String& name)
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
