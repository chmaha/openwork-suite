#include "Editor.h"

using namespace openwork::align;

static juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    Controls c;
    c.number ("delay", "Delay", { 0, (float) mostDelay }, 0, 1, "ms", "Off");
    c.number ("later", "Later on Purpose", { 0, (float) mostLater }, 1, 1, "ms");
    c.number ("tape", "Measured With a Tape", { 0, 34 }, 0, 1, "m", "None");
    c.flag ("reverse", "Reverse");
    c.common();
    return std::move (c.all);
}

static std::vector<Preset> factory()
{
    return { { "Default", {} },
             { "Exactly together", { { "later", 0 } } },
             { "Keep some distance", { { "later", 5 } } } };
}

AlignProcessor::AlignProcessor() : Base ("Align", layout(), factory(), true), juce::Thread ("Openwork align")
{
    finder.prepare (48000);
    startThread (juce::Thread::Priority::low);
}

AlignProcessor::~AlignProcessor()
{
    signalThreadShouldExit();
    notify();
    stopThread (10000);
}

// Sound

void AlignProcessor::begin (double rate, int)
{
    shift.prepare (rate);
    const std::lock_guard hold (planning);
    queue.reset();
    finder.prepare (rate);
}

int AlignProcessor::update()
{
    const float output = value ("output");
    shift.want (total(), (output == 0 ? 1.0 : std::pow (10.0, output / 20)) * (on ("reverse") ? -1 : 1));
    return 0;
}

void AlignProcessor::work (const Block& b)
{
    if (taking && isNonRealtime() && queue.getFreeSpace() < 2 * b.count)
    {
        const std::lock_guard hold (planning);
        gather();
    }
    if (taking)
    {
        const auto part = queue.write (b.count);
        double own = 0, other = 0;
        const auto put = [&] (int to, int from, int count)
        {
            for (int i = 0; i < count; ++i)
            {
                const int k = from + i;
                const double s = b.channels > 1 ? 0.5 * (b.audio[0][k] + b.audio[1][k]) : b.audio[0][k], m = 0.5 * (b.side[0][k] + b.side[1][k]);
                spots[(size_t) (to + i)] = (float) s;
                mains[(size_t) (to + i)] = (float) m;
                own += s * s;
                other += m * m;
            }
        };
        put (part.startIndex1, 0, part.blockSize1);
        put (part.startIndex2, part.blockSize1, part.blockSize2);
        if (other > 1e-9 * b.count) missing = 0;
        else if (own > 1e-7 * b.count) missing = missing + b.count / speed;
    }
    shift.process (b.audio, juce::jmin (2, b.channels), b.count);
}

// Beside the sound

void AlignProcessor::gather()
{
    const auto part = queue.read (queue.getNumReady());
    const auto take = [this] (int from, int count)
    {
        for (int at = 0; at < count;)
        {
            const float *s = &spots[(size_t) (from + at)], *m = &mains[(size_t) (from + at)];
            const int n = finder.add (s, m, juce::jmin (1024, count - at));
            double a = 0, b = 0;
            for (int i = 0; i < n; ++i) { a += s[i] * s[i]; b += m[i] * m[i]; }
            if (std::min (a, b) > 1e-7 * n) { spotSum += a; mainSum += b; }
            at += n;
            if (! finder.ready()) continue;
            if (heard.size() < (size_t) Finder::most) heard.push_back (finder.finish());
            if (heard.size() >= (size_t) Finder::most) { taking = false; finder.restart(); }
        }
    };
    take (part.startIndex1, part.blockSize1);
    take (part.startIndex2, part.blockSize2);
}

void AlignProcessor::settle()
{
    auto v = std::make_shared<View>();
    v->tape = value ("tape");
    v->answer = answer (heard, v->tape);
    v->level = spotSum > 0 && mainSum > 0 ? 10 * std::log10 (spotSum / mainSum) : 0;
    v->part = finder.progress();
    const std::lock_guard hold (desk);
    seen = v;
}

void AlignProcessor::conclude()
{
    const std::lock_guard hold (planning);
    gather();
    if (finder.useful() && heard.size() < (size_t) Finder::most) heard.push_back (finder.finish());
    finder.restart();
    settle();
}

void AlignProcessor::run()
{
    while (! threadShouldExit())
    {
        {
            const std::lock_guard hold (planning);
            const auto before = heard.size();
            if (taking) gather();
            if (heard.size() != before || std::abs (finder.progress() - view()->part) > 0.01 || std::abs (view()->tape - value ("tape")) > 0.01) settle();
        }
        juce::Thread::wait (50);
    }
}

void AlignProcessor::listen (bool on)
{
    if (! on)
    {
        if (taking.exchange (false)) conclude();
        return;
    }
    const std::lock_guard hold (planning);
    if (heard.size() >= (size_t) Finder::most) { heard.clear(); spotSum = mainSum = 0; }
    queue.read (queue.getNumReady());
    finder.restart();
    missing = 0;
    taking = true;
}

void AlignProcessor::forget()
{
    taking = false;
    const std::lock_guard hold (planning);
    heard.clear();
    spotSum = mainSum = 0;
    finder.restart();
    chosenPlace = byItself;
    settle();
}

double AlignProcessor::mark() const
{
    const double p = chosenPlace;
    return p <= byItself ? view()->answer.ms : p;
}

void AlignProcessor::place (double ms) { chosenPlace = juce::jlimit (earliest, latest, ms); }

void AlignProcessor::use()
{
    if (mark() < 0) return;
    tree.copyState();
    undo.beginNewTransaction();
    put ("delay", (float) juce::jmin (mostDelay, mark()));
    tree.copyState();
}

// What was heard is kept with the project

void AlignProcessor::getStateInformation (juce::MemoryBlock& out)
{
    juce::String text;
    {
        const std::lock_guard hold (planning);
        if (! heard.empty())
        {
            juce::MemoryOutputStream bytes;
            {
                juce::GZIPCompressorOutputStream zip (bytes, 6);
                for (const auto& c : heard) zip.write (c.data(), c.size());
            }
            text = juce::Base64::toBase64 (bytes.getData(), bytes.getDataSize());
        }
        tree.state.setProperty ("view_spotsum", spotSum, nullptr);
        tree.state.setProperty ("view_mainsum", mainSum, nullptr);
    }
    tree.state.setProperty ("view_heard", text, nullptr);
    tree.state.setProperty ("view_mark", chosenPlace.load(), nullptr);
    Base::getStateInformation (out);
}

void AlignProcessor::setStateInformation (const void* data, int size)
{
    Base::setStateInformation (data, size);
    taking = false;
    const std::lock_guard hold (planning);
    heard.clear();
    finder.restart();
    juce::MemoryOutputStream bytes;
    if (const auto text = tree.state.getProperty ("view_heard").toString(); text.isNotEmpty() && juce::Base64::convertFromBase64 (bytes, text))
    {
        juce::MemoryInputStream raw (bytes.getData(), bytes.getDataSize(), false);
        juce::GZIPDecompressorInputStream zip (raw);
        for (Curve c; heard.size() < (size_t) Finder::most && zip.read (c.data(), (int) c.size()) == (int) c.size();) heard.push_back (c);
    }
    const auto number = [this] (const char* id, double other) { const double v = tree.state.getProperty (id, other); return std::isfinite (v) ? v : other; };
    spotSum = juce::jmax (0.0, number ("view_spotsum", 0));
    mainSum = juce::jmax (0.0, number ("view_mainsum", 0));
    const double p = number ("view_mark", byItself);
    chosenPlace = p <= byItself ? byItself : juce::jlimit (earliest, latest, p);
    settle();
}

juce::AudioProcessorEditor* AlignProcessor::createEditor() { return new AlignEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AlignProcessor(); }
