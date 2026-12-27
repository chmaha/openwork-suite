#include "Replay.h"
#include "Base.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

namespace
{
struct Head : juce::AudioPlayHead
{
    Replay::Clock from;
    double seconds = 0;
    long long samples = 0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setBpm (from.tempo);
        p.setIsPlaying (from.plays);
        if (from.running) p.setPpqPosition (from.beat + seconds * from.tempo / 60);
        if (from.placed) p.setTimeInSamples (from.place + samples);
        return p;
    }
};
}

Replay::~Replay() { halt(); }

void Replay::halt()
{
    quit = true;
    pool.reset();
    quit = false;
}

double Replay::luck (int tries, int right)
{
    double ways = 1, sum = 0;
    for (int k = 0; k <= tries; ++k)
    {
        if (k >= right) sum += ways;
        ways = ways * (tries - k) / (k + 1);
    }
    return sum / std::pow (2.0, tries);
}

// Window

void Replay::leave()
{
    covers = false;
    wanted = -1;
    halt();
    done = false;
    now = idle;
    for (auto& c : copies) c.reset();
}

void Replay::record (bool sides, double seconds)
{
    leave();
    if (hosted <= 0) return fail ("Start playback in your host first");
    juce::MemoryBlock state;
    base.getStateInformation (state);
    for (int v = 0; v < 2; ++v)
    {
        auto& copy = copies[(size_t) v];
        copy.reset (createPluginFilter());
        auto& b = dynamic_cast<Base&> (*copy);
        copy->setBusesLayout (base.getBusesLayout());
        copy->setStateInformation (state.getData(), (int) state.getSize());
        if (sides) state::apply (b.tree, base.sideState (v));
        b.put ("bypass", ! sides && v == 1 ? 1 : 0);
        b.bypassEvenly (false);
        if (b.soloed()) return fail (sides ? "A or B plays only a part of the sound. Turn that off first" : "Only a part of the sound is playing. Turn that off first");
    }
    std::vector<float> fresh;
    {
        const int frames = (int) std::round (seconds * hosted);
        fresh.assign ((size_t) frames * (size_t) (arriving + 2), 0);
        const juce::SpinLock::ScopedLockType guard (lock);
        in.swap (fresh);
        rate = hosted;
        length = frames;
        wide = arriving;
        tall = leaving;
        kept = 0;
        now = waiting;
    }
}

void Replay::advance()
{
    if (now == taken)
    {
        now = making;
        done = false;
        for (auto& c : copies) { c->setRateAndBufferSizeDetails (rate, 512); c->prepareToPlay (rate, 512); }
        pool = std::make_unique<juce::ThreadPool> (juce::ThreadPoolOptions{}.withThreadName ("Openwork blind test").withNumberOfThreads (1).withDesiredThreadPriority (juce::Thread::Priority::low));
        pool->addJob ([this] { make(); });
    }
    if (now == making && done.exchange (false))
    {
        for (auto& c : copies) c.reset();
        if (*reason.load() != 0) { now = failed; return; }
        {
            const juce::SpinLock::ScopedLockType guard (lock);
            both.swap (made);
            gains = found;
            open = {};
            spot = 0;
            wanted = -1;
            now = ready;
            covers = true;
        }
        for (auto& m : made) std::vector<float>().swap (m);
    }
}

void Replay::play (int which, bool fromStart)
{
    if (now != ready) return;
    if (fromStart || wanted < 0) ++starts;
    wanted = which;
}

void Replay::make()
{
    reason = "";
    const auto n = (size_t) length, high = (size_t) tall;
    const int passes = 1 + (int) std::ceil (12 * rate / length);
    std::array<float, 2> level {}, top {};
    constexpr int block = 512;
    for (size_t v = 0; v < 2; ++v)
    {
        auto& p = dynamic_cast<Base&> (*copies[v]);
        const int channels = juce::jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), beside = p.getBusCount (true) > 1 ? p.getChannelCountOfBus (true, 1) : 0;
        juce::AudioBuffer<float> buffer (channels, block);
        juce::MidiBuffer none;
        Head head;
        head.from = start;
        p.setPlayHead (&head);
        made[v].assign (n * high, 0);
        long long late = p.lateness();
        for (long long from = 0; from < (long long) passes * length + late; from += block)
        {
            if (quit) { p.setPlayHead (nullptr); return; }
            buffer.clear();
            head.samples = from % length;
            head.seconds = (double) head.samples / rate;
            for (int i = 0; i < block; ++i)
            {
                const auto* frame = in.data() + (size_t) ((from + i) % length) * (size_t) (wide + 2);
                for (int c = 0; c < wide; ++c) buffer.setSample (c, i, frame[c]);
                for (int c = 0; c < beside; ++c) buffer.setSample (p.getMainBusNumInputChannels() + c, i, frame[wide + juce::jmin (c, 1)]);
            }
            p.processBlock (buffer, none);
            if (from == 0) late = p.lateness();
            for (int i = 0; i < block; ++i)
            {
                const long long at = from + i - late - (long long) (passes - 1) * length;
                if (at >= 0 && at < length)
                    for (int c = 0; c < tall; ++c) made[v][(size_t) at * high + (size_t) c] = buffer.getSample (c, i);
            }
        }
        p.setPlayHead (nullptr);
        openwork::Loudness meter;
        meter.weigh (p.speakers().weights);
        meter.prepare (rate);
        std::array<double, Speakers::most> one {};
        std::array<const double*, Speakers::most> ways {};
        for (size_t c = 0; c < ways.size(); ++c) ways[c] = &one[c];
        for (size_t i = 0; i < n; ++i)
        {
            for (size_t c = 0; c < high; ++c)
            {
                one[c] = made[v][i * high + c];
                top[v] = juce::jmax (top[v], (float) std::abs (one[c]));
            }
            meter.process (ways.data(), tall, 1);
        }
        level[v] = meter.whole;
    }
    float differs = 0;
    for (size_t i = 0; i < made[0].size(); ++i) differs = juce::jmax (differs, std::abs (made[0][i] - made[1][i]));
    if (level[0] < -69 || level[1] < -69) reason = "One of the two versions is silent, or nearly so";
    else if (differs < 1e-6f) reason = "Both versions are exactly the same, so there is nothing to compare";
    found = { juce::Decibels::decibelsToGain (level[1] - level[0]), 1 };
    const float down = juce::jmin (1.0f, 1 / juce::jmax (1e-6f, top[0] * found[0], top[1]));
    for (auto& g : found) g *= down;
    constexpr size_t bars = 280;
    peaks.assign (bars, 0);
    for (size_t i = 0; i < n; ++i)
        for (size_t c = 0; c < high; ++c) peaks[i * bars / n] = juce::jmax (peaks[i * bars / n], std::abs (made[1][i * high + c]));
    done = true;
}

// Playback

void Replay::prepare (double r, int coming, int going)
{
    if (now != idle && now != failed && (r != hosted || coming != arriving || going != leaving))
    {
        covers = false;
        halt();
        fail ("Your host changed the sound settings. Please start again");
    }
    hosted = r;
    arriving = coming;
    leaving = going;
    cover = covers ? 1 : 0;
}

void Replay::hear (const double* const* audio, const double* const* side, int channels, int count, const Clock& clock)
{
    heard.store ((heard.load (std::memory_order_relaxed) + 1) & 0xffffff, std::memory_order_relaxed);
    if (now != waiting && now != taking) return;
    const juce::SpinLock::ScopedTryLockType guard (lock);
    if (! guard.isLocked() || in.empty()) return;
    int at = kept.load (std::memory_order_relaxed);
    for (int i = 0; i < count && at < length; ++i)
    {
        if (now == waiting)
        {
            bool sounds = false;
            for (int c = 0; c < juce::jmin (channels, wide); ++c) sounds = sounds || std::abs (audio[c][i]) > 1e-3;
            if (! sounds) continue;
            start = clock;
            start.place += i;
            start.beat += i / rate * clock.tempo / 60;
            now = taking;
        }
        auto* frame = in.data() + (size_t) at * (size_t) (wide + 2);
        for (int c = 0; c < wide; ++c) frame[c] = c < channels ? (float) audio[c][i] : 0;
        for (int c = 0; c < 2; ++c) frame[wide + c] = (float) side[c][i];
        ++at;
    }
    kept = at;
    if (at >= length) now = taken;
}

template <typename Sample>
void Replay::speak (Sample* const* audio, int channels, int count)
{
    const bool wants = covers.load (std::memory_order_relaxed);
    if (! wants && cover <= 0) return;
    const juce::SpinLock::ScopedTryLockType guard (lock);
    if (! guard.isLocked() || both[0].empty()) return;
    const double step = 1 / (0.008 * rate), edge = 0.005 * rate;
    int at = spot.load (std::memory_order_relaxed);
    if (starts != started) { started = starts; restarting = true; }
    const int which = wanted.load (std::memory_order_relaxed);
    for (int i = 0; i < count; ++i)
    {
        cover = juce::jlimit (0.0, 1.0, cover + (wants ? step : -step));
        if (restarting && open[0] <= 0 && open[1] <= 0) { at = 0; restarting = false; }
        for (size_t v = 0; v < 2; ++v) open[v] = juce::jlimit (0.0, 1.0, open[v] + (! restarting && which == (int) v ? step : -step));
        const bool sounds = open[0] > 0 || open[1] > 0;
        const double ends = juce::jmin (1.0, at / edge, (length - 1 - at) / edge);
        for (int c = 0; c < channels; ++c)
        {
            double x = 0;
            if (sounds && c < tall)
                for (size_t v = 0; v < 2; ++v) x += open[v] * gains[v] * both[v][(size_t) at * (size_t) tall + (size_t) c];
            audio[c][i] = (Sample) (audio[c][i] * (1 - cover) + cover * ends * x);
        }
        if (sounds && ++at >= length) at = 0;
    }
    spot = at;
}

template void Replay::speak<float> (float* const*, int, int);
template void Replay::speak<double> (double* const*, int, int);
