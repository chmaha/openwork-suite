#include "Editor.h"
#include <RoomData.h>
#include <juce_audio_formats/juce_audio_formats.h>

using namespace openwork::monitor;

const juce::StringArray& MonitorProcessor::systems()
{
    static const juce::StringArray all { "Small studio", "Audio lab", "Classroom", "Lecture hall", "Plain crossfeed", "Mix cube", "Phone", "Laptop", "TV", "Kitchen speaker", "Car", "Club", "Mono", "Sides only", "Only the bass", "Fast changes", "Very quiet" };
    return all;
}

juce::StringArray MonitorProcessor::rates (int codec)
{
    if (codec == 1) return { "128", "192", "256", "320" };
    if (codec == 2) return { "96", "128", "192", "256" };
    if (codec == 3) return { "48", "96", "128", "160", "192" };
    return {};
}

openwork::monitor::Choice MonitorProcessor::codec (int kind, int rate)
{
    const auto all = rates (kind);
    if (all.isEmpty()) return {};
    return { kind == 1 ? Kind::mp3 : kind == 2 ? Kind::aac : Kind::opus, all[juce::jlimit (0, all.size() - 1, rate)].getIntValue() };
}

static juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    Controls c;
    c.choice ("system", "System", MonitorProcessor::systems(), studio);
    c.flag ("systemon", "System On", true);
    c.choice ("listen", "You Listen On", { "Headphones", "Speakers" });
    c.choice ("seat", "Seat", { "Front", "Back" });
    c.number ("room", "Room", { 0, 100 }, 100, 0, "%");
    c.number ("cutoff", "Cutoff", Controls::curved (300, 2000, 700), 700, 0, "Hz");
    c.number ("feed", "Crossfeed", { 1, 15 }, 4.5f, 1, "dB");
    c.number ("delay", "Delay", { 0, 0.7f }, 0.25f, 2, "ms");
    c.number ("loudness", "Loudness", { 60, 100 }, 80, 0, "%");
    c.number ("faults", "Faults", { 0, 100 }, 50, 0, "%");
    c.choice ("codec", "Codec", { "None", "MP3", "AAC", "Opus" }, 0);
    c.choice ("mp3", "MP3 Rate", MonitorProcessor::rates (1), 1);
    c.choice ("aac", "AAC Rate", MonitorProcessor::rates (2), 1);
    c.choice ("opus", "Opus Rate", MonitorProcessor::rates (3), 3);
    c.flag ("codecon", "Codec On", true);
    c.flag ("lost", "Hear Only What Gets Lost");
    c.flag ("correct", "Headphone Correction", true);
    c.number ("amount", "Correction", { 0, 100 }, 100, 0, "%");
    c.number ("level", "Level", { -30, 0 }, 0, 1, "dB");
    c.flag ("even", "Same Loudness", true);
    c.flag ("reference", "Reference");
    c.flag ("clean", "Off While Exporting", true);
    c.flag ("bypass", "Bypass");
    return std::move (c.all);
}

MonitorProcessor::MonitorProcessor() : Base ("Monitor", layout(), { { "Default", {} } }, false) {}

MonitorProcessor::~MonitorProcessor()
{
    stop = true;
    if (reader.joinable()) reader.join();
}

openwork::monitor::Choice MonitorProcessor::codec() const
{
    const int kind = on ("codecon") ? pick ("codec") : 0;
    return codec (kind, pick (kind == 1 ? "mp3" : kind == 2 ? "aac" : "opus"));
}

Dials MonitorProcessor::dials() const { return { value ("room") / 100, value ("cutoff"), value ("feed"), value ("delay"), value ("loudness"), value ("faults") / 100 }; }
std::shared_ptr<const Rooms> MonitorProcessor::rooms() const { return Rooms::at (speed, RoomData::rooms_bin, (size_t) RoomData::rooms_binSize); }

void MonitorProcessor::begin (double rate, int block)
{
    engine.prepare (rate, RoomData::rooms_bin, (size_t) RoomData::rooms_binSize);
    corrected = true;
    second.assign ((size_t) block, 0);
    spare.assign ((size_t) block, 0);
    share = on ("reference") ? 1 : 0;
    lift = 1;
    playing = nullptr;
    old.reserve (16);
    if (const auto path = tree.state.getProperty ("view_reference").toString(); path.isNotEmpty() && rate != readAt) refer (juce::File (path));
}

int MonitorProcessor::update()
{
    if (corrected)
        if (const juce::SpinLock::ScopedTryLockType hold (desk); hold.isLocked())
        {
            corrected = false;
            engine.correct (profileNow);
        }
    Settings s;
    s.system = system();
    s.place = pick ("seat");
    s.codec = codec();
    s.lost = on ("lost");
    s.phones = phones();
    s.corrects = on ("correct");
    s.even = on ("even");
    s.instant = isNonRealtime();
    s.passes = s.instant && on ("clean");
    s.dials = dials();
    s.amount = value ("amount") / 100;
    s.level = value ("level");
    exporting = s.passes;
    engine.want (s);
    return engine.latency();
}

void MonitorProcessor::work (const Block& b)
{
    if (const juce::SpinLock::ScopedTryLockType hold (shelf); hold.isLocked() && playing != song)
    {
        if (playing != nullptr && old.size() < old.capacity()) old.push_back (std::move (playing));
        playing = song;
        at = 0;
    }
    if (again.exchange (false)) at = 0;
    double* left = b.audio[0];
    double* right = b.channels > 1 ? b.audio[1] : second.data();
    const double* dryRight = b.channels > 1 ? b.dry[1] : b.dry[0];
    if (b.channels < 2) std::copy_n (left, b.count, right);
    const bool wants = on ("reference") && playing != nullptr && ! playing->sound[0].empty();
    const double mix = loudIn.whole.load(), wanted = on ("even") && mix > -70 && playing != nullptr && playing->whole > -70 ? juce::Decibels::decibelsToGain (juce::jlimit (-30.0, 24.0, mix - playing->whole)) : 1.0;
    const double step = 1 / (0.015 * speed), slow = 1 - std::exp (-1 / (0.3 * speed));
    if (share <= 0) lift = wanted;
    if (! exporting && (wants || share > 0) && playing != nullptr && ! playing->sound[0].empty())
        for (int i = 0; i < b.count; ++i)
        {
            const size_t n = playing->sound[0].size();
            if (at >= n) at = 0;
            share = juce::jlimit (0.0, 1.0, share + (wants ? step : -step));
            lift += slow * (wanted - lift);
            left[i] += share * (lift * playing->sound[0][at] - left[i]);
            right[i] += share * (lift * playing->sound[1][at] - right[i]);
            if (++at >= n) at = 0;
            place.store ((float) at / (float) n, std::memory_order_relaxed);
        }
    else if (! wants) share = 0;
    engine.process (left, right, b.dry[0], dryRight, b.count);
    guard.store ((float) engine.held(), std::memory_order_relaxed);
    even.store ((float) engine.evened(), std::memory_order_relaxed);
}

// Headphones

bool MonitorProcessor::profile (const juce::File& f)
{
    if (f.getSize() > 200000) return false;
    const auto text = f.loadFileAsString();
    if (! Profile::read (text.toStdString()).any()) return false;
    profile (f.getFileNameWithoutExtension().replace ("ParametricEQ", "").trim(), text);
    return true;
}

void MonitorProcessor::profile (const juce::String& name, const juce::String& text)
{
    auto p = Profile::read (text.toStdString());
    tree.state.setProperty ("view_profile", p.any() ? text : juce::String(), nullptr);
    tree.state.setProperty ("view_profile_name", p.any() ? (name.isEmpty() ? juce::String ("Own profile") : name) : juce::String(), nullptr);
    {
        const juce::SpinLock::ScopedLockType hold (desk);
        std::swap (profileNow, p);
    }
    corrected = true;
}

// Reference

void MonitorProcessor::refer (const juce::File& file)
{
    stop = true;
    if (reader.joinable()) reader.join();
    stop = false;
    broken = false;
    tree.state.setProperty ("view_reference", file == juce::File() ? juce::String() : file.getFullPathName(), nullptr);
    {
        const juce::SpinLock::ScopedLockType hold (shelf);
        old.clear();
        if (file == juce::File()) song = nullptr;
    }
    readAt = speed;
    if (file == juce::File()) return;
    busy = true;
    reader = std::thread ([this, file, rate = speed] { read (file, rate); });
}

void MonitorProcessor::read (juce::File file, double rate)
{
    const juce::ScopeGuard done { [this] { busy = false; } };
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const std::unique_ptr<juce::AudioFormatReader> in (formats.createReaderFor (file));
    if (in == nullptr || in->lengthInSamples < 1 || in->sampleRate < 8000 || in->sampleRate > 400000) { broken = true; return; }
    const auto count = (int) juce::jmin (in->lengthInSamples, (juce::int64) (20 * 60 * in->sampleRate));
    auto made = std::make_shared<Song>();
    made->name = file.getFileNameWithoutExtension();
    made->path = file.getFullPathName();
    for (auto& s : made->sound) s.resize ((size_t) count);
    juce::AudioBuffer<float> part (2, 65536);
    for (int from = 0; from < count && ! stop; from += part.getNumSamples())
    {
        const int n = juce::jmin (part.getNumSamples(), count - from);
        in->read (&part, 0, n, from, true, true);
        for (int c = 0; c < 2; ++c) std::copy_n (part.getReadPointer (in->numChannels > 1 ? c : 0), n, made->sound[(size_t) c].begin() + from);
    }
    for (auto& s : made->sound) if (! stop) s = turned (s, in->sampleRate, rate, false);
    if (stop) return;
    openwork::Loudness loud;
    loud.prepare (rate);
    std::vector<double> l (4096), r (4096);
    const double* both[] { l.data(), r.data() };
    for (size_t from = 0; from < made->sound[0].size() && ! stop; from += l.size())
    {
        const size_t n = std::min (l.size(), made->sound[0].size() - from);
        for (size_t i = 0; i < n; ++i) { l[i] = made->sound[0][from + i]; r[i] = made->sound[1][from + i]; }
        loud.process (both, 2, (int) n);
    }
    made->whole = loud.whole;
    if (stop) return;
    const juce::SpinLock::ScopedLockType hold (shelf);
    song = std::move (made);
}

void MonitorProcessor::setStateInformation (const void* data, int size)
{
    Base::setStateInformation (data, size);
    profile (profileName(), profileText());
    const auto path = tree.state.getProperty ("view_reference").toString();
    const bool same = [&] { const juce::SpinLock::ScopedLockType hold (shelf); return song != nullptr ? song->path == path : path.isEmpty(); }();
    if (! same) refer (path.isEmpty() ? juce::File() : juce::File (path));
}

juce::AudioProcessorEditor* MonitorProcessor::createEditor() { return new MonitorEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MonitorProcessor(); }
