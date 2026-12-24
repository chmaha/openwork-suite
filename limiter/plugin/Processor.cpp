#include "Editor.h"

using namespace openwork::limiter;

static juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    Controls c;
    juce::StringArray names;
    for (const auto& s : styles) names.add (s.name);
    c.number ("gain", "Gain", { 0, 30 }, 0, 1, "dB");
    c.choice ("style", "Style", names);
    c.number ("look", "Lookahead", Controls::curved (0, 5, 1), 0.25f, 2, "ms");
    c.number ("attack", "Attack", Controls::curved (0, 10000, 300), 275, 1, "ms");
    c.number ("release", "Release", Controls::curved (1, 10000, 400), 400, 1, "ms");
    c.number ("fast", "Link Peaks", { 0, 100 }, 75, 0, "%");
    c.number ("slow", "Link Recovery", { 0, 100 }, 100, 0, "%");
    c.number ("ceiling", "Ceiling", { -30, 0 }, -1, 2, "dB");
    c.flag ("true", "True Peak", true);
    c.choice ("bits", "Dither", { "No dither", "24 bit", "22 bit", "20 bit", "18 bit", "16 bit" });
    c.choice ("shape", "Noise Shaping", { "No shaping", "Mild", "Medium", "Strong" });
    c.choice ("over", "Oversampling", { "Normal rate", "2x rate", "4x rate", "8x rate" });
    c.flag ("steady", "Steady Bass", true);
    c.flag ("trigger", "Sidechain");
    c.flag ("offset", "DC Filter");
    c.flag ("unity", "Unity Gain");
    c.flag ("removed", "Hear Removed");
    c.flag ("auto", "Auto Release");
    c.flag ("clip", "Clipper");
    c.number ("clipat", "Clip At", { 0, 12 }, 3, 1, "dB");
    c.number ("clipsoft", "Clip Softness", { 0, 100 }, 20, 0, "%");
    c.choice ("clipwhere", "Clip Range", { "Whole sound", "Bass and highs apart", "Bass only" });
    c.number ("clipedge", "Clip Bass Edge", Controls::curved (80, 500, 150), 150, 0, "Hz");
    c.flag ("bypass", "Bypass");
    return std::move (c.all);
}

static std::vector<Preset> factory()
{
    return { { "Default", {} },
             { "Streaming master", { { "gain", 4 }, { "ceiling", -1 }, { "style", 0 }, { "look", 1 } } },
             { "Loud master", { { "gain", 8 }, { "ceiling", -1 }, { "style", 0 }, { "look", 0.3f }, { "attack", 400 }, { "release", 250 }, { "steady", 0 } } },
             { "Loud, clear highs", { { "gain", 7 }, { "ceiling", -1 }, { "style", 0 }, { "look", 0.5f }, { "clip", 1 }, { "clipat", 3 }, { "clipwhere", 1 } } },
             { "Safety net", { { "ceiling", -1 }, { "style", 5 }, { "look", 3 } } },
             { "Drum bus", { { "gain", 5 }, { "ceiling", -0.5f }, { "style", 2 }, { "attack", 600 }, { "release", 120 } } },
             { "Mix glue", { { "gain", 3 }, { "ceiling", -1 }, { "style", 4 }, { "look", 3 }, { "attack", 100 }, { "release", 300 } } },
             { "Soft and clean", { { "gain", 3 }, { "ceiling", -1 }, { "style", 3 }, { "look", 4 } } },
             { "16-bit delivery", { { "gain", 3 }, { "ceiling", -1 }, { "bits", 5 }, { "shape", 2 } } } };
}

LimiterProcessor::LimiterProcessor() : Base ("Limiter", layout(), factory(), true) { dither[1].seed (0x2545f4914f6cdd1dull); }

Settings LimiterProcessor::settings() const
{
    Settings s;
    s.gain = value ("gain");
    s.ceiling = value ("ceiling");
    s.look = value ("look");
    s.attack = value ("attack");
    s.release = value ("release");
    s.linkFast = value ("fast") / 100;
    s.linkSlow = value ("slow") / 100;
    s.truePeak = on ("true");
    s.unity = on ("unity");
    s.removed = on ("removed");
    s.steady = on ("steady");
    s.automatic = on ("auto");
    s.clip = on ("clip");
    s.clipAt = value ("clipat");
    s.clipSoft = value ("clipsoft") / 100 * 0.7;
    s.clipWhere = pick ("clipwhere");
    s.clipEdge = value ("clipedge");
    s.style = styles[(size_t) juce::jlimit (0, (int) styles.size() - 1, pick ("style"))].style;
    return s;
}

void LimiterProcessor::match()
{
    if (! canMatch()) return;
    auto* gain = tree.getParameter ("gain");
    tree.copyState();
    undo.beginNewTransaction();
    gain->beginChangeGesture();
    gain->setValueNotifyingHost (gain->convertTo0to1 (juce::jlimit (0.0f, 30.0f, value ("gain") + loudnessTarget() - loudnessNow())));
    gain->endChangeGesture();
    tree.copyState();
    restartMeters();
}

void LimiterProcessor::capture (bool on)
{
    if (on)
    {
        std::vector<float> fresh ((size_t) (speed * longestCapture) * 2, 0.0f);
        const juce::SpinLock::ScopedLockType lock (ringLock);
        ring.swap (fresh);
        kept = 0;
    }
    taking = on;
}

std::vector<float> LimiterProcessor::take()
{
    const juce::SpinLock::ScopedLockType lock (ringLock);
    const auto room = roomFor();
    const auto total = (size_t) kept.load();
    if (room == 0) return {};
    std::vector<float> out (2 * std::min (room, total));
    const size_t from = total > room ? total % room : 0;
    for (size_t i = 0; i < out.size() / 2; ++i)
        for (size_t c = 0; c < 2; ++c) out[2 * i + c] = ring[2 * ((from + i) % room) + c];
    return out;
}

void LimiterProcessor::record (const Block& b)
{
    if (! taking.load (std::memory_order_relaxed)) return;
    const juce::SpinLock::ScopedTryLockType lock (ringLock);
    if (! lock.isLocked() || ring.empty()) return;
    const auto room = (long long) roomFor();
    auto at = kept.load (std::memory_order_relaxed);
    for (int i = 0; i < b.count; ++i, ++at)
        for (int c = 0; c < 2; ++c) ring[(size_t) (2 * (at % room) + c)] = (float) b.audio[juce::jmin (c, b.channels - 1)][i];
    kept = at;
}

void LimiterProcessor::begin (double rate, int)
{
    if (std::exchange (ringRate, rate) != rate) { taking = false; kept = 0; }
    limiter.prepare (rate);
    limiter.set (settings(), pick ("over"));
    limiter.reset();
    for (auto& w : watch) w.reset();
    for (auto& d : dither) d.reset();
    lastIn = lastOut = {};
    blocker.reset (rate, 0.02);
    blocker.setCurrentAndTargetValue (on ("offset") ? 1 : 0);
}

int LimiterProcessor::update()
{
    const auto now = settings();
    limiter.set (now, pick ("over"));
    lift = juce::Decibels::decibelsToGain (now.gain);
    raise = now.unity && ! on ("bypass") ? lift : 1;
    blocker.setTargetValue (on ("offset") ? 1 : 0);
    return limiter.latency();
}

void LimiterProcessor::work (const Block& b)
{
    constexpr int depths[] { 0, 24, 22, 20, 18, 16 };
    const int bits = depths[juce::jlimit (0, 5, pick ("bits"))];
    const int curve = canShape() ? pick ("shape") : 0;
    const double pole = 1 - 2 * juce::MathConstants<double>::pi * 4 / speed;
    for (int i = 0; i < b.count; ++i)
    {
        const double block = blocker.getNextValue();
        for (int c = 0; c < b.channels; ++c)
        {
            const auto k = (size_t) c;
            const double x = b.audio[c][i];
            lastOut[k] = x - lastIn[k] + pole * lastOut[k];
            lastIn[k] = x;
            b.audio[c][i] = x + block * (lastOut[k] - x);
        }
    }
    record (b);
    limiter.process (b.audio, on ("trigger") ? b.side : nullptr, b.channels, b.count, [&] (int i, double down) { b.level[i] = down; });
    for (int c = 0; c < 2; ++c)
    {
        auto& kept = cuts[(size_t) c];
        const float v = c < b.channels ? (float) limiter.cut (c) : cuts[0].load (std::memory_order_relaxed);
        if (v > kept.load (std::memory_order_relaxed)) kept.store (v, std::memory_order_relaxed);
    }
    if (const float v = (float) limiter.clipped(); v > shaved.load (std::memory_order_relaxed)) shaved.store (v, std::memory_order_relaxed);
    for (int c = 0; c < b.channels; ++c)
        for (int i = 0; i < b.count; ++i) b.audio[c][i] = dither[(size_t) c].next (b.audio[c][i], bits, curve);
    std::fill_n (b.extra, b.count, (double) loudOut.recent.load (std::memory_order_relaxed) + juce::Decibels::gainToDecibels (raise));
}

float LimiterProcessor::finish (const Block& b)
{
    float top = 0;
    for (int c = 0; c < b.channels; ++c)
        for (int i = 0; i < b.count; ++i) top = juce::jmax (top, (float) watch[(size_t) c].next (b.audio[c][i]));
    return top;
}

juce::AudioProcessorEditor* LimiterProcessor::createEditor() { return new LimiterEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LimiterProcessor(); }
