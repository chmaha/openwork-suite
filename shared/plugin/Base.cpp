#include "Base.h"
#include "Numbers.h"

// Controls

Controls::Range Controls::curved (float low, float high, float middle) { Range r (low, high); r.setSkewForCentre (middle); return r; }
Controls::Range Controls::even (float low, float high) { return Range (low, high, [] (float a, float b, float x) { return a * std::pow (b / a, x); }, [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); }); }

juce::String Controls::write (float v, int places, const juce::String& unit)
{
    if (unit == ":1") return fixed (v, v < 10 ? 2 : 0) + ":1";
    if (unit == "ms" && v >= 1000) return fixed (v / 1000, 2) + " s";
    if (unit == "Hz") return v < 1000 ? fixed (v, v < 10 ? 2 : v < 100 ? 1 : 0) + " Hz" : fixed (v / 1000, 2) + " kHz";
    return fixed (v, unit == "ms" && v >= 10 ? 0 : places) + (unit.isEmpty() ? "" : " " + unit);
}

void Controls::number (const juce::String& id, const juce::String& name, Range range, float start, int places, const juce::String& unit, const juce::String& lowest, const juce::String& highest)
{
    const float edge = 0.0005f;
    const auto text = [=] (float v, int)
    {
        const float at = range.convertTo0to1 (juce::jlimit (range.start, range.end, v));
        return lowest.isNotEmpty() && at < edge ? lowest : highest.isNotEmpty() && at > 1 - edge ? highest : write (v, places, unit);
    };
    const auto number = [=] (const juce::String& t)
    {
        const auto word = t.trim();
        return lowest.isNotEmpty() && word.equalsIgnoreCase (lowest) ? range.start : highest.isNotEmpty() && word.equalsIgnoreCase (highest) ? range.end : typed (t, unit, range);
    };
    all.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, range, start, juce::AudioParameterFloatAttributes().withStringFromValueFunction (text).withValueFromStringFunction (number)));
}

void Controls::flag (const juce::String& id, const juce::String& name, bool start) { all.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, start)); }
void Controls::choice (const juce::String& id, const juce::String& name, juce::StringArray items, int start) { all.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, start)); }

void Controls::common()
{
    number ("output", "Output", { -36, 36 }, 0, 1, "dB");
    flag ("bypass", "Bypass");
}

void Controls::surround()
{
    number ("speakerlink", "Speakers Together", { 0, 100 }, 50, 0, "%");
    flag ("centrejoins", "Centre Joins In", true);
    flag ("centrefollows", "Centre Follows Left and Right");
    flag ("sidesjoin", "Sides and Rear Join In", true);
    flag ("topsjoin", "Tops Join In", true);
    flag ("lfe", "LFE On Its Own");
}

openwork::Bond Base::bond() const
{
    openwork::Bond b { value ("speakerlink") / 100 };
    if (! on ("centrefollows")) return b;
    for (size_t g = 0; g < speakers().pairs.size(); ++g)
    {
        if (speakers().pairs[g].row == Speakers::front && b.front < 0) b.front = (int) g;
        if (speakers().pairs[g].row == Speakers::centre && b.centre < 0) b.centre = (int) g;
    }
    return b;
}

openwork::Bond::Part Base::part (const Speakers::Pair& p) const
{
    using Part = openwork::Bond::Part;
    if (p.row == Speakers::lfe) return guardsLfe() ? (on ("lfe") ? Part::joins : Part::alone) : on ("lfe") ? Part::alone : Part::idle;
    const char* asked = p.row == Speakers::centre ? "centrejoins" : p.row == Speakers::sides || p.row == Speakers::rear ? "sidesjoin" : p.row == Speakers::tops ? "topsjoin" : nullptr;
    return asked != nullptr && ! on (asked) ? Part::alone : Part::joins;
}

// Processor

juce::AudioProcessor::BusesProperties Base::buses (bool side)
{
    auto b = BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo());
    if (side) b = b.withInput ("Sidechain", juce::AudioChannelSet::stereo(), false);
    return b.withOutput ("Output", juce::AudioChannelSet::stereo());
}

Base::Base (juce::String p, juce::AudioProcessorValueTreeState::ParameterLayout layout, std::vector<Preset> presets, bool side, Renewal renew)
    : AudioProcessor (buses (side)), product (std::move (p)), tree (*this, &undo, juce::Identifier ("Openwork" + product.removeCharacters (" -")), std::move (layout)), library (tree, product, std::move (presets), std::move (renew)), quiet ((size_t) getParameters().size())
{
    for (auto* q : getParameters()) q->addListener (this);
    choosesPrograms = library.settings.get ("programs") == "1";
    readLinks (library.settings.get ("midi"));
    for (const auto& name : carried())
        if (const auto v = library.settings.get ("show_" + name); v.isNotEmpty()) tree.state.setProperty ("view_" + name, v.getIntValue(), nullptr);
}

const juce::StringArray& Base::carried()
{
    static const juce::StringArray names { "before", "after", "outside", "speed", "range", "tilt", "bins", "beside", "preview", "grab", "depth", "seconds", "zero", "marks", "scale", "bars", "exact", "relative", "tail", "tonescale", "keys", "tuning", "slimdepth", "slimhidden" };
    return names;
}

void Base::show (const char* name, int v)
{
    tree.state.setProperty (juce::String ("view_") + name, v, nullptr);
    if (carried().contains (name)) library.settings.set (juce::String ("show_") + name, juce::String (v));
}

Base::~Base()
{
    cancelPendingUpdate();
    for (auto* q : getParameters()) q->removeListener (this);
}

// Changes that come from outside

void Base::parameterValueChanged (int index, float)
{
    if (juce::MessageManager::existsAndIsCurrentThread()) return;
    quiet[(size_t) index] = true;
    triggerAsyncUpdate();
}

void Base::handleAsyncUpdate()
{
    setLatencySamples (wanted.load());
    for (size_t i = 0; i < quiet.size(); ++i)
        if (quiet[i].exchange (false))
            if (const auto* p = dynamic_cast<juce::RangedAudioParameter*> (getParameters()[(int) i]))
                if (auto child = tree.state.getChildWithProperty ("id", p->paramID); child.isValid()) child.setProperty ("value", p->convertFrom0to1 (p->getValue()), nullptr);
    if (const int n = program.exchange (-1); n >= 0) library.pick (n);
}

// MIDI

void Base::bandsAre (const juce::String& first, const juce::String& second)
{
    firstBand = first;
    int at[2] { -1, -1 };
    for (int i = 0; i < getParameters().size(); ++i)
        if (const auto* p = dynamic_cast<juce::RangedAudioParameter*> (getParameters()[i]))
            for (int k = 0; k < 2; ++k)
                if (at[k] < 0 && p->paramID.startsWith (k == 0 ? first : second)) at[k] = i;
    stride = at[1] - at[0];
    readLinks (library.settings.get ("midi"));
}

int Base::code (const juce::String& id) const
{
    const bool follows = id.startsWithChar ('*');
    const auto* p = tree.getParameter (follows ? firstBand + id.substring (1) : id);
    return p == nullptr ? Links::none : p->getParameterIndex() + (follows ? Links::follows : 0);
}

void Base::listen (const juce::MidiBuffer& midi)
{
    if (! controlled) return;
    for (const auto m : midi)
    {
        if (m.numBytes < 2) continue;
        const int kind = m.data[0] & 0xf0, number = m.data[1] & 0x7f;
        if (kind == 0xc0 && choosesPrograms)
        {
            program = bank * 128 + number;
            triggerAsyncUpdate();
        }
        if (kind != 0xb0 || m.numBytes < 3 || number > 119) continue;
        const int v = m.data[2] & 0x7f;
        if (choosesPrograms && (number == 0 || number == 32)) { bank = number == 0 ? v * 128 + bank % 128 : bank / 128 * 128 + v; continue; }
        links.learn (number);
        const int code = links.codeOf (number);
        if (code == Links::none) continue;
        const int index = code & Links::follows ? (code & ~Links::follows) + stride * juce::jmax (0, chosen.load()) : code;
        if (index >= getParameters().size()) continue;
        getParameters()[index]->setValueNotifyingHost ((float) v / 127.0f);
        quiet[(size_t) index] = true;
        triggerAsyncUpdate();
    }
}

std::vector<Base::Linked> Base::linked() const
{
    std::vector<Linked> all;
    for (int i = 0; i < 120; ++i)
    {
        const int code = links.codeOf (i);
        if (code == Links::none) continue;
        const auto* p = dynamic_cast<const juce::RangedAudioParameter*> (getParameters()[code & ~Links::follows]);
        if (p == nullptr) continue;
        const bool follows = (code & Links::follows) != 0;
        all.push_back ({ i, follows ? "*" + p->paramID.substring (firstBand.length()) : p->paramID, follows ? "Chosen band: " + p->getName (64).fromFirstOccurrenceOf ("1 ", false, false) : p->getName (64) });
    }
    return all;
}

juce::String Base::writeLinks() const
{
    juce::StringArray all;
    for (int i = 0; i < 128; ++i)
    {
        const int code = links.codeOf (i);
        if (code == Links::none) continue;
        const auto* p = dynamic_cast<const juce::RangedAudioParameter*> (getParameters()[code & ~Links::follows]);
        if (p != nullptr) all.add (juce::String (i) + ":" + (code & Links::follows ? "*" + p->paramID.substring (firstBand.length()) : p->paramID));
    }
    return all.joinIntoString (";");
}

void Base::readLinks (const juce::String& text)
{
    links.clear();
    for (const auto& pair : juce::StringArray::fromTokens (text, ";", {}))
        if (const int number = pair.getIntValue(), target = code (pair.fromFirstOccurrenceOf (":", false, false)); target != Links::none && juce::isPositiveAndBelow (number, 120)) links.tie (number, target);
}

void Base::keepLinks() { library.settings.set ("midi", writeLinks()); }

void Base::revertLinks()
{
    library.settings.reload();
    readLinks (library.settings.get ("midi"));
}

void Base::keepLocked (bool keeps)
{
    if (lock().ids.isEmpty()) return;
    show ("lock", keeps ? 1 : 0);
    library.locked = keeps ? lock().ids : juce::StringArray();
}

void Base::usePrograms (bool use)
{
    choosesPrograms = use;
    library.settings.set ("programs", use ? "1" : "");
}

void Base::put (const juce::String& id, float v)
{
    auto* p = tree.getParameter (id);
    p->setValueNotifyingHost (p->convertTo0to1 (v));
}

void Base::match()
{
    if (! canMatch()) return;
    auto* p = tree.getParameter ("output");
    undo.beginNewTransaction();
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->convertTo0to1 (juce::jlimit (-36.0f, 36.0f, value ("output") - difference())));
    p->endChangeGesture();
    restartMeters();
}

float Base::finish (const Block& b)
{
    float top = 0;
    for (int c = 0; c < b.channels; ++c)
        for (int i = 0; i < b.count; ++i) top = juce::jmax (top, (float) std::abs (b.audio[c][i]));
    return top;
}

bool Base::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto fits = [] (const juce::AudioChannelSet& s) { return s == juce::AudioChannelSet::stereo() || s == juce::AudioChannelSet::mono(); };
    const auto good = [&] (const juce::AudioChannelSet& s) { return fits (s) || (surrounds() && Speakers::supported (s)); };
    const auto out = l.getMainOutputChannelSet(), in = l.getMainInputChannelSet();
    if (! good (out) || ! (converts() ? good (in) : in == out)) return false;
    return l.inputBuses.size() < 2 || l.inputBuses[1].isDisabled() || fits (l.inputBuses[1]);
}

int Base::delay()
{
    const int own = update();
    extraDelay = finely ? juce::jmax (0, steady() - own) : 0;
    return own + extraDelay;
}

void Base::prepareToPlay (double rate, int block)
{
    speed = rate;
    const auto room = (size_t) juce::jmax (1, block);
    places = Speakers::of (getChannelLayoutOfBus (false, 0));
    arrivals = getChannelLayoutOfBus (true, 0).size();
    lanes = juce::jlimit (2, (int) most, juce::jmax (places.count, arrivals));
    replay.prepare (rate, arrivals, places.count);
    const auto channels = (size_t) lanes;
    for (auto* all : { &main, &dry })
        for (size_t c = 0; c < most; ++c) (*all)[c].assign (c < channels ? room : 0, 0);
    for (auto& v : key) v.assign (room, 0);
    level.assign (room, 0);
    extra.assign (room, 0);
    begin (rate, (int) room);
    const int late = delay();
    wasFinest = finest();
    for (auto* all : { &line, &held })
        for (size_t c = 0; c < most; ++c) (*all)[c].assign (c < channels ? (size_t) juce::nextPowerOfTwo (juce::jmax (late, longest(), (int) (0.1 * rate)) + 16) : 0, 0);
    auto weights = places.weights, coming = arrivals == places.count ? weights : Speakers::of (getChannelLayoutOfBus (true, 0)).weights;
    if (converts()) for (auto* w : { &weights, &coming }) w->resize (channels, 0);
    loudIn.weigh (coming);
    loudOut.weigh (weights);
    for (size_t g = 0; g < mixes.size(); ++g) mixes[g] = places.mix ((int) g);
    loudIn.prepare (rate);
    loudOut.prepare (rate);
    trace.prepare (rate);
    head = 0;
    wet.reset (rate, 0.01);
    wet.setCurrentAndTargetValue (on ("bypass") ? 0 : 1);
    plain.reset (rate, 0.02);
    plain.setCurrentAndTargetValue (1);
    matched = 1;
    tallest = 0;
    evenedBy = 0;
    wanted = late;
    setLatencySamples (late);
}

template <typename Sample>
void Base::render (juce::AudioBuffer<Sample>& all, juce::MidiBuffer& midi)
{
    const juce::ScopedNoDenormals quiet;
    auto audio = getBusBuffer (all, true, 0);
    if (converts())
    {
        audio = juce::AudioBuffer<Sample> (all.getArrayOfWritePointers(), all.getNumChannels(), all.getNumSamples());
        for (int c = arrivals; c < audio.getNumChannels(); ++c) audio.clear (c, 0, audio.getNumSamples());
    }
    const auto beside = getBusCount (true) > 1 ? getBusBuffer (all, true, 1) : juce::AudioBuffer<Sample>();
    const int channels = juce::jmin (converts() ? lanes : juce::jmax (2, places.count), audio.getNumChannels()), total = audio.getNumSamples(), room = (int) main[0].size(), mask = (int) line[0].size() - 1;
    if (channels == 0 || mask < 1) return;
    listen (midi);
    const int late = juce::jmin (delay(), mask), behind = juce::jmin (extraDelay, mask);
    if (std::exchange (wasFinest, finest()) != finest())
        for (auto& v : held) std::fill (v.begin(), v.end(), 0);
    if (wanted.exchange (late) != late) triggerAsyncUpdate();
    const bool resting = on ("bypass");
    if (resting && wet.getTargetValue() > 0 && ! wet.isSmoothing())
    {
        const float in = loudIn.recent, out = loudOut.recent;
        const double apart = ! soloed() && in > -70 && out > -70 ? juce::jlimit (-36.0f, 36.0f, out - in) : 0;
        matched = juce::jmin (juce::Decibels::decibelsToGain (apart), juce::jmax (1.0, 1 / juce::jmax (1e-6, tallest)));
        plain.setCurrentAndTargetValue (even ? matched : 1);
        evenedBy = (float) juce::Decibels::gainToDecibels (matched);
    }
    plain.setTargetValue (even ? matched : 1);
    wet.setTargetValue (resting ? 0 : 1);
    Clock clock;
    if (auto* playhead = getPlayHead())
        if (const auto at = playhead->getPosition())
        {
            const bool plays = at->getIsPlaying();
            if (plays && ! std::exchange (played, plays) && fresh) restartMeters();
            played = plays;
            clock.tempo = at->getBpm().orFallback (120);
            clock.running = at->getIsPlaying() && at->getPpqPosition().hasValue();
            clock.beat = at->getPpqPosition().orFallback (0);
            clock.plays = plays;
            clock.placed = at->getTimeInSamples().hasValue();
            clock.place = at->getTimeInSamples().orFallback (0);
        }
    if (! (clock.tempo > 1)) clock.tempo = 120;
    clock.step = clock.tempo / 60 / speed;
    std::array<float, 4> top {};
    std::array<float, most> loudest {}, arriving {};
    std::array<Speakers::Share, most> shares {};
    for (size_t g = (size_t) (places.reaches (watching()) ? watching() : 0), c = 0; c < mixes[g].size(); ++c) shares[c] = mixes[g][c];
    float deep = 0, high = 0;
    for (int at = 0; at < total; at += room)
    {
        const int n = juce::jmin (room, total - at);
        for (int i = 0; i < n; ++i, ++head)
            for (int c = 0; c < channels; ++c)
            {
                const auto k = (size_t) c;
                const double x = audio.getReadPointer (c)[at + i];
                main[k][(size_t) i] = x;
                line[k][(size_t) (head & mask)] = x;
                dry[k][(size_t) i] = line[k][(size_t) ((head - late) & mask)];
                if (k < 2) top[k] = juce::jmax (top[k], (float) std::abs (x));
                arriving[k] = juce::jmax (arriving[k], (float) std::abs (x));
            }
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i) key[(size_t) c][(size_t) i] = beside.getNumChannels() > 0 ? (double) beside.getReadPointer (juce::jmin (c, beside.getNumChannels() - 1))[at + i] : 0;
        const double* clean[most];
        double* p[most];
        for (size_t c = 0; c < most; ++c) { clean[c] = dry[c].data(); p[c] = main[c].data(); }
        loudIn.process (clean, channels, n);
        double crest = 0;
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < n; ++i) crest = juce::jmax (crest, std::abs (clean[c][i]));
        tallest = juce::jmax (crest, tallest * std::exp (-n / (10 * speed)));
        const double* k[] { key[0].data(), key[1].data() };
        replay.hear (p, k, channels, n, { clock.running, clock.plays, clock.placed, clock.beat, clock.tempo, clock.place });
        std::fill_n (level.begin(), n, 0.0);
        std::fill_n (extra.begin(), n, 0.0);
        const Block block { p, k, clean, channels, n, level.data(), extra.data(), midi, at, clock };
        work (block);
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < n; ++i)
            {
                auto& v = held[(size_t) c];
                const int spot = head - n + i;
                v[(size_t) (spot & mask)] = main[(size_t) c][(size_t) i];
                main[(size_t) c][(size_t) i] = v[(size_t) ((spot - behind) & mask)];
            }
        clock.beat += clock.step * n;
        clock.place += n;
        for (int i = 0; i < n; ++i)
        {
            const auto q = (size_t) i;
            const double w = wet.getNextValue(), g = plain.getNextValue();
            if (w >= 1) continue;
            for (size_t m = 0; m < (size_t) channels; ++m) main[m][q] = w <= 0 ? g * dry[m][q] : g * dry[m][q] + w * (main[m][q] - g * dry[m][q]);
        }
        high = juce::jmax (high, finish (block) * (float) raise);
        for (int i = 0; i < n; ++i)
        {
            const auto q = (size_t) i;
            float in = 0, out = 0, sumIn = 0, sumOut = 0, wideIn = 0, wideOut = 0;
            for (int c = 0; c < channels; ++c)
            {
                const auto m = (size_t) c;
                const double d = dry[m][q], x = main[m][q];
                in = juce::jmax (in, (float) std::abs (d));
                out = juce::jmax (out, (float) std::abs (x));
                sumIn += (float) (shares[m].middle * d);
                sumOut += (float) (shares[m].middle * x);
                wideIn += (float) (shares[m].sides * d);
                wideOut += (float) (shares[m].sides * x);
                loudest[m] = juce::jmax (loudest[m], (float) (std::abs (x) * raise));
                audio.getWritePointer (c)[at + i] = (Sample) x;
            }
            if (std::abs (level[q]) > std::abs (deep)) deep = (float) level[q];
            trace.add (in * (float) lift, out * (float) raise, (float) level[q], (float) extra[q]);
            before.add (sumIn);
            after.add (sumOut);
            beforeWide.add (wideIn);
            afterWide.add (wideOut);
            outside.add ((float) (key[0][q] + key[1][q]) / 2);
        }
        loudOut.process (p, channels, n);
        if (audition (p, channels, n))
            for (int c = 0; c < channels; ++c)
                for (int i = 0; i < n; ++i) audio.getWritePointer (c)[at + i] = (Sample) p[c][i];
        now.store ((float) level[(size_t) (n - 1)], std::memory_order_relaxed);
    }
    if (! isNonRealtime()) replay.speak (audio.getArrayOfWritePointers(), juce::jmin (places.count, audio.getNumChannels()), total);
    top[2] = loudest[0];
    top[3] = loudest[1];
    for (size_t c = 0; c < (size_t) channels; ++c)
    {
        const auto keep = [c] (auto& all, float v) { if (v > all[c].load (std::memory_order_relaxed)) all[c].store (v, std::memory_order_relaxed); };
        keep (tops, loudest[c]);
        keep (outs, loudest[c]);
        keep (ins, arriving[c]);
    }
    if (channels == 1) { top[1] = top[0]; top[3] = top[2]; }
    for (size_t c = 0; c < 4; ++c)
        if (top[c] > peaks[c].load (std::memory_order_relaxed)) peaks[c].store (top[c], std::memory_order_relaxed);
    if (std::abs (deep) > std::abs (deepest.load (std::memory_order_relaxed))) deepest.store (deep, std::memory_order_relaxed);
    if (high > highest.load (std::memory_order_relaxed)) highest.store (high, std::memory_order_relaxed);
    midi.clear();
}

void Base::getStateInformation (juce::MemoryBlock& out)
{
    auto kept = tree.copyState();
    kept.setProperty ("view_midi", writeLinks(), nullptr);
    if (auto xml = kept.createXml()) copyXmlToBinary (*xml, out);
}

void Base::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size); xml != nullptr && xml->hasTagName (tree.state.getType()))
    {
        state::Sides::restore (tree, library.opened (*xml));
        readLinks (tree.state.getProperty ("view_midi").toString());
        fresh = view ("fresh", 0) != 0;
        controlled = view ("nomidi", 0) == 0;
        keepLocked (locks());
        even = view ("even", 0) != 0;
        finely = view ("finely", 0) != 0;
    }
}
