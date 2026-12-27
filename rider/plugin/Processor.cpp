#include "Editor.h"
#include "Numbers.h"
#include <juce_audio_formats/juce_audio_formats.h>

using namespace openwork::rider;

const char* RiderProcessor::targetId (int aim)
{
    static constexpr const char* ids[] { "wholegoal", "shortgoal", "momentgoal", "peakgoal" };
    return ids[juce::jlimit (0, (int) aims - 1, aim)];
}

const char* RiderProcessor::aimName (int aim)
{
    static constexpr const char* names[] { "Integrated", "Max short-term", "Max momentary", "True peak" };
    return names[juce::jlimit (0, (int) aims - 1, aim)];
}

static juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    Controls c;
    const auto level = [&c] (const char* id, const juce::String& name, float low, float high, float start, const juce::String& unit)
    {
        const juce::NormalisableRange<float> range (low, high);
        const auto text = [unit] (float v, int) { const auto two = fixed (v, 2); return (two.endsWithChar ('0') ? two.dropLastCharacters (1) : two) + " " + unit; };
        const auto number = [range] (const juce::String& t) { return typed (t.replaceCharacter (0x2212, '-'), {}, range); };
        c.all.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, range, start, juce::AudioParameterFloatAttributes().withStringFromValueFunction (text).withValueFromStringFunction (number)));
    };
    c.choice ("mode", "Mode", { "One volume", "Ride", "Live" });
    c.choice ("aim", "Aim For", { RiderProcessor::aimName (0), RiderProcessor::aimName (1), RiderProcessor::aimName (2), RiderProcessor::aimName (3) });
    const float starts[] { -23, -14, -11, -1 };
    for (int i = 0; i < aims; ++i) level (RiderProcessor::targetId (i), juce::String (RiderProcessor::aimName (i)) + " Target", i == truePeak ? -20.0f : -40.0f, 0, starts[i], RiderProcessor::unitOf (i));
    level ("ceiling", "Ceiling", -12, 0, -1, "dBTP");
    c.number ("ride", "Ride", { 0, 100 }, 40, 0, "%");
    c.number ("down", "Most Down", { 0, 15 }, 8, 1, "dB");
    c.number ("up", "Most Up", { 0, 15 }, 4, 1, "dB");
    c.number ("fall", "Down Speed", { 0.05f, 0.4f }, 0.2f, 2, "dB/s");
    c.number ("rise", "Up Speed", { 0.02f, 0.4f }, 0.08f, 2, "dB/s");
    c.number ("floor", "No Lift Below", { -60, -25 }, -45, 0, "LUFS");
    c.number ("hits", "Most for Single Peaks", { 0, 10 }, 2, 1, "dB");
    c.number ("time", "Time", Controls::curved (10, 290, 60), 60, 0, "s");
    c.number ("livedown", "Most Down, Live", { 0, 20 }, 10, 1, "dB");
    c.number ("liveup", "Most Up, Live", { 0, 20 }, 6, 1, "dB");
    c.number ("hold", "Hold Below", { -60, -25 }, -45, 0, "LUFS");
    c.flag ("bypass", "Bypass");
    return std::move (c.all);
}

static std::vector<Preset> factory()
{
    return { { "Default", {} },
             { "Streaming", { { "wholegoal", -14 } }, "Integrated" },
             { "Podcast", { { "wholegoal", -16 } }, "Integrated" },
             { "European broadcast", { { "wholegoal", -23 } }, "Integrated" },
             { "American broadcast", { { "wholegoal", -24 }, { "ceiling", -2 } }, "Integrated" },
             { "As loud as it goes", { { "aim", truePeak }, { "peakgoal", -1 } }, "True peak" },
             { "Gentle ride", { { "mode", 1 }, { "ride", 25 }, { "down", 4 }, { "up", 3 }, { "fall", 0.15f }, { "rise", 0.06f } }, "Ride" },
             { "Ride for the car", { { "mode", 1 }, { "wholegoal", -18 }, { "ride", 60 }, { "down", 12 }, { "up", 8 }, { "fall", 0.4f }, { "rise", 0.25f } }, "Ride" },
             { "Only the peaks in the way", { { "mode", 1 }, { "ride", 0 } }, "Ride" },
             { "Live speech", { { "mode", 2 }, { "wholegoal", -16 }, { "time", 30 }, { "rise", 0.2f }, { "fall", 0.35f } }, "Live" },
             { "Live music", { { "mode", 2 }, { "time", 120 }, { "liveup", 3 }, { "livedown", 6 } }, "Live" } };
}

RiderProcessor::RiderProcessor() : Base ("Rider", layout(), factory(), false), juce::Thread ("Openwork rider")
{
    tree.state.addListener (this);
    startThread (juce::Thread::Priority::low);
}

RiderProcessor::~RiderProcessor()
{
    tree.state.removeListener (this);
    signalThreadShouldExit();
    notify();
    stopThread (10000);
}

// Sound

void RiderProcessor::begin (double rate, int)
{
    recorder.prepare (rate, speakers().weights);
    ear.prepare (rate, speakers().weights);
    for (auto& p : finals) p.reset();
    ended();
    own = clocked = 0;
    calm = std::exp (-1 / (0.02 * rate));
    leveller.reset();
    gathered = from = to = 0;
    parts = since = 0;
    gather();
    plan();
    starts = true;
}

int RiderProcessor::update()
{
    if (isNonRealtime() && ! taking) { gather(); plan(); }
    const juce::SpinLock::ScopedTryLockType hold (gate);
    if (hold.isLocked() && way != fresh && spent == nullptr)
    {
        spent = std::move (way);
        way = fresh;
    }
    return 0;
}

double RiderProcessor::goal (long long place, bool placed) const
{
    double db = way->flat;
    if (mode() == live) db = from + (to - from) * juce::jlimit (0.0, 1.0, since / (0.1 * speed));
    else if (mode() == riding && placed && ! way->curve.empty()) db = at (way->curve, ((double) place / speed - way->from) * 10);
    return std::pow (10, db / 20);
}

Pace RiderProcessor::pace() const { return { value (targetId (integrated)), value ("time"), value ("livedown"), value ("liveup"), value ("fall"), value ("rise"), value ("hold") }; }

void RiderProcessor::work (const Block& b)
{
    ++blocks;
    const bool lives = mode() == live, placed = b.clock.placed;
    const long long place = placed ? b.clock.place : own;
    where = (double) place / speed;
    unplaced = ! placed;
    if (taking && b.clock.plays)
    {
        played = true;
        recorder.process (b.audio, b.channels, b.count, place, [this] (const Level& l)
        {
            const auto at = queue.write (1);
            if (at.blockSize1 > 0) levels[(size_t) at.startIndex1] = l;
        });
        own += b.count;
    }
    else
    {
        recorder.drop();
        ended();
    }
    if (isNonRealtime()) gather();
    if (again.exchange (false)) topIn = topOut = 0;
    ear.findPeaks (lives);
    if (lives || (b.clock.plays && placed))
    {
        const long long at = lives ? clocked : place;
        ear.process (b.audio, b.channels, b.count, at, [&] (const Level& l)
        {
            if (! lives)
            {
                const auto spot = passing.write (1);
                if (spot.blockSize1 > 0) passed[(size_t) spot.startIndex1] = l;
                return;
            }
            topIn = juce::jmax (topIn.load(), l.peak);
            gathered += l.power;
            if (++parts < openwork::rider::stride) return;
            from = to;
            to = leveller.step (gathered / openwork::rider::stride, pace());
            gathered = parts = 0;
            since = 0;
            const int k = trailed.load (std::memory_order_relaxed);
            auto& t = trail[(size_t) (k % history)];
            t[0] = loudIn.recent.load();
            t[1] = loudOut.recent.load();
            t[2] = (float) to;
            trailed.store (k + 1, std::memory_order_release);
        });
        clocked += b.count;
    }
    else ear.drop();

    constexpr int each = 32;
    const double steepest = 3000 / speed;
    const auto dips = [&] (int from, int n)
    {
        const auto& q = way->quick;
        if (q.empty() || mode() != riding || ! placed || ! b.clock.plays) return false;
        const auto slot = [&] (int i) { return (long long) std::floor (((double) (place + i) / speed - way->from) * Recorder::each); };
        for (auto k = juce::jmax (0LL, slot (from) - 1); k <= juce::jmin ((long long) q.size() - 1, slot (from + n) + 1); ++k) if (q[(size_t) k] > 0) return true;
        return false;
    };
    for (int from = 0; from < b.count; from += each)
    {
        const int n = juce::jmin (each, b.count - from);
        const double next = goal (place + (b.clock.plays ? from + n : 0), placed);
        since += n;
        const bool quick = dips (from, n);
        if (std::exchange (starts, false)) { last = current = next; spare = 0; }
        if (std::abs (next - last) > 0.002 * last) { spare += last - next; last = next; }
        for (int i = 0; i < n; ++i)
        {
            spare *= calm;
            current = last + (next - last) * (i + 1) / n + spare;
            double now = current;
            if (quick || taken > 0)
            {
                const double wished = quick ? dip (way->quick, ((double) (place + from + i) / speed - way->from) * Recorder::each) : 0;
                taken = juce::jlimit (taken - steepest, taken + steepest, wished);
                now *= std::pow (10, -taken / 20);
            }
            for (int c = 0; c < b.channels; ++c) b.audio[c][from + i] *= now;
        }
        last = next;
    }
    wanted = 20 * std::log10 (juce::jmax (1e-5, current));
}

float RiderProcessor::finish (const Block& b)
{
    if (mode() == live)
    {
        double top = 0;
        for (int c = 0; c < b.channels; ++c)
            for (int i = 0; i < b.count; ++i) top = juce::jmax (top, finals[(size_t) c].next (b.audio[c][i]));
        topOut = juce::jmax (topOut.load(), (float) top);
    }
    return Base::finish (b);
}

void RiderProcessor::restartMeters()
{
    Base::restartMeters();
    again = true;
}

Reading RiderProcessor::liveBefore() const { return { loudIn.whole, loudIn.topRecent, loudIn.topMomentary, juce::Decibels::gainToDecibels (topIn.load(), -100.0f) }; }
Reading RiderProcessor::liveAfter() const { return { loudOut.whole, loudOut.topRecent, loudOut.topMomentary, juce::Decibels::gainToDecibels (topOut.load(), -100.0f) }; }

// Beside the sound

void RiderProcessor::gather()
{
    const std::lock_guard lock (desk);
    const auto part = queue.read (queue.getNumReady());
    const auto take = [this] (int from, int count) 
    {
        for (int i = 0; i < count; ++i)
        {
            const auto& l = levels[(size_t) (from + i)];
            record.add (l);
            newest = juce::jmax (newest, l.slot);
        }
    };
    take (part.startIndex1, part.blockSize1);
    take (part.startIndex2, part.blockSize2);
    if (part.blockSize1 + part.blockSize2 > 0) stale = unsaved = true;
}

RiderProcessor::Wish RiderProcessor::wish() const { return { { (float) mode(), (float) aim(), (float) target(), value ("ceiling"), value ("ride"), value ("down"), value ("up"), value ("fall"), value ("rise"), value ("floor"), value ("hits") }, marks() }; }

// What the user changed by hand

bool RiderProcessor::Marks::operator== (const Marks& m) const
{
    return spared == m.spared && std::equal (edits.begin(), edits.end(), m.edits.begin(), m.edits.end(), [] (const Edit& a, const Edit& b) { return a.slot == b.slot && a.by == b.by; });
}

void RiderProcessor::mark (const Marks& m)
{
    juce::StringArray edits, spared;
    for (const auto& e : m.edits) edits.add (juce::String (e.slot) + ":" + juce::String (e.by, 2));
    for (int s : m.spared) spared.add (juce::String (s));
    tree.state.setProperty ("view_edits", edits.joinIntoString (";"), &undo);
    tree.state.setProperty ("view_spared", spared.joinIntoString (";"), &undo);
}

void RiderProcessor::valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier& id) { if (id == juce::Identifier ("view_edits") || id == juce::Identifier ("view_spared")) pull(); }

void RiderProcessor::pull()
{
    Marks m;
    for (const auto& t : juce::StringArray::fromTokens (tree.state.getProperty ("view_edits").toString(), ";", {}))
        if (t.containsChar (':') && m.edits.size() < 200) m.edits.push_back ({ t.getIntValue(), juce::jlimit (-24.0, 24.0, t.fromFirstOccurrenceOf (":", false, false).getDoubleValue()) });
    for (const auto& t : juce::StringArray::fromTokens (tree.state.getProperty ("view_spared").toString(), ";", {}))
        if (t.isNotEmpty() && m.spared.size() < 2000) m.spared.push_back (t.getIntValue());
    const std::lock_guard lock (desk);
    kept = std::move (m);
}

void RiderProcessor::startHere()
{
    const int to = (int) std::lround (where.load() * Recorder::each);
    Marks m;
    {
        const std::lock_guard lock (desk);
        const int by = to - record.first;
        record.first = to;
        m = kept;
        for (auto& e : m.edits) e.slot += by;
        for (auto& s : m.spared) s += by;
        left = never;
        stale = unsaved = true;
    }
    mark (m);
}

// Does the sound still fit what was heard?

void RiderProcessor::compare()
{
    const std::lock_guard lock (desk);
    const auto part = passing.read (passing.getNumReady());
    const auto take = [this] (int from, int count)
    {
        for (int i = 0; i < count; ++i)
        {
            const auto& l = passed[(size_t) (from + i)];
            const long long k = (long long) l.slot - record.first;
            if (taking || k < 0 || k >= record.size() || record.power[(size_t) k] < 0) { heardNow = heardThen = compared = apart = 0; differs = false; continue; }
            heardNow += l.power;
            heardThen += record.power[(size_t) k];
            if (++compared < 300) continue;
            const double off = std::abs (10 * std::log10 ((heardNow + 1e-6) / (heardThen + 1e-6)));
            apart = off > 1.5 ? juce::jmin (3, apart + 1) : 0;
            differs = apart >= 2;
            heardNow = heardThen = compared = 0;
        }
    };
    take (part.startIndex1, part.blockSize1);
    take (part.startIndex2, part.blockSize2);
}

void RiderProcessor::plan()
{
    const std::lock_guard alone (planning);
    const auto now = wish();
    Record heard;
    {
        const std::lock_guard lock (desk);
        if (! stale && now == planned) return;
        if (taking && now == planned && seen->seconds > 0 && std::abs (seen->heard - record.seconds()) < 0.5) return;
        heard = record;
        planned = now;
        stale = false;
    }
    auto next = std::make_shared<View>();
    const auto& k = now.knobs;
    next->fit = (int) k[0] == riding ? ride (heard, (Aim) (int) k[1], k[2], k[3], { k[4] / 100, k[5], k[6], k[7], k[8], k[9], k[10], now.marks.edits, now.marks.spared }) : fit (heard, (Aim) (int) k[1], k[2], k[3]);
    next->course = course (heard, juce::jmin (2000, heard.size()));
    next->from = (double) heard.first / Recorder::each;
    next->seconds = (double) heard.size() / Recorder::each;
    next->heard = heard.seconds();
    if (! taking)
    {
        auto route = std::make_shared<Route>();
        route->curve = next->fit.curve;
        route->quick = next->fit.quick;
        route->from = next->from;
        route->flat = next->fit.gain;
        const juce::SpinLock::ScopedLockType hold (gate);
        fresh = std::move (route);
        spent = nullptr;
    }
    {
        const std::lock_guard lock (desk);
        seen = std::move (next);
    }
    ++turn;
}

void RiderProcessor::conclude()
{
    taking = false;
    gather();
    {
        const std::lock_guard lock (desk);
        if (std::exchange (repeats, false) && newest != never && record.soundFrom (newest + 1) > 0.5) left = newest + 1;
        stale = true;
    }
    plan();
}

// The end of playback, or of a render that sends nothing afterwards

void RiderProcessor::ended() { if (played.exchange (false) && taking.exchange (false)) moved = true; }

void RiderProcessor::setNonRealtime (bool offline) noexcept
{
    if (isNonRealtime() && ! offline) ended();
    juce::AudioProcessor::setNonRealtime (offline);
}

// Sound from before that lies after the newly heard part

double RiderProcessor::older() const
{
    const std::lock_guard lock (desk);
    return left == never ? -1 : (double) left / Recorder::each;
}

void RiderProcessor::dropOlder()
{
    {
        const std::lock_guard lock (desk);
        if (left == never) return;
        record.end (left);
        left = never;
        stale = unsaved = true;
    }
    plan();
}

void RiderProcessor::settle() { gather(); plan(); }

void RiderProcessor::run()
{
    int last = 0;
    for (auto heard = juce::Time::getMillisecondCounter(); ! threadShouldExit();)
    {
        const auto time = juce::Time::getMillisecondCounter();
        if (const int now = blocks; std::exchange (last, now) != now) heard = time;
        if (time - heard > (isNonRealtime() ? 30000u : 4800u)) ended();
        juce::File next;
        {
            const std::lock_guard lock (desk);
            std::swap (next, file);
        }
        if (next != juce::File()) read (next);
        if (moved.exchange (false)) conclude();
        gather();
        compare();
        plan();
        juce::Thread::wait (40);
    }
}

void RiderProcessor::listen (bool on)
{
    if (! on) return conclude();
    {
        const std::lock_guard lock (desk);
        problem = {};
        if (name.isNotEmpty()) { record.clear(); name = {}; stale = unsaved = true; }
        if (record.empty()) own = 0;
        repeats = ! record.empty();
        newest = left = never;
    }
    played = false;
    taking = true;
}

void RiderProcessor::forget()
{
    taking = false;
    gather();
    {
        const std::lock_guard lock (desk);
        record.clear();
        left = never;
        name = problem = {};
        stale = unsaved = true;
        own = 0;
    }
    plan();
}

void RiderProcessor::open (const juce::File& f)
{
    taking = false;
    opening = true;
    {
        const std::lock_guard lock (desk);
        problem = {};
        file = f;
    }
    notify();
}

void RiderProcessor::read (const juce::File& f)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const std::unique_ptr<juce::AudioFormatReader> in (formats.createReaderFor (f));
    Record heard;
    juce::String wrong;
    if (in == nullptr) wrong = "Could not read this file";
    else if (in->numChannels > (unsigned) Speakers::most || in->sampleRate < 8000 || in->sampleRate > 400000) wrong = "This kind of file does not fit";
    else if ((double) in->lengthInSamples / in->sampleRate > (double) Record::longest / Recorder::each) wrong = "This file is too long";
    else
    {
        const int channels = (int) in->numChannels, sides = juce::jmax (2, channels), block = 8192;
        const auto set = in->getChannelLayout();
        const auto weights = channels > 2 && Speakers::supported (set) ? Speakers::of (set).weights : std::vector<double> ((size_t) sides, 1.0);
        const auto ear = std::make_unique<Recorder>();
        ear->prepare (in->sampleRate, weights);
        juce::AudioBuffer<float> part (channels, block);
        std::vector<std::vector<double>> all ((size_t) sides, std::vector<double> ((size_t) block));
        std::vector<const double*> p;
        for (auto& v : all) p.push_back (v.data());
        const auto whole = in->lengthInSamples, end = (juce::int64) std::ceil (std::ceil ((double) whole * Recorder::each / in->sampleRate) * in->sampleRate / Recorder::each);
        for (juce::int64 at = 0; at < end; at += block)
        {
            if (threadShouldExit()) return;
            part.clear();
            if (at < whole && ! in->read (&part, 0, (int) juce::jmin<juce::int64> (block, whole - at), at, true, true)) { wrong = "This file is damaged"; break; }
            for (int c = 0; c < sides; ++c)
                for (int i = 0; i < block; ++i) all[(size_t) c][(size_t) i] = part.getSample (juce::jmin (c, channels - 1), i);
            ear->process (p.data(), sides, (int) juce::jmin<juce::int64> (block, end - at), at, [&] (const Level& l) { heard.add (l); });
        }
        if (wrong.isEmpty() && heard.empty()) wrong = "This file is empty";
    }
    {
        const std::lock_guard lock (desk);
        problem = wrong;
        if (wrong.isEmpty())
        {
            record = std::move (heard);
            left = never;
            name = f.getFileName();
            stale = unsaved = true;
        }
    }
    plan();
    opening = false;
    ++turn;
}

// What was heard is kept with the project

void RiderProcessor::getStateInformation (juce::MemoryBlock& out)
{
    gather();
    std::vector<std::int16_t> packed;
    int first = 0;
    juce::String from;
    bool write = false;
    {
        const std::lock_guard lock (desk);
        if (std::exchange (unsaved, false))
        {
            write = true;
            packed = record.pack();
            first = record.first;
            from = name;
        }
    }
    if (write)
    {
        juce::MemoryOutputStream bytes;
        {
            juce::GZIPCompressorOutputStream zip (bytes, 6);
            for (auto v : packed) zip.writeShort (v);
        }
        tree.state.setProperty ("view_heard", packed.empty() ? juce::String() : juce::Base64::toBase64 (bytes.getData(), bytes.getDataSize()), nullptr);
        tree.state.setProperty ("view_heardfrom", first, nullptr);
        tree.state.setProperty ("view_heardname", from, nullptr);
    }
    Base::getStateInformation (out);
}

void RiderProcessor::setStateInformation (const void* data, int size)
{
    Base::setStateInformation (data, size);
    pull();
    std::vector<std::int16_t> packed;
    juce::MemoryOutputStream bytes;
    if (const auto text = tree.state.getProperty ("view_heard").toString(); text.isNotEmpty() && juce::Base64::convertFromBase64 (bytes, text))
    {
        juce::MemoryInputStream raw (bytes.getData(), bytes.getDataSize(), false);
        juce::GZIPDecompressorInputStream zip (raw);
        for (char two[2]; packed.size() < 2 * (size_t) Record::longest && zip.read (two, 2) == 2;) packed.push_back ((std::int16_t) juce::ByteOrder::littleEndianShort (two));
    }
    taking = false;
    gather();
    {
        const std::lock_guard lock (desk);
        record = Record::unpack (tree.state.getProperty ("view_heardfrom", 0), packed);
        name = tree.state.getProperty ("view_heardname").toString();
        problem = {};
        left = never;
        stale = true;
        unsaved = false;
    }
    plan();
}

juce::AudioProcessorEditor* RiderProcessor::createEditor() { return new RiderEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new RiderProcessor(); }
