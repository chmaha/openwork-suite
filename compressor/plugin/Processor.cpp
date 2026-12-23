#include "Editor.h"

using namespace openwork::compressor;

static juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    Controls c;
    juce::StringArray names, colours;
    for (const auto& s : styles) names.add (s.name);
    for (const auto* t : openwork::Tone::names) colours.add (t);
    c.choice ("style", "Style", names);
    c.number ("threshold", "Threshold", { -60, 0 }, -18, 1, "dB");
    c.flag ("follow", "Follow Level");
    c.number ("ratio", "Ratio", Controls::even (1, 100), 3, 2, ":1");
    c.number ("knee", "Knee", { 0, 72 }, 6, 1, "dB");
    c.number ("range", "Range", { 0, 60 }, 60, 1, "dB");
    c.number ("attack", "Attack", Controls::even (0.005f, 250), 5, 2, "ms");
    c.number ("hold", "Hold", Controls::curved (0, 500, 50), 0, 1, "ms");
    c.number ("release", "Release", Controls::even (10, 2500), 100, 1, "ms");
    c.flag ("autorelease", "Auto Release");
    c.number ("look", "Lookahead", Controls::curved (0, 20, 3), 0, 2, "ms");
    c.choice ("source", "Listens To", { "This track", "Sidechain input", "The beat", "MIDI notes" });
    c.choice ("target", "Works On", { "Stereo", "Mid only", "Side only" });
    c.number ("link", "Stereo Link", { 0, 100 }, 100, 0, "%");
    c.number ("side", "Sidechain Level", { -36, 36 }, 0, 1, "dB");
    c.number ("lowcut", "Sidechain Low Cut", Controls::even (10, 2000), 10, 1, "Hz");
    c.number ("highcut", "Sidechain High Cut", Controls::even (500, 22000), 22000, 1, "Hz");
    c.number ("bellhz", "Sidechain Bell", Controls::even (20, 20000), 1000, 1, "Hz");
    c.number ("bellgain", "Sidechain Bell Gain", { -30, 30 }, 0, 1, "dB");
    c.number ("bellq", "Sidechain Bell Q", Controls::even (0.1f, 20), 1, 2, "");
    c.flag ("listen", "Hear Sidechain");
    c.choice ("beat", "Beat Interval", { "4 beats", "2 beats", "1 beat", "1/2 beat", "1/4 beat" }, 2);
    c.number ("shift", "Beat Shift", { -50, 50 }, 0, 0, "%");
    c.number ("length", "Beat Length", { 1, 100 }, 10, 0, "%");
    c.choice ("colour", "Colour", colours);
    c.number ("drive", "Drive", { -12, 24 }, 0, 1, "dB");
    c.flag ("first", "Colour First");
    c.choice ("over", "Oversampling", { "No oversampling", "2x oversampling", "4x oversampling", "8x oversampling" });
    c.number ("input", "Input", { -36, 36 }, 0, 1, "dB");
    c.number ("depth", "Depth", { 0, 200 }, 100, 0, "%");
    c.number ("makeup", "Makeup", { -36, 36 }, 0, 1, "dB");
    c.flag ("autogain", "Auto Gain");
    c.number ("mix", "Mix", { 0, 100 }, 100, 0, "%");
    c.number ("output", "Output", { -36, 36 }, 0, 1, "dB");
    c.flag ("removed", "Hear Removed");
    c.flag ("bypass", "Bypass");
    return std::move (c.all);
}

static std::vector<Preset> factory()
{
    return { { "Default", {} },
             { "Lead vocal", { { "style", 7 }, { "threshold", -26 }, { "ratio", 3 }, { "attack", 6 }, { "release", 90 }, { "autorelease", 1 }, { "lowcut", 90 }, { "autogain", 1 } } },
             { "Spoken word", { { "style", 2 }, { "threshold", -24 }, { "ratio", 4 }, { "knee", 12 }, { "attack", 8 }, { "release", 180 }, { "follow", 1 }, { "lowcut", 100 }, { "autogain", 1 } } },
             { "Drum bus punch", { { "style", 3 }, { "threshold", -20 }, { "ratio", 4 }, { "attack", 25 }, { "release", 120 }, { "autogain", 1 } } },
             { "Crushed drums in parallel", { { "style", 0 }, { "threshold", -36 }, { "ratio", 10 }, { "attack", 1 }, { "release", 60 }, { "mix", 40 }, { "makeup", 10 }, { "colour", 1 }, { "drive", 6 }, { "over", 2 } } },
             { "Snare snap", { { "style", 3 }, { "threshold", -18 }, { "ratio", 5 }, { "attack", 12 }, { "release", 80 }, { "range", 10 }, { "autogain", 1 } } },
             { "Bass, steady", { { "style", 5 }, { "threshold", -26 }, { "ratio", 4 }, { "attack", 15 }, { "release", 150 }, { "colour", 2 }, { "over", 1 }, { "autogain", 1 } } },
             { "Acoustic guitar", { { "style", 1 }, { "threshold", -22 }, { "ratio", 2.5f }, { "knee", 12 }, { "attack", 12 }, { "release", 140 }, { "lowcut", 120 }, { "autogain", 1 } } },
             { "Mix bus glue", { { "style", 4 }, { "threshold", -18 }, { "ratio", 2 }, { "attack", 30 }, { "release", 150 }, { "autorelease", 1 }, { "lowcut", 100 }, { "autogain", 1 } } },
             { "Master, barely there", { { "style", 8 }, { "threshold", -24 }, { "ratio", 1.4f }, { "knee", 24 }, { "attack", 40 }, { "release", 250 }, { "look", 1 }, { "lowcut", 80 } } },
             { "Bring up the quiet parts", { { "style", 10 }, { "threshold", -28 }, { "ratio", 2 }, { "range", 8 }, { "attack", 10 }, { "release", 200 } } },
             { "Duck to the beat", { { "style", 0 }, { "source", 2 }, { "threshold", -18 }, { "ratio", 4 }, { "attack", 1 }, { "release", 220 }, { "length", 8 } } },
             { "Duck to the sidechain", { { "style", 0 }, { "source", 1 }, { "threshold", -30 }, { "ratio", 4 }, { "attack", 2 }, { "release", 180 }, { "range", 12 } } } };
}

CompressorProcessor::CompressorProcessor() : Base ("Compressor", layout(), factory(), true) {}

Settings CompressorProcessor::settings() const
{
    Settings s;
    s.style = styles[(size_t) juce::jlimit (0, (int) styles.size() - 1, (int) value ("style"))].style;
    s.threshold = value ("threshold");
    s.follow = on ("follow") && value ("source") < 1.5f;
    s.ratio = value ("ratio");
    s.knee = value ("knee");
    s.range = value ("range");
    s.attack = value ("attack");
    s.hold = value ("hold");
    s.release = value ("release");
    s.autoRelease = on ("autorelease");
    s.look = value ("look");
    s.target = (Target) juce::jlimit (0, 2, (int) value ("target"));
    s.link = value ("link") / 100;
    s.side = value ("side");
    s.filtered = value ("source") < 1.5f;
    s.lowCut = value ("lowcut");
    s.highCut = value ("highcut");
    s.bellHz = value ("bellhz");
    s.bellGain = value ("bellgain");
    s.bellQ = value ("bellq");
    s.listen = on ("listen") && s.filtered;
    s.colour = (int) value ("colour");
    s.drive = value ("drive");
    s.colourFirst = on ("first");
    s.oversample = (int) value ("over");
    s.input = value ("input");
    s.depth = value ("depth") / 100;
    s.makeup = value ("makeup");
    s.autoGain = on ("autogain");
    s.mix = value ("mix") / 100;
    s.output = value ("output");
    s.removed = on ("removed");
    return s;
}

void CompressorProcessor::begin (double rate, int block)
{
    for (auto& v : key) v.assign ((size_t) block, 0);
    compressor.set (settings());
    compressor.prepare (rate);
    held = {};
    loudest = 0;
}

void CompressorProcessor::work (const Block& b)
{
    constexpr double beats[] { 4, 2, 1, 0.5, 0.25 };
    const int source = pick ("source");
    const double each = beats[juce::jlimit (0, 4, pick ("beat"))], from = b.clock.beat / each - value ("shift") / 100, step = b.clock.step / each, length = value ("length") / 100;
    if (source == own)
        for (int c = 0; c < b.channels; ++c) std::copy_n (b.audio[c], b.count, key[(size_t) c].begin());
    if (source == beat || source == notes)
    {
        auto note = b.midi.findNextSamplePosition (b.offset);
        for (int i = 0; i < b.count; ++i)
        {
            double trigger = 0;
            if (source == beat && b.clock.running) trigger = (from + step * i) - std::floor (from + step * i) < length ? 1 : 0;
            if (source == notes)
            {
                for (; note != b.midi.cend() && (*note).samplePosition <= b.offset + i; ++note)
                {
                    const auto m = (*note).getMessage();
                    if (m.isNoteOn()) held[(size_t) m.getNoteNumber()] = m.getFloatVelocity();
                    else if (m.isNoteOff()) held[(size_t) m.getNoteNumber()] = 0;
                    else if (m.isAllNotesOff() || m.isAllSoundOff()) held = {};
                    loudest = *std::max_element (held.begin(), held.end());
                }
                trigger = loudest;
            }
            for (auto& k : key) k[(size_t) i] = trigger;
        }
    }
    const double* inner[] { key[0].data(), key[1].data() };
    double top = -100;
    compressor.process (b.audio, source == input ? b.side : inner, b.channels, b.count, [&] (int i, const Compressor::Seen& seen)
    {
        b.level[i] = seen.down;
        top = juce::jmax (top, (double) seen.level);
    });
    heard.store (juce::jmax ((float) top, heard.load (std::memory_order_relaxed) - (float) (60.0 * b.count / speed)), std::memory_order_relaxed);
    threshold.store ((float) compressor.effectiveThreshold(), std::memory_order_relaxed);
}

juce::AudioProcessorEditor* CompressorProcessor::createEditor() { return new CompressorEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CompressorProcessor(); }
