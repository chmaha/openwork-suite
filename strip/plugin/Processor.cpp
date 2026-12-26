#include "Editor.h"
#include <algorithm>

using namespace openwork::strip;

static std::vector<Order> orders()
{
    std::vector<Order> all;
    std::array<int, modules> turn { 0, 1, 2, 3 };
    do all.push_back ({ (Module) turn[0], (Module) turn[1], (Module) turn[2], (Module) turn[3] });
    while (std::next_permutation (turn.begin(), turn.end()));
    return all;
}

static juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    Controls c;
    c.flag ("console", "Console In", true);
    c.choice ("circuit", "Circuit", { "Op-amp", "Discrete", "FET", "Valve", "Tape" }, 1);
    c.number ("drive", "Drive", { -12, 30 }, 0, 1, "dB");
    c.number ("iron", "Iron", { 0, 100 }, 0, 0, "%");
    c.number ("channel", "Channel", { 0, (float) channels, 1 }, 0, 0, "", "Exact");
    c.number ("hum", "Hum", { 0, 100 }, 0, 0, "%", "Off");
    c.number ("hiss", "Hiss", { 0, 100 }, 0, 0, "%", "Off");

    c.flag ("gate", "Gate In");
    c.number ("gatethreshold", "Gate Threshold", { -70, 0 }, -40, 1, "dB");
    c.number ("gateratio", "Gate Ratio", Controls::even (1, 20), 4, 1, ":1");
    c.number ("gaterange", "Gate Range", { 0, 60 }, 40, 1, "dB");
    c.number ("gateattack", "Gate Attack", Controls::even (0.05f, 30), 0.5f, 2, "ms");
    c.number ("gatehold", "Gate Hold", Controls::even (1, 500), 40, 0, "ms");
    c.number ("gaterelease", "Gate Release", Controls::even (10, 2000), 150, 0, "ms");
    c.flag ("gateside", "Gate Sidechain");

    juce::StringArray names;
    for (const auto& d : desks) names.add (d.name);
    c.flag ("eq", "Equaliser In", true);
    c.choice ("desk", "Equaliser Style", names, 1);
    c.number ("lowcut", "Low Cut", Controls::even (16, 600), 60, 0, "Hz");
    c.flag ("lowon", "Low Cut In");
    c.number ("highcut", "High Cut", Controls::even (2500, 22000), 18000, 0, "Hz");
    c.flag ("highon", "High Cut In");
    c.number ("peak", "Filter Peak", { 0, 100 }, 0, 0, "%");
    c.flag ("vintage", "Vintage Filters");
    const Equaliser usual;
    const char* called[] { "Low", "Low Mid", "Mid", "High Mid", "High" };
    const float reach[][2] { { 30, 450 }, { 80, 2000 }, { 300, 6000 }, { 1000, 12000 }, { 1500, 20000 } };
    for (int i = 0; i < tones; ++i)
    {
        const auto id = "b" + juce::String (i + 1) + "_";
        const auto name = juce::String (called[i]) + " ";
        const bool end = i == 0 || i == tones - 1;
        c.flag (id + "on", name + "In", true);
        c.number (id + "gain", name + "Gain", { -15, 15 }, 0, 1, "dB");
        c.number (id + "freq", name + "Frequency", Controls::even (reach[i][0], reach[i][1]), (float) usual.tone[(size_t) i].hertz, 0, "Hz");
        if (end) { c.flag (id + "bell", name + "Bell"); c.flag (id + "steep", name + "Steep"); }
        else c.number (id + "q", name + "Q", Controls::even (0.4f, 6), 1, 2, "");
    }

    c.flag ("comp", "Compressor In");
    c.choice ("way", "Detection", { "Peak", "Average", "Feedback" });
    c.number ("compthreshold", "Compressor Threshold", { -50, 0 }, -18, 1, "dB");
    c.number ("compratio", "Compressor Ratio", Controls::even (1, 20), 4, 1, ":1");
    c.number ("compattack", "Compressor Attack", Controls::even (0.1f, 100), 10, 1, "ms");
    c.number ("comprelease", "Compressor Release", Controls::even (20, 2000), 120, 0, "ms");
    c.number ("compknee", "Compressor Knee", { 0, 24 }, 6, 1, "dB");
    c.number ("complow", "Key Low Cut", Controls::even (20, 500), 20, 0, "Hz", "Off");
    c.number ("compmakeup", "Make-up", { 0, 24 }, 0, 1, "dB");
    c.number ("compmix", "Compressor Mix", { 0, 100 }, 100, 0, "%");
    c.flag ("compauto", "Automatic Times");
    c.flag ("compside", "Compressor Sidechain");

    juce::StringArray turns;
    const char* letters[] { "Console", "Gate", "Equaliser", "Compressor" };
    for (const auto& o : orders())
    {
        juce::StringArray words;
        for (auto m : o) words.add (letters[(int) m]);
        turns.add (words.joinIntoString (", "));
    }
    c.choice ("order", "Signal Path", turns);
    c.number ("input", "Input", { -24, 24 }, 0, 1, "dB");
    c.choice ("stage", "Output Stage", { "Clean", "Fine", "Soft", "Sweet", "Tape", "Core", "Steel" });
    c.number ("push", "Output Push", { -12, 24 }, 0, 1, "dB");
    c.number ("width", "Width", { 0, 200 }, 100, 0, "%");
    c.number ("balance", "Balance", { -100, 100 }, 0, 0, "%");
    c.flag ("flip", "Flip Polarity");
    c.surround();
    c.common();
    return std::move (c.all);
}

static std::vector<Preset> factory()
{
    return { { "Default", {} },
             { "Voice, close and warm", { { "circuit", 3 }, { "drive", 6 }, { "desk", 4 }, { "lowon", 1 }, { "lowcut", 75 }, { "b2_gain", -2.5f }, { "b2_freq", 300 }, { "b4_gain", 2 }, { "b4_freq", 4000 }, { "b5_gain", 3 }, { "b5_freq", 10000 }, { "comp", 1 }, { "way", 1 }, { "compthreshold", -24 }, { "compratio", 3 }, { "compmakeup", 3 } } },
             { "Voice, up front", { { "circuit", 2 }, { "drive", 4 }, { "desk", 1 }, { "lowon", 1 }, { "lowcut", 100 }, { "b3_gain", -2 }, { "b3_freq", 700 }, { "b4_gain", 3.5f }, { "b4_freq", 3200 }, { "comp", 1 }, { "compthreshold", -28 }, { "compattack", 3 }, { "comprelease", 80 }, { "compmakeup", 6 } } },
             { "Kick, weight and click", { { "drive", 8 }, { "iron", 30 }, { "desk", 3 }, { "b1_gain", 5 }, { "b1_freq", 60 }, { "b1_bell", 1 }, { "b2_gain", -6 }, { "b2_freq", 350 }, { "b4_gain", 5 }, { "b4_freq", 4000 }, { "gate", 1 }, { "gatethreshold", -32 }, { "comp", 1 }, { "compattack", 25 }, { "comprelease", 100 }, { "compmakeup", 2 } } },
             { "Snare, crack", { { "circuit", 1 }, { "drive", 12 }, { "desk", 3 }, { "lowon", 1 }, { "lowcut", 90 }, { "b2_gain", 3 }, { "b2_freq", 200 }, { "b4_gain", 4 }, { "b4_freq", 5000 }, { "gate", 1 }, { "gatethreshold", -30 }, { "gaterange", 20 }, { "comp", 1 }, { "compattack", 15 }, { "comprelease", 90 }, { "compmakeup", 3 } } },
             { "Bass, even and thick", { { "circuit", 3 }, { "drive", 8 }, { "iron", 50 }, { "desk", 5 }, { "lowon", 1 }, { "lowcut", 35 }, { "peak", 15 }, { "b1_gain", 2 }, { "b1_freq", 90 }, { "b3_gain", 2 }, { "b3_freq", 900 }, { "comp", 1 }, { "way", 1 }, { "compthreshold", -26 }, { "compattack", 20 }, { "compmakeup", 5 } } },
             { "Electric guitar, sits back", { { "circuit", 0 }, { "drive", 6 }, { "desk", 5 }, { "lowon", 1 }, { "lowcut", 110 }, { "highon", 1 }, { "highcut", 9000 }, { "vintage", 1 }, { "peak", 10 }, { "b3_gain", 2.5f }, { "b3_freq", 1500 } } },
             { "Acoustic guitar, open", { { "drive", 0 }, { "desk", 2 }, { "lowon", 1 }, { "lowcut", 80 }, { "b2_gain", -3 }, { "b2_freq", 220 }, { "b5_gain", 3 }, { "comp", 1 }, { "compratio", 2.5f }, { "compthreshold", -22 }, { "compmakeup", 2 } } },
             { "Whole mix, a touch of desk", { { "circuit", 0 }, { "drive", 4 }, { "iron", 20 }, { "channel", 7 }, { "stage", 6 }, { "push", 3 }, { "desk", 2 }, { "b1_gain", 1 }, { "b1_freq", 80 }, { "b5_gain", 1 }, { "b5_freq", 11000 }, { "comp", 1 }, { "way", 2 }, { "compratio", 2 }, { "compattack", 30 }, { "compauto", 1 }, { "complow", 80 }, { "compthreshold", -16 }, { "compmakeup", 1 } } },
             { "Tape, soft and round", { { "circuit", 4 }, { "drive", 12 }, { "iron", 20 }, { "desk", 4 }, { "b1_gain", 1.5f }, { "b5_gain", -1.5f } } } };
}

StripProcessor::StripProcessor() : Base ("Analog Channel Strip", layout(), factory(), true) {}

Order StripProcessor::order() const
{
    static const auto all = orders();
    return all[(size_t) juce::jlimit (0, (int) all.size() - 1, pick ("order"))];
}

void StripProcessor::arrange (const Order& to)
{
    const auto all = orders();
    if (const auto at = std::find (all.begin(), all.end(), to); at != all.end()) press ("order", (float) std::distance (all.begin(), at));
}

void StripProcessor::press (const juce::String& id, float v)
{
    tree.copyState();
    undo.beginNewTransaction();
    auto* p = tree.getParameter (id);
    p->beginChangeGesture();
    put (id, v);
    p->endChangeGesture();
    tree.copyState();
    undo.beginNewTransaction();
}

Settings StripProcessor::settings() const
{
    Settings s;
    s.order = order();
    s.on = { on ("console"), on ("gate"), on ("eq"), on ("comp") };
    const int channel = pick ("channel");
    s.console = { (Circuit) pick ("circuit"), value ("drive"), value ("iron") / 100, value ("hum") / 100, value ("hiss") / 100, channel };
    s.gate = { value ("gatethreshold"), value ("gateratio"), value ("gaterange"), value ("gateattack"), value ("gatehold"), value ("gaterelease") };
    s.gateBeside = on ("gateside");
    auto& e = s.eq;
    e.desk = pick ("desk");
    e.channel = channel;
    e.lowOn = on ("lowon");
    e.highOn = on ("highon");
    e.vintage = on ("vintage");
    e.low = value ("lowcut");
    e.high = value ("highcut");
    e.peak = value ("peak") / 100;
    for (int i = 0; i < tones; ++i)
    {
        const auto id = "b" + juce::String (i + 1) + "_";
        const bool end = i == 0 || i == tones - 1;
        e.tone[(size_t) i] = { on (id + "on"), ! end || on (id + "bell"), end && on (id + "steep"), value (id + "freq"), value (id + "gain"), end ? 1.0 : value (id + "q") };
    }
    auto& c = s.comp;
    c.way = (Way) pick ("way");
    c.threshold = value ("compthreshold");
    c.ratio = value ("compratio");
    c.knee = value ("compknee");
    c.attack = value ("compattack");
    c.release = value ("comprelease");
    c.low = value ("complow");
    c.mix = value ("compmix") / 100;
    c.makeup = value ("compmakeup");
    c.automatic = on ("compauto");
    s.compBeside = on ("compside");
    s.finish = { (openwork::strip::Stage) pick ("stage"), value ("push") };
    s.width = value ("width") / 100;
    return s;
}

double StripProcessor::leaving (int seat) const
{
    const double lean = getMainBusNumOutputChannels() > 1 ? value ("balance") / 100 : 0;
    return level ("output") * (on ("flip") ? -1 : 1) * (1 + (seat == left ? -std::max (0.0, lean) : seat == right ? std::min (0.0, lean) : 0));
}

int StripProcessor::update()
{
    const auto s = settings();
    for (size_t g = 0; g < engines.size(); ++g)
    {
        engines[g].play (engines.size() > 1 ? part (speakers().pairs[g]) : openwork::Bond::Part::joins);
        engines[g].set (s);
    }
    return engines[0].latency();
}

void StripProcessor::begin (double rate, int block)
{
    const auto& pairs = speakers().pairs;
    if (const auto wanted = std::max ((size_t) 1, pairs.size()); engines.size() != wanted) engines = std::vector<Strip> (wanted);
    for (size_t g = 0; g < engines.size(); ++g) engines[g].seat ((int) g);
    update();
    for (auto& e : engines) e.prepare (rate);
    middle.assign ((size_t) block, 0);
    seats = { left, right };
    if (speakers().surround())
        for (const auto& p : pairs)
        {
            seats[(size_t) p.a] = ! p.single() ? left : p.row == Speakers::lfe ? below : between;
            if (! p.single()) seats[(size_t) p.b] = right;
        }
    ease = 1 - std::exp (-1 / (0.005 * rate));
    entering = level ("input");
    for (size_t c = 0; c < gone.size(); ++c) gone[c] = leaving (seats[c]);
    for (auto& s : swing) s.prepare (rate);
}

void StripProcessor::work (const Block& b)
{
    const double in = level ("input"), out[] { leaving (left), leaving (right), leaving (between), leaving (below) };
    lift = in;
    for (int n = 0; n < b.count; ++n)
    {
        entering += ease * (in - entering);
        for (int c = 0; c < b.channels; ++c) b.audio[c][n] *= entering;
    }
    if (b.channels <= 2) engines[0].process (b.audio, b.side, b.channels, b.count, b.level);
    else
    {
        const auto& pairs = speakers().pairs;
        std::array<Strip::Pointers, Speakers::most> audio {};
        std::array<Strip::Readers, Speakers::most> beside {};
        std::array<int, Speakers::most> counts {};
        for (int n = 0; n < b.count; ++n) middle[(size_t) n] = (b.side[0][n] + b.side[1][n]) / 2;
        for (size_t g = 0; g < pairs.size(); ++g)
        {
            const auto& p = pairs[g];
            counts[g] = p.count();
            audio[g] = { b.audio[p.a], p.single() ? nullptr : b.audio[p.b] };
            beside[g] = p.single() ? Strip::Readers { middle.data(), nullptr } : Strip::Readers { b.side[0], b.side[1] };
        }
        Strip::process (engines, audio.data(), beside.data(), counts.data(), bond(), b.count, b.level);
        fell (engines);
    }
    std::array<double, 2> tops {};
    for (int c = 0; c < b.channels; ++c)
    {
        auto& g = gone[(size_t) c];
        auto& s = swing[(size_t) c];
        const int seat = seats[(size_t) c];
        for (int n = 0; n < b.count; ++n)
        {
            g += ease * (out[seat] - g);
            b.audio[c][n] *= g;
            s.add (b.audio[c][n]);
        }
        for (int k : { left, right }) if (seat == k || seat == between || b.channels == 1) tops[(size_t) k] = std::max (tops[(size_t) k], (double) s.at());
    }
    for (size_t k = 0; k < 2; ++k) needle[k].store ((float) (20 * std::log10 (tops[k] * juce::MathConstants<double>::halfPi + 1e-9) - zero), std::memory_order_relaxed);
    double hot = 0;
    const auto keep = [] (std::atomic<float>& to, double v) { to.store (std::max ((float) v, to.load (std::memory_order_relaxed)), std::memory_order_relaxed); };
    for (auto& e : engines)
    {
        hot = std::max (hot, e.heat());
        keep (gateDown, e.taken (Module::gate));
        keep (compDown, e.taken (Module::comp));
    }
    heat.store ((float) hot, std::memory_order_relaxed);
}

juce::AudioProcessorEditor* StripProcessor::createEditor() { return new StripEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new StripProcessor(); }
