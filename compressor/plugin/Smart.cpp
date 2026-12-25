#include "Smart.h"
#include <juce_audio_formats/juce_audio_formats.h>

using namespace openwork::compressor;

Smart::Smart (CompressorProcessor& p, Skin& skin) : processor (p)
{
    setLookAndFeel (&skin);
    setTitle ("Smart");
    for (auto* t : { &ear, &file, &ride, &back, &compared, &use }) addAndMakeVisible (t);
    ear.setTooltip ("Play the loudest part while this is on. Half a minute is plenty");
    file.setTooltip ("Listen to a recording instead. Its loudest minute is used");
    ride.setTooltip ("Slowly evens out the level before the compressor, so quiet and loud passages are treated alike");
    back.setTooltip ("After turning a knob by hand: sets the knobs as proposed again. Otherwise: starts over with the usual wishes");
    compared.setTooltip ("Hear your earlier settings, and click again for the new ones");
    use.setTooltip ("Keeps these settings and closes. Closing with Smart instead brings the earlier ones back");
    for (auto* t : { &ride, &compared }) t->setColour (juce::TextButton::buttonOnColourId, Skin::glass (3));
    const auto dress = [this] (juce::Slider& s, const char* name, double from, double to, double step, double usual)
    {
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        s.setRange (from, to, step);
        s.setDoubleClickReturnValue (true, usual);
        s.setValue (usual, juce::dontSendNotification);
        s.setColour (juce::Slider::trackColourId, Skin::glass (3));
        s.setColour (juce::Slider::backgroundColourId, Skin::rim);
        s.setColour (juce::Slider::thumbColourId, Skin::ivory);
        s.setTitle (name);
        addAndMakeVisible (s);
    };
    dress (amount, "Decibels off the loudest parts", 1, 12, 0.5, wish.amount);
    dress (way, "From alive to even", 0, 100, 1, wish.way * 100);
    dress (most, "Most the riding may change", 1, 12, 0.5, wish.most);
    amount.onValueChange = way.onValueChange = [this] { aim (amount.getValue(), way.getValue() / 100); };
    most.onValueChange = [this] { rideAt (wish.ride, most.getValue()); };
    ride.onClick = [this] { rideAt (! wish.ride, wish.most); };
    ear.onClick = [this] { listen (! processor.caught.listening()); };
    file.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Open a recording", juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& c) { if (c.getResult() != juce::File()) read (c.getResult()); });
    };
    back.onClick = [this] { home(); };
    compared.onClick = [this] { compare (! beside); };
    use.onClick = [this] { keep(); };
}

Smart::~Smart()
{
    turn = -1;
    processor.caught.listen (false);
    pool.removeAllJobs (true, 10000);
    setLookAndFeel (nullptr);
}

// Opening and closing

void Smart::open()
{
    earlier.reset();
    manual = beside = applied = false;
    around = others();
    if (sound != nullptr) begin (true);
}

void Smart::leave()
{
    if (processor.caught.listening()) processor.caught.listen (false);
    ++turn;
    busy = false;
    if (earlier && ! manual) write (*earlier);
    earlier.reset();
    beside = false;
}

void Smart::keep()
{
    if (beside) compare (false);
    earlier.reset();
    if (done) done();
}

bool Smart::fits() const { return processor.pick ("source") == CompressorProcessor::own && processor.settings().style.press > 0; }

// Listening

void Smart::listen (bool on)
{
    message = {};
    processor.caught.listen (on);
    if (on)
    {
        ++turn;
        busy = false;
        sound = nullptr;
        shown = {};
        repaint();
        return;
    }
    auto taken = std::make_shared<std::vector<float>> (processor.caught.take());
    float top = 0;
    for (float v : *taken) top = juce::jmax (top, std::abs (v));
    const double hz = processor.caught.sampleRate();
    if ((double) taken->size() / 2 < 5 * hz) message = "Listen for at least five seconds";
    else if (top < 1e-3f) message = "Nothing but silence came in";
    else heard (std::move (taken), hz);
    repaint();
}

void Smart::heard (std::shared_ptr<const std::vector<float>> s, double hz)
{
    sound = std::move (s);
    rate = hz;
    crest = openwork::compressor::crest (*sound, rate);
    manual = false;
    sent = values();
    begin (true);
}

void Smart::read (const juce::File& from)
{
    message = {};
    loading = true;
    pool.addJob ([this, from]
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        auto out = std::make_shared<std::vector<float>>();
        double hz = 48000;
        if (const std::unique_ptr<juce::AudioFormatReader> in (formats.createReaderFor (from)); in != nullptr && in->numChannels > 0 && in->sampleRate > 0)
        {
            hz = in->sampleRate;
            const int second = (int) hz;
            juce::AudioBuffer<float> b (2, second);
            const auto get = [&] (juce::int64 at)
            {
                b.clear();
                const int n = (int) std::min<juce::int64> (second, in->lengthInSamples - at);
                if (n > 0) in->read (&b, 0, n, at, true, true);
                if (in->numChannels == 1) b.copyFrom (1, 0, b, 0, 0, second);
                return juce::jmax (0, n);
            };
            std::vector<double> power;
            for (juce::int64 at = 0; at < in->lengthInSamples && power.size() < 3600 && turn >= 0; at += second)
            {
                get (at);
                double sum = 0;
                for (int c = 0; c < 2; ++c) sum += std::pow (b.getRMSLevel (c, 0, second), 2);
                power.push_back (sum);
            }
            const size_t wide = std::min<size_t> (power.size(), Catch::longest);
            double sum = 0, best = -1;
            size_t start = 0;
            for (size_t i = 0; i < power.size(); ++i)
            {
                sum += power[i] - (i >= wide ? power[i - wide] : 0);
                if (i + 1 >= wide && sum > best) { best = sum; start = i + 1 - wide; }
            }
            for (size_t i = start; i < start + wide; ++i)
                for (int k = 0, n = get ((juce::int64) i * second); k < n; ++k)
                    for (int c = 0; c < 2; ++c) out->push_back (b.getSample (c, k));
        }
        const std::lock_guard lock (desk);
        loaded = { out, hz, 0.0 };
    });
    repaint();
}

// Proposal

void Smart::aim (double a, double w)
{
    wish.amount = a;
    wish.way = w;
    changed();
}

void Smart::rideAt (bool on, double upTo)
{
    wish.ride = on;
    wish.most = upTo;
    changed();
}

void Smart::changed()
{
    amount.setValue (wish.amount, juce::dontSendNotification);
    way.setValue (wish.way * 100, juce::dontSendNotification);
    most.setValue (wish.most, juce::dontSendNotification);
    if (beside) compare (false);
    manual = false;
    sent = values();
    if (sound != nullptr) begin (true);
    repaint();
}

void Smart::home()
{
    if (! manual) wish = {};
    changed();
}

void Smart::begin (bool find)
{
    if (! fits() || sound == nullptr) return;
    const auto s = processor.settings();
    const int mine = ++turn;
    if (find && shown.ready)
    {
        auto quick = shown;
        shape (quick, wish);
        quick.threshold = guess (shown, quick, wish.amount);
        apply (quick);
    }
    busy = true;
    pool.addJob ([this, s, find, mine, from = sound, hz = rate, w = wish, spiky = crest]
    {
        if (turn != mine) return;
        const auto p = suggest (*from, hz, s, w, spiky, find, turn, mine);
        const std::lock_guard lock (desk);
        if (turn == mine) arrived = { p, find };
    });
}

Smart::Values Smart::values() const
{
    Values v;
    for (size_t i = 0; i < ids.size(); ++i) v[i] = processor.value (ids[i]);
    return v;
}

void Smart::write (const Values& v)
{
    processor.tree.copyState();
    if (! applied) processor.undo.beginNewTransaction();
    applied = true;
    for (size_t i = 0; i < ids.size(); ++i)
    {
        auto* p = processor.tree.getParameter (ids[i]);
        const float to = p->convertTo0to1 (v[i]);
        if (std::abs (p->getValue() - to) < 1e-6f) continue;
        p->beginChangeGesture();
        p->setValueNotifyingHost (to);
        p->endChangeGesture();
    }
    processor.tree.copyState();
    sent = values();
}

void Smart::apply (const Proposal& p)
{
    if (! earlier) earlier = values();
    proposed = { (float) p.threshold, (float) p.ratio, (float) p.knee, (float) p.attack, (float) p.release, wish.ride ? 1.0f : 0.0f, (float) wish.most };
    write (proposed);
    proposed = sent;
}

void Smart::compare (bool on)
{
    if (! earlier || beside == on) return;
    beside = on;
    write (on ? *earlier : proposed);
    repaint();
}

juce::String Smart::others() const
{
    juce::String s;
    for (const char* id : { "style", "range", "hold", "autorelease", "autoattack", "attackshape", "inertia", "pauses", "margin", "steady", "look", "follow", "source", "target", "link", "side", "difference", "linkbelow", "width", "input", "depth", "only", "linger", "build", "letgo" }) s << processor.value (id) << "/";
    for (int b = 0; b < CompressorProcessor::bands; ++b)
        for (int f = 0; f < CompressorProcessor::fields; ++f) s << processor.value (b, (CompressorProcessor::Field) f) << "/";
    return s;
}

void Smart::advance()
{
    auto& c = processor.caught;
    if (c.listening())
    {
        if (c.seconds() >= Catch::longest) listen (false);
        repaint();
    }
    ear.setButtonText (c.listening() ? "Stop" : sound != nullptr ? "Listen again" : "Listen");
    collect();
    if (const auto now = others(); now != around) { around = now; quiet = 8; }
    else if (quiet > 0 && --quiet == 0) { begin (! manual); repaint(); }
    if (earlier && ! beside && values() != sent)
    {
        sent = proposed = values();
        manual = true;
        quiet = 8;
        repaint();
    }
    const bool good = sound != nullptr && fits();
    ear.setEnabled (fits());
    file.setEnabled (fits());
    for (auto* s : { &amount, &way }) s->setAlpha (manual ? 0.4f : 1.0f);
    ride.setToggleState (wish.ride, juce::dontSendNotification);
    ride.setButtonText (wish.ride ? "On" : "Off");
    most.setAlpha (wish.ride ? 1.0f : 0.4f);
    compared.setToggleState (beside, juce::dontSendNotification);
    compared.setEnabled (earlier.has_value());
    use.setEnabled (good && shown.ready && earlier.has_value());
}

void Smart::collect()
{
    std::optional<std::pair<Proposal, bool>> p;
    decltype (loaded) l;
    {
        const std::lock_guard lock (desk);
        p.swap (arrived);
        l.swap (loaded);
    }
    if (l)
    {
        loading = false;
        const auto& s = std::get<0> (*l);
        if ((double) s->size() / 2 < 5 * std::get<1> (*l)) message = "Could not use that file";
        else heard (s, std::get<1> (*l));
        repaint();
    }
    if (! p) return;
    busy = false;
    if (! p->first.ready) return;
    shown = p->first;
    if (p->second && ! beside) apply (shown);
    repaint();
}

// Drawing

void Smart::resized()
{
    auto top = getLocalBounds().withTrimmedRight (side).reduced (24, 16).removeFromTop (30);
    ear.setBounds (top.removeFromLeft (108));
    file.setBounds (top.removeFromRight (108));
    auto r = getLocalBounds().removeFromRight (side).reduced (22, 18);
    auto low = r.removeFromBottom (30);
    back.setBounds (low.removeFromLeft (160));
    use.setBounds (low.removeFromRight (92));
    low.removeFromRight (8);
    compared.setBounds (low.removeFromRight (86));
    r.removeFromTop (56);
    amount.setBounds (r.removeFromTop (24));
    r.removeFromTop (44);
    way.setBounds (r.removeFromTop (24));
    r.removeFromTop (124);
    auto line = r.removeFromTop (30);
    ride.setBounds (line.removeFromLeft (56));
    line.removeFromLeft (14);
    most.setBounds (line);
}

void Smart::paint (juce::Graphics& g)
{
    g.fillAll (Skin::night);
    const bool ready = sound != nullptr && shown.ready && fits();
    auto panel = getLocalBounds().removeFromRight (side);
    g.setColour (Skin::panel);
    g.fillRect (panel);
    g.setColour (Skin::rim);
    g.fillRect (panel.withWidth (1));
    auto r = panel.reduced (22, 18);
    const auto write = [&g] (const juce::String& t, juce::Rectangle<int> at, juce::Justification how, float size, juce::Colour c, Skin::Weight weight = Skin::medium)
    {
        g.setColour (c);
        g.setFont (Skin::font (size, weight));
        g.drawText (t, at, how);
    };
    const auto left = juce::Justification::centredLeft, right = juce::Justification::centredRight;
    write ("What do you want?", r.removeFromTop (22), left, 14, Skin::ivory, Skin::bold);
    auto line = r.removeFromTop (34);
    write ("Take off the loudest parts", line, left, 13.5f, Skin::ivory);
    write ("about " + juce::String (wish.amount, wish.amount == std::floor (wish.amount) ? 0 : 1) + " dB", line, right, 24, Skin::ivory, Skin::light);
    r.removeFromTop (30);
    write ("How should it sound?", r.removeFromTop (30), left, 14, Skin::ivory, Skin::bold);
    r.removeFromTop (32);
    line = r.removeFromTop (18);
    write ("Leave it alive", line, left, 12, Skin::muted);
    write ("Even it out", line, right, 12, Skin::muted);
    r.removeFromTop (10);
    write (manual ? "Settings, turned by hand" : beside ? "Your earlier settings" : "Settings that follow", r.removeFromTop (22), left, 14, Skin::ivory, Skin::bold);
    line = r.removeFromTop (42);
    constexpr const char* names[] { "Threshold", "Ratio", "Knee", "Attack", "Release" };
    for (int i = 0; i < 5; ++i)
    {
        auto cell = line.removeFromLeft ((panel.getWidth() - 44) / 5);
        write (names[i], cell.removeFromTop (18), left, 12, Skin::muted);
        write (earlier ? processor.tree.getParameter (ids[(size_t) i])->getCurrentValueAsText() : juce::String ("--"), cell, left, 17, Skin::ivory, Skin::light);
    }
    r.removeFromTop (10);
    write ("Ride the level first", r.removeFromTop (22), left, 14, Skin::ivory, Skin::bold);
    line = juce::Rectangle<int> (most.getX(), most.getBottom() + 2, most.getWidth(), 18);
    write ("Moves by at most", line, left, 12, Skin::muted);
    write (juce::String (wish.most, wish.most == std::floor (wish.most) ? 0 : 1) + " dB", line, right, 12, Skin::muted);

    const auto& c = processor.caught;
    const auto state = message.isNotEmpty() ? message : loading ? juce::String ("Reading the file") : c.listening() ? "Listening, " + juce::String ((int) c.seconds()) + " seconds" : sound == nullptr ? juce::String ("Nothing heard yet") : busy ? "Heard " + juce::String ((int) ((double) sound->size() / 2 / rate)) + " seconds, working it out" : "Heard " + juce::String ((int) ((double) sound->size() / 2 / rate)) + " seconds" + (shown.settled ? ", settled" : ", a longer part would be safer");
    write (state, juce::Rectangle<int> (ear.getRight() + 12, ear.getY(), file.getX() - ear.getRight() - 24, ear.getHeight()), left, 13, message.isNotEmpty() ? Skin::glass (0) : Skin::muted);

    const auto area = graph();
    const auto x = [&] (double db) { return area.getX() + (float) ((db + 60) / 60) * area.getWidth(); };
    for (int d = -48; d < 0; d += 12)
    {
        g.setColour (Skin::rim.withAlpha (0.6f));
        g.fillRect (x (d), area.getY(), 1.0f, area.getHeight() - 22);
        write (juce::String (d), juce::Rectangle<float> (x (d) - 20, area.getBottom() - 18, 40, 16).toNearestInt(), juce::Justification::centred, 12, Skin::muted);
    }
    auto words = getLocalBounds().withTrimmedRight (side).reduced (24, 10).removeFromBottom (54);
    juce::String text;
    if (! ready)
    {
        text = processor.pick ("source") != CompressorProcessor::own ? "Smart needs the compressor to listen to this track. Change \"Listens to\" on the Sidechain page." : ! fits() ? "This style turns quiet parts up instead of loud parts down. Choose another style first." : c.listening() ? "Listening. Play the loudest part." : sound != nullptr ? "Working it out" : loading ? "Reading the file" : "Play the loudest part and press Listen";
        g.setColour (Skin::muted);
        g.setFont (Skin::font (20, Skin::light));
        g.drawFittedText (text, area.toNearestInt().reduced (30), juce::Justification::centred, 3);
        g.setFont (Skin::font (13));
        g.drawFittedText ("Smart does not guess what instrument this is and does not judge it. It only measures how loud the sound is and how spiky.", words, juce::Justification::topLeft, 3, 1.0f);
        return;
    }
    const auto smooth = [] (std::array<float, Proposal::bins> v)
    {
        for (int k = 0; k < 2; ++k)
        {
            const auto o = v;
            for (int i = 0; i < Proposal::bins; ++i)
            {
                float sum = 0;
                for (int d = -2; d <= 2; ++d) sum += i + d >= 0 && i + d < Proposal::bins ? o[(size_t) (i + d)] : 0;
                v[(size_t) i] = sum / 5;
            }
        }
        return v;
    };
    const auto before = smooth (shown.before), after = smooth (shown.after);
    const float tallest = juce::jmax (0.001f, *std::max_element (before.begin(), before.end()), *std::max_element (after.begin(), after.end())), base = area.getBottom() - 24, high = area.getHeight() - 90;
    const float each = area.getWidth() / Proposal::bins;
    const double threshold = juce::jlimit (-60.0, 0.0, shown.threshold);
    juce::Path line2;
    for (int i = 0; i < Proposal::bins; ++i)
    {
        const double d = -60 + 0.5 * i;
        const float tall = before[(size_t) i] / tallest * high;
        const double cut = knee (d + 0.25 - threshold, shown.knee) * (1 - 1 / shown.ratio);
        g.setColour (cut > 0.5 ? Skin::glass (0) : Skin::glass (3).withAlpha (0.55f));
        g.fillRect (x (d) + 0.5f, base - tall, each - 1, tall);
        const juce::Point<float> at (x (d + 0.25), base - after[(size_t) i] / tallest * high);
        i == 0 ? line2.startNewSubPath (at) : line2.lineTo (at);
    }
    g.setColour (Skin::ivory);
    g.strokePath (line2, juce::PathStrokeType (2, juce::PathStrokeType::curved));
    const float dashes[] { 4, 4 };
    g.setColour (Skin::glass (0));
    g.drawDashedLine ({ x (threshold), area.getY() + 14, x (threshold), base }, dashes, 2, 1.5f);
    const bool early = threshold < -44;
    write ("Threshold " + juce::String (shown.threshold, 1) + " dB", juce::Rectangle<float> (early ? x (threshold) + 8 : x (threshold) - 208, area.getY() + 6, 200, 16).toNearestInt(), early ? left : right, 12, Skin::glass (0));
    g.setColour (Skin::ivory);
    g.fillRect (x (shown.loud), area.getY() + 30, 1.0f, base - area.getY() - 30);
    const bool late = shown.loud > -11;
    const auto tag = juce::Rectangle<float> (late ? x (shown.loud) - 108 : x (shown.loud) + 7, area.getY() + 26, 101, 16).toNearestInt();
    g.setColour (Skin::night);
    g.fillRect (tag);
    write ("The loudest 5 %", tag, late ? right : left, 12, Skin::ivory);

    const int percent = juce::roundToInt (shown.busy * 100);
    text = "It works on " + juce::String (percent) + " % of the sound. ";
    if (manual || std::abs (shown.reached - wish.amount) > 0.3) text = "The loudest parts lose " + juce::String (shown.reached, 1) + " dB. " + text;
    text << (percent > 60 ? "That is most of it: this sound is already even, so asking for less will keep more life." : percent < 12 ? "Only the peaks are touched, the rest stays as it is." : percent > 40 ? "About half of the sound is worked on, which you will hear." : "The body of the sound stays mostly alone.");
    text << " The bars show how often each level occurs, the white line how it will be afterwards.";
    g.setColour (percent > 60 ? Skin::glass (2) : Skin::muted);
    g.setFont (Skin::font (13));
    g.drawFittedText (text, words, juce::Justification::topLeft, 3, 1.0f);
}
