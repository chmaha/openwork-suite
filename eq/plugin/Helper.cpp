#include "Helper.h"
#include "Styles.h"
#include <juce_audio_formats/juce_audio_formats.h>

using namespace openwork::eq;
using openwork::Listen;
using P = EqProcessor;

static juce::var list (const Listen::Curve& c)
{
    juce::Array<juce::var> a;
    for (float x : c) a.add (std::round (x * 100) / 100.0);
    return a;
}

static bool take (const juce::var& v, Listen::Curve& c)
{
    const auto* a = v.getArray();
    if (a == nullptr || a->size() != Listen::points) return false;
    for (int i = 0; i < Listen::points; ++i)
    {
        const double x = (*a)[i];
        if (! std::isfinite (x)) return false;
        c[(size_t) i] = (float) juce::jlimit (-300.0, 100.0, x);
    }
    return true;
}

Helper::Helper (EqProcessor& p, Graph& g, Skin& skin) : processor (p), graph (g)
{
    for (auto* b : { &listen, &menu, &tabs[0], &tabs[1], &tabs[2], &tabs[3], &change, &done, &stop }) addAndMakeVisible (*b);
    for (auto* b : { &gentle, &moving, &hear, &cut, &skip, &cutAll, &skipAll, &ringing, &low, &high, &earlier, &later }) addChildComponent (*b);
    for (auto* b : { &gentle, &moving, &hear, &cut, &skip, &cutAll, &skipAll, &ringing, &low, &high, &change, &tabs[0], &tabs[1], &tabs[2], &tabs[3] }) b->setColour (juce::TextButton::buttonOnColourId, Skin::glass (6));
    for (auto* b : { &listen, &done }) b->setColour (juce::TextButton::buttonOnColourId, Skin::glass (6));
    for (auto* b : { &gentle, &ringing }) b->setToggleState (true, juce::dontSendNotification);
    for (auto* b : { &gentle, &moving, &ringing, &low, &high, &change, &hear }) b->setClickingTogglesState (true);
    gentle.setTooltip ("Corrects only what lies outside the shaded range, and leaves the rest of the character alone");
    moving.setTooltip ("Cuts act only when that part gets loud, and boosts step back when it does");
    cutAll.setTooltip ("Cuts every peak in the list, also those that look like held notes. Click again to take it back");
    skipAll.setTooltip ("Leaves every peak as it is. Click again to take it back");
    ringing.setTooltip ("Cuts only while the resonance sounds");
    change.setTooltip ("Plays what the EQ adds or takes away, your own bands included");
    listen.setTooltip ("Play a typical part, and stop when you like");
    const auto dial = [this, &skin] (Dial& d, juce::Label& l, const char* name, double from, double to, double step, double start)
    {
        d.setLookAndFeel (&skin);
        d.setRange (from, to, step);
        d.setValue (start, juce::dontSendNotification);
        d.setDoubleClickReturnValue (true, start);
        d.setTitle (name);
        d.setColour (juce::Slider::rotarySliderFillColourId, Skin::glass (6));
        d.onValueChange = [this] { stale = true; };
        l.setText (name, juce::dontSendNotification);
        l.setJustificationType (juce::Justification::centred);
        l.setFont (Skin::font (13));
        l.setColour (juce::Label::textColourId, Skin::muted);
        addChildComponent (d);
        addChildComponent (l);
    };
    dial (strength, strengthName, "Amount", -100, 100, 1, 100);
    dial (most, mostName, "Most bands", 1, 8, 1, 4);
    dial (tilt, tiltName, "Tilt", -6, 3, 0.1, -1.5);
    strength.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v)) + " %"; };
    most.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v)); };
    tilt.textFromValueFunction = [] (double v) { return juce::String (v, 1) + " dB/oct"; };
    for (auto* d : { &strength, &most, &tilt }) d->updateText();
    strength.setTooltip ("Below zero it does the opposite");
    listen.onClick = [this] { if (busy) listenNow (false); else { toSide = both = false; listenNow (true); } };
    menu.onClick = [this] { targets(); };
    for (int i = 0; i < 4; ++i) tabs[i].onClick = [this, i] { turnTo ((Task) i); };
    for (auto* b : { &gentle, &moving, &ringing }) b->onClick = [this] { refresh(); };
    low.onClick = [this] { lowOn = low.getToggleState(); refresh(); };
    high.onClick = [this] { highOn = high.getToggleState(); refresh(); };
    hear.onClick = [this] { refresh(); };
    cut.onClick = [this] { judge (pick, found[(size_t) pick].state == 1 ? 0 : 1); };
    skip.onClick = [this] { judge (pick, found[(size_t) pick].state == 2 ? 0 : 2); };
    cutAll.onClick = [this] { judgeAll (every (1) ? 0 : 1); };
    skipAll.onClick = [this] { judgeAll (every (2) ? 0 : 2); };
    earlier.onClick = [this] { pick = juce::jmax (0, pick - 1); refresh(); };
    later.onClick = [this] { pick = juce::jmin ((int) found.size() - 1, pick + 1); refresh(); };
    change.onClick = [this] { processor.onlyChange = change.getToggleState(); };
    done.onClick = [this] { keep(); };
    stop.onClick = [this] { cancel(); };
    graph.boundMoved = [this] (bool lower, double hz)
    {
        if (lower) lowest = juce::jlimit (20.0, highest / 2, hz);
        else highest = juce::jlimit (lowest * 2, 20000.0, hz);
        stale = true;
    };
    graph.marked = [this] (int i) { pick = i; refresh(); };
    recall();
}

Helper::~Helper()
{
    for (auto* d : { &strength, &most, &tilt }) d->setLookAndFeel (nullptr);
    quit = true;
    pool.removeAllJobs (true, 10000);
    leave();
    graph.boundMoved = nullptr;
    graph.marked = nullptr;
}

// Opening and closing

void Helper::open()
{
    shown = true;
    setVisible (true);
    refresh();
}

void Helper::leave()
{
    if (busy) listenNow (false);
    shown = false;
    withdraw();
    processor.probe = 0;
    processor.onlyChange = false;
    change.setToggleState (false, juce::dontSendNotification);
    hear.setToggleState (false, juce::dontSendNotification);
    setVisible (false);
    graph.overlay ({});
}

void Helper::turnTo (Task t)
{
    task = t;
    hear.setToggleState (false, juce::dontSendNotification);
    refresh();
}

// Listening

void Helper::listenNow (bool on)
{
    if (on == busy) return;
    busy = on;
    if (on)
    {
        withdraw();
        ear.begin (processor.getSampleRate() > 0 ? processor.getSampleRate() : 48000);
        beside.begin (processor.getSampleRate() > 0 ? processor.getSampleRate() : 48000);
        at = (toSide ? processor.outside : processor.before).written();
        progress = seconds = 0;
        message = {};
    }
    else if (! ear.ready()) message = "Too short, or silent. Play something and try again";
    else if (toSide) took ("Sidechain", { ear.curve() }, {});
    else
    {
        curve = ear.curve();
        wideness = ear.width();
        lean = ear.lean();
        any = true;
        found.clear();
        for (const auto& r : rings (ear)) found.push_back ({ r, 0 });
        pick = 0;
        limits = ends (curve);
        lowOn = highOn = false;
        if (both && beside.ready()) took ("Sidechain", { beside.curve() }, {});
        else if (both) message = "The sidechain was too short, or silent. Only your sound was measured";
        store();
    }
    refresh();
}

void Helper::advance()
{
    if (! shown) return;
    collect();
    if (busy)
    {
        const auto& tap = toSide ? processor.outside : processor.before;
        const int end = tap.written();
        int count = (end - at) & 0x3fffffff;
        if (count > Tap::size - 2048) count = Tap::size - 2048;
        mids.resize ((size_t) count);
        sides.resize ((size_t) count);
        for (int i = 0; i < count; ++i)
        {
            mids[(size_t) i] = tap.at (end - count + i);
            sides[(size_t) i] = toSide ? 0 : processor.beforeWide.at (end - count + i);
        }
        ear.add (mids.data(), sides.data(), count);
        if (both)
        {
            const int last = processor.outside.written();
            for (int i = 0; i < count; ++i) { mids[(size_t) i] = processor.outside.at (last - count + i); sides[(size_t) i] = 0; }
            beside.add (mids.data(), sides.data(), count);
        }
        at = end;
        seconds = ear.seconds();
        progress = ear.progress();
        if (ear.ready() && ! toSide) curve = ear.curve();
        refresh();
        return;
    }
    std::vector<Band> now;
    for (int i = 0; i < maxBands; ++i)
        if (! processor.attempting (i)) now.push_back (processor.band (i));
    if (stale || now != before) refresh();
}

// Targets

bool Helper::aimed() const { return task == match; }

Target Helper::goal() const
{
    if (aim == "Pink noise") return line (0);
    if (aim == "Straight tilt") return line (tilt.getValue());
    for (const auto& s : styles)
        if (aim == s.name) return like (s);
    return custom;
}

void Helper::choose (const juce::String& name)
{
    aim = name;
    store();
    refresh();
}

void Helper::took (const juce::String& name, const std::vector<Listen::Curve>& all, const std::vector<Listen::Curve>& widths)
{
    custom = average (all);
    custom.wide = false;
    custom.width = {};
    int count = 0;
    for (const auto& w : widths)
        if (hasSides (w))
        {
            ++count;
            for (size_t i = 0; i < w.size(); ++i) custom.width[i] += (w[i] - custom.width[i]) / (float) count;
        }
    custom.wide = count > 0;
    choose (name);
}

void Helper::drop (const juce::StringArray& all)
{
    if (aim != names.joinIntoString (", ") && ! aim.endsWith (" files")) { files.clear(); fileWidths.clear(); names.clear(); }
    for (const auto& f : all)
        if (readable (f)) read (juce::File (f));
    refresh();
}

void Helper::read (const juce::File& file)
{
    ++pending;
    message = {};
    pool.addJob ([this, file]
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        Listen::Curve c {}, wide {};
        bool good = false;
        if (const std::unique_ptr<juce::AudioFormatReader> in (formats.createReaderFor (file)); in != nullptr && in->numChannels > 0)
        {
            Listen l;
            l.begin (in->sampleRate);
            juce::AudioBuffer<float> b (2, 16384);
            for (juce::int64 from = 0; from < in->lengthInSamples && ! quit; from += b.getNumSamples())
            {
                const int n = (int) std::min<juce::int64> (b.getNumSamples(), in->lengthInSamples - from);
                in->read (&b, 0, n, from, true, true);
                if (in->numChannels == 1) b.copyFrom (1, 0, b, 0, 0, n);
                for (int i = 0; i < n; ++i)
                {
                    const float x = b.getSample (0, i), y = b.getSample (1, i);
                    b.setSample (0, i, (x + y) / 2);
                    b.setSample (1, i, (x - y) / 2);
                }
                l.add (b.getReadPointer (0), b.getReadPointer (1), n);
            }
            good = l.ready();
            if (good) { c = l.curve(); wide = l.width(); }
        }
        const std::lock_guard lock (desk);
        finished.push_back ({ file.getFileNameWithoutExtension(), c, wide, good });
    });
}

void Helper::collect()
{
    std::vector<Finished> all;
    {
        const std::lock_guard lock (desk);
        all.swap (finished);
    }
    for (const auto& f : all)
    {
        --pending;
        if (! f.good) message = "Could not use " + f.name;
        else
        {
            files.push_back (f.curve);
            fileWidths.push_back (f.width);
            names.add (f.name);
            took (files.size() == 1 ? f.name : juce::String (files.size()) + " files", files, fileWidths);
        }
        refresh();
    }
}

void Helper::saveTarget()
{
    chooser = std::make_unique<juce::FileChooser> ("Save target", folder().getChildFile (juce::File::createLegalFileName (aim) + ".openworktarget"), "*.openworktarget");
    folder().createDirectory();
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [t = custom] (const juce::FileChooser& c)
    {
        if (c.getResult() == juce::File()) return;
        auto* o = new juce::DynamicObject();
        o->setProperty ("level", list (t.level));
        o->setProperty ("spread", list (t.spread));
        if (t.wide) o->setProperty ("width", list (t.width));
        c.getResult().withFileExtension ("openworktarget").replaceWithText (juce::JSON::toString (juce::var (o), true));
    });
}

void Helper::targets()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&getLookAndFeel());
    const juce::Component::SafePointer<Helper> me (this);
    const auto item = [&] (juce::PopupMenu& to, const juce::String& name) { to.addItem (name, true, aim == name, [me, name] { if (me != nullptr) me->choose (name); }); };
    juce::String group;
    for (const auto& s : styles)
    {
        if (group != s.group) m.addSectionHeader (group = s.group);
        item (m, s.name);
    }
    m.addSectionHeader ("Your own");
    m.addItem ("Audio files...", [me]
    {
        if (me == nullptr) return;
        me->chooser = std::make_unique<juce::FileChooser> ("Choose recordings to match", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
        me->chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems, [me] (const juce::FileChooser& c)
        {
            if (me == nullptr || c.getResults().isEmpty()) return;
            me->files.clear();
            me->fileWidths.clear();
            me->names.clear();
            for (const auto& f : c.getResults()) me->read (f);
            me->refresh();
        });
    });
    m.addItem ("Listen to the sidechain", ! busy, false, [me] { if (me != nullptr) { me->toSide = true; me->both = false; me->listenNow (true); } });
    m.addItem ("Listen to my sound and the sidechain together", ! busy, false, [me] { if (me != nullptr) me->listenToBoth(); });
    m.addItem ("Use what I just listened to", any, false, [me] { if (me != nullptr) me->took ("What I listened to", { me->curve }, { me->wideness }); });
    juce::PopupMenu saved;
    for (const auto& f : folder().findChildFiles (juce::File::findFiles, false, "*.openworktarget"))
        saved.addItem (f.getFileNameWithoutExtension(), [me, f]
        {
            const auto v = juce::JSON::parse (f);
            Target t;
            if (me == nullptr) return;
            if (! take (v["level"], t.level) || ! take (v["spread"], t.spread)) me->message = "Could not read this target";
            else
            {
                for (auto& x : t.spread) x = std::max (x, 0.5f);
                t.wide = take (v["width"], t.width);
                me->custom = t;
                me->choose (f.getFileNameWithoutExtension());
            }
            me->refresh();
        });
    m.addSubMenu ("Saved targets", saved, saved.getNumItems() > 0);
    const bool mine = aim != "Pink noise" && aim != "Straight tilt" && std::none_of (styles.begin(), styles.end(), [this] (const Style& s) { return aim == s.name; });
    m.addItem ("Save this target...", mine, false, [me] { if (me != nullptr) me->saveTarget(); });
    m.addSectionHeader ("Plain lines");
    item (m, "Pink noise");
    item (m, "Straight tilt");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (menu));
}

// Results

void Helper::judge (int i, int verdict)
{
    if (! juce::isPositiveAndBelow (i, (int) found.size())) return;
    pick = i;
    found[(size_t) i].state = verdict;
    store();
    refresh();
}

void Helper::judgeAll (int verdict)
{
    for (auto& f : found) f.state = verdict;
    store();
    refresh();
}

void Helper::withdraw()
{
    for (int i = 0; i < maxBands; ++i)
        if (std::exchange (lent[(size_t) i], false)) processor.attempt (i, nullptr);
}

void Helper::place()
{
    int next = maxBands;
    std::array<bool, maxBands> now {};
    for (const auto& b : offered)
    {
        do --next; while (next >= 0 && processor.value (next, P::on) > 0.5f);
        if (next < 0) break;
        processor.attempt (next, &b);
        now[(size_t) next] = true;
    }
    for (int i = 0; i < maxBands; ++i)
        if (lent[(size_t) i] && ! now[(size_t) i]) processor.attempt (i, nullptr);
    lent = now;
}

void Helper::keep()
{
    if (offered.empty()) return;
    const auto bands = std::exchange (offered, {});
    withdraw();
    std::erase_if (found, [] (const Found& f) { return f.state == 1; });
    lowOn = highOn = false;
    if (const auto made = graph.adopt (bands); ! made.empty()) graph.choose (made.front());
    store();
    refresh();
}

void Helper::cancel()
{
    if (busy) busy = toSide = both = false;
    withdraw();
    offered.clear();
    found.clear();
    any = false;
    message = {};
    store();
    refresh();
}

void Helper::refresh()
{
    if (! shown) return;
    stale = false;
    before.clear();
    std::vector<Band> present, placed;
    for (int i = 0; i < maxBands; ++i)
        if (! processor.attempting (i))
        {
            before.push_back (processor.band (i));
            const auto& b = before.back();
            if (b.on && b.place == Place::stereo) present.push_back (b);
            placed.push_back (b);
        }
    const auto t = goal();
    pick = juce::jlimit (0, juce::jmax (0, (int) found.size() - 1), pick);
    offered.clear();
    if (any && ! busy)
    {
        if (task == match) offered = openwork::eq::match (curve, t, { strength.getValue() / 100, lowest, highest, (int) most.getValue(), gentle.getToggleState(), moving.getToggleState() }, present, processor.getSampleRate() > 0 ? processor.getSampleRate() : 48000);
        if (task == width) offered = widen (wideness, curve, t, strength.getValue() / 100, placed, processor.getSampleRate() > 0 ? processor.getSampleRate() : 48000);
        if (task == resonances)
            for (const auto& f : found)
                if (f.state == 1) offered.push_back (still (f.ring, ringing.getToggleState()));
        if (task == cuts)
        {
            if (lowOn && limits.low > 0) offered.push_back (edge (true, limits.low));
            if (highOn && limits.high > 0) offered.push_back (edge (false, limits.high));
        }
    }
    place();

    // Curves on the graph

    Overlay o;
    o.on = true;
    o.heardAny = any || (busy && ! toSide && ear.ready());
    o.band = task == match;
    o.level = t.level;
    o.spread = t.spread;
    if (o.heardAny)
    {
        double shift = 0;
        if (task == match) shift = offset (curve, t, lowest, highest);
        else for (size_t i = 56; i < 112; ++i) shift += curve[i] / 56.0;
        for (size_t i = 0; i < curve.size(); ++i) o.heard[i] = curve[i] - (float) shift;
    }
    if (task == width)
    {
        o.level = o.heard = {};
        o.heardAny = o.heardAny && ! busy && t.wide;
        o.band = t.wide;
        double middle = 0;
        for (size_t i = 34; i < 134; ++i) middle += t.width[i] / 100.0;
        for (size_t i = 0; i < o.level.size(); ++i)
        {
            o.level[i] = t.wide ? t.width[i] - (float) middle : 0;
            o.heard[i] = wideness[i] - (float) middle;
            o.spread[i] = 0.2f;
        }
    }
    if (task == match) { o.low = lowest; o.high = highest; }
    if (task == resonances && ! busy)
    {
        for (const auto& f : found)
        {
            const int i = juce::jlimit (0, Listen::points - 1, juce::roundToInt (16.8 * std::log2 (f.ring.hz / 20)));
            o.marks.push_back ({ f.ring.hz, o.heard[(size_t) i] + (float) f.ring.over / 2, f.state, f.ring.note });
        }
        o.pick = found.empty() ? -1 : pick;
    }
    if (task == cuts && any && ! busy) { o.lowCut = limits.low; o.highCut = limits.high; o.lowOn = lowOn; o.highOn = highOn; }
    graph.overlay (std::move (o));

    // Buttons

    const bool ringTab = task == resonances && any && ! busy && ! found.empty();
    listen.setButtonText (busy ? "Stop" : any ? "Listen again" : "Listen");
    listen.setToggleState (busy || ! any, juce::dontSendNotification);
    menu.setButtonText (pending > 0 ? "Reading..." : aim);
    for (int i = 0; i < 4; ++i) tabs[i].setToggleState (task == i, juce::dontSendNotification);
    for (auto* c : std::initializer_list<juce::Component*> { &most, &mostName, &gentle, &moving }) c->setVisible (task == match);
    for (auto* c : std::initializer_list<juce::Component*> { &strength, &strengthName }) c->setVisible (task == match || task == width);
    for (auto* c : std::initializer_list<juce::Component*> { &tilt, &tiltName }) c->setVisible (task == match && aim == "Straight tilt");
    for (auto* c : std::initializer_list<juce::Component*> { &hear, &cut, &skip, &ringing, &earlier, &later }) c->setVisible (ringTab);
    for (auto* c : { &cutAll, &skipAll }) c->setVisible (ringTab && found.size() > 1);
    low.setVisible (task == cuts && any && ! busy && limits.low > 0);
    high.setVisible (task == cuts && any && ! busy && limits.high > 0);
    low.setButtonText ("Low cut at " + juce::String (juce::roundToInt (limits.low)) + " Hz");
    high.setButtonText ("High cut at " + juce::String (limits.high / 1000, 1) + " kHz");
    low.setToggleState (lowOn, juce::dontSendNotification);
    high.setToggleState (highOn, juce::dontSendNotification);
    if (ringTab)
    {
        cut.setToggleState (found[(size_t) pick].state == 1, juce::dontSendNotification);
        skip.setToggleState (found[(size_t) pick].state == 2, juce::dontSendNotification);
        cutAll.setToggleState (every (1), juce::dontSendNotification);
        skipAll.setToggleState (every (2), juce::dontSendNotification);
        earlier.setEnabled (pick > 0);
        later.setEnabled (pick < (int) found.size() - 1);
    }
    processor.probe = ringTab && hear.getToggleState() ? (float) found[(size_t) pick].ring.hz : 0.0f;
    done.setEnabled (! offered.empty());
    done.setToggleState (! offered.empty(), juce::dontSendNotification);
    repaint();
}

// Kept with the session

void Helper::store() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("target", aim);
    o->setProperty ("level", list (custom.level));
    o->setProperty ("spread", list (custom.spread));
    if (custom.wide) o->setProperty ("width", list (custom.width));
    if (any)
    {
        o->setProperty ("heard", list (curve));
        o->setProperty ("sides", list (wideness));
        o->setProperty ("lean", lean);
        o->setProperty ("seconds", seconds);
        o->setProperty ("progress", progress);
        o->setProperty ("low", limits.low);
        o->setProperty ("high", limits.high);
        juce::Array<juce::var> all;
        for (const auto& f : found)
        {
            auto* r = new juce::DynamicObject();
            r->setProperty ("hz", f.ring.hz);
            r->setProperty ("q", f.ring.q);
            r->setProperty ("over", f.ring.over);
            r->setProperty ("note", f.ring.note);
            r->setProperty ("state", f.state);
            all.add (juce::var (r));
        }
        o->setProperty ("rings", all);
    }
    processor.tree.state.setProperty ("view_smart", juce::JSON::toString (juce::var (o), true), nullptr);
}

void Helper::recall()
{
    const auto v = juce::JSON::parse (processor.tree.state.getProperty ("view_smart").toString());
    if (! v.isObject()) return;
    const bool own = take (v["level"], custom.level) && take (v["spread"], custom.spread);
    for (auto& x : custom.spread) x = std::max (x, 0.5f);
    custom.wide = take (v["width"], custom.width);
    const auto name = v["target"].toString();
    if (name == "Pink noise" || name == "Straight tilt" || own || std::any_of (styles.begin(), styles.end(), [&] (const Style& s) { return name == s.name; })) aim = name;
    any = take (v["heard"], curve);
    if (! any) return;
    if (! take (v["sides"], wideness)) wideness.fill (-60);
    lean = juce::jlimit (-60.0, 60.0, (double) v["lean"]);
    seconds = v["seconds"];
    progress = v["progress"];
    limits = { juce::jlimit (0.0, 2000.0, (double) v["low"]), juce::jlimit (0.0, 20000.0, (double) v["high"]) };
    if (const auto* all = v["rings"].getArray())
        for (const auto& r : *all)
            if (const double hz = r["hz"]; hz > 20 && hz < 20000 && found.size() < 16) found.push_back ({ { hz, juce::jlimit (1.0, 40.0, (double) r["q"]), juce::jlimit (0.0, 40.0, (double) r["over"]), r["note"] }, (int) r["state"] });
}

// Looks

void Helper::resized()
{
    auto d = getLocalBounds().reduced (18, 14);
    auto a = d.removeFromLeft (166);
    a.removeFromTop (22);
    listen.setBounds (a.removeFromTop (32).withWidth (112));
    d.removeFromLeft (24);
    auto b = d.removeFromLeft (196);
    b.removeFromTop (22);
    menu.setBounds (b.removeFromTop (32));
    d.removeFromLeft (24);
    auto end = d.removeFromRight (176);
    end.removeFromTop (22);
    change.setBounds (end.removeFromTop (32));
    end.removeFromTop (7);
    auto low2 = end.removeFromTop (32);
    done.setBounds (low2.removeFromLeft (84));
    low2.removeFromLeft (8);
    stop.setBounds (low2);
    d.removeFromRight (24);
    auto top = d.removeFromTop (30);
    for (auto [t, wide] : { std::pair { &tabs[0], 78 }, std::pair { &tabs[1], 104 }, std::pair { &tabs[2], 68 }, std::pair { &tabs[3], 68 } }) { t->setBounds (top.removeFromLeft (wide)); top.removeFromLeft (6); }
    skipAll.setBounds (top.removeFromRight (84));
    top.removeFromRight (6);
    cutAll.setBounds (top.removeFromRight (74));
    d.removeFromTop (8);
    auto knobs = d;
    for (auto [k, name] : { std::pair { &strength, &strengthName }, std::pair { &most, &mostName }, std::pair { &tilt, &tiltName } })
    {
        auto r = k == &tilt ? d.withLeft (d.getRight() - 84) : knobs.removeFromLeft (84);
        name->setBounds (r.removeFromTop (16));
        k->setBounds (r);
    }
    knobs.removeFromLeft (14);
    auto row = knobs.removeFromTop (46).removeFromBottom (30);
    gentle.setBounds (row.removeFromLeft (164));
    row.removeFromLeft (6);
    moving.setBounds (row.removeFromLeft (116));
    auto line2 = d.removeFromTop (32);
    auto cutsRow = line2;
    earlier.setBounds (line2.removeFromLeft (28));
    line2.removeFromLeft (96);
    later.setBounds (line2.removeFromLeft (28));
    line2.removeFromLeft (12);
    for (auto [t, wide] : { std::pair { &hear, 70 }, std::pair { &cut, 64 }, std::pair { &skip, 74 }, std::pair { &ringing, 138 } }) { t->setBounds (line2.removeFromLeft (wide)); line2.removeFromLeft (6); }
    low.setBounds (cutsRow.removeFromLeft (150));
    cutsRow.removeFromLeft (6);
    high.setBounds (cutsRow.removeFromLeft (160));
}

void Helper::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff191b2c), 0, 0, juce::Colour (0xff10121d), 0, (float) getHeight(), false));
    g.fillAll();
    g.setColour (Skin::rim.withAlpha (0.8f));
    g.fillRect (0, 0, getWidth(), 1);
    g.setColour (Skin::rim);
    for (int x : { menu.getX() - 12, menu.getRight() + 12, change.getX() - 12 }) g.fillRect (x, 20, 1, getHeight() - 40);
    const auto text = [&] (const juce::String& s, juce::Rectangle<int> r, juce::Colour c = Skin::muted, int lines = 3)
    {
        g.setColour (c);
        g.setFont (Skin::font (12.5f));
        g.drawFittedText (s, r, juce::Justification::topLeft, lines, 1.0f);
    };
    text ("1   Listen", { 18, 14, 150, 18 });
    text ("2   Target", { menu.getX(), 14, 150, 18 });
    text ("3   Decide", { change.getX(), 14, 150, 18 });

    // Listening

    const auto ring = juce::Rectangle<float> (46, 46).withPosition (20, 78);
    g.setColour (Skin::rim);
    g.drawEllipse (ring, 4);
    const bool settled = progress >= 1;
    juce::Path arc;
    if (busy || any) arc.addCentredArc (ring.getCentreX(), ring.getCentreY(), 23, 23, 0, 0, (float) (juce::MathConstants<double>::twoPi * progress), true);
    g.setColour (settled ? Skin::glass (3) : Skin::glass (0));
    g.strokePath (arc, juce::PathStrokeType (4, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (Skin::ivory);
    g.setFont (Skin::font (12, Skin::bold));
    if (busy || any) g.drawText (juce::String (juce::roundToInt (seconds)) + " s", ring, juce::Justification::centred);
    text (message.isNotEmpty() ? message : busy ? (settled ? "Settled, stop any time" : seconds < 0.5 ? "Waiting for sound" : "Still changing") : any ? (settled ? "Settled. Kept in the session" : "Stopped early, so take it with care") : "Play a typical part", { 78, 80, 108, 46 });

    juce::String about = aim == "Pink noise" ? "The same strength in every octave" : aim == "Straight tilt" ? "A straight line you can tilt" : aim == "Sidechain" ? "Taken from the sidechain input" : names.size() > 1 ? "The average of your files, and how much they differ" : "Drop recordings on the graph to match them";
    for (const auto& s : styles)
        if (aim == s.name) about = s.source;
    text (about, { menu.getX(), 86, menu.getWidth(), 50 });

    // The task

    const auto area = juce::Rectangle<int> (tabs[0].getX(), hear.getBottom() + 8, change.getX() - tabs[0].getX() - 30, 34);
    if (task == match)
    {
        const auto r = juce::Rectangle<int> (gentle.getX(), gentle.getBottom() + 8, (tilt.isVisible() ? tilt.getX() : change.getX() - 24) - gentle.getX() - 6, 34);
        text (busy ? "Listening" : ! any ? "Listen first" : offered.empty() ? "Nothing to correct" : juce::String (offered.size()) + (offered.size() == 1 ? " band" : " bands") + ", from " + juce::String (juce::roundToInt (lowest)) + " Hz to " + juce::String (highest / 1000, 1) + " kHz. Drag the edges on the graph", r, Skin::muted, 2);
    }
    if (task == resonances)
    {
        if (! any || busy) text (busy ? "Listening" : "Listen first", area.withY (hear.getY() + 6));
        else if (found.empty()) text ("No steady resonances found", area.withY (hear.getY() + 6));
        else
        {
            const auto& f = found[(size_t) pick];
            g.setColour (f.state == 1 ? Skin::glass (3) : Skin::ivory);
            g.setFont (Skin::font (13.5f, Skin::bold));
            g.drawText (juce::String (pick + 1) + " / " + juce::String (found.size()) + "   " + juce::String (juce::roundToInt (f.ring.hz)) + " Hz", juce::Rectangle<int> (earlier.getRight(), earlier.getY(), later.getX() - earlier.getRight(), 32), juce::Justification::centred);
            text (juce::String (f.ring.over, 1) + " dB above its surroundings. " + (f.ring.note ? "Thin as a single tone: probably a held note or hum, not a resonance" : "Steady and wider than a note"), area, Skin::muted, 2);
        }
    }
    if (task == width)
    {
        const auto r = juce::Rectangle<int> (gentle.getX(), gentle.getY() - 4, change.getX() - 40 - gentle.getX(), 76);
        const auto side = std::abs (lean) < 0.1 ? juce::String ("Left and right are equally loud.") : juce::String (lean > 0 ? "Left" : "Right") + " is " + juce::String (std::abs (lean), 1) + " dB louder. That is only shown, not changed.";
        text (busy ? "Listening" : ! any ? "Listen first" : ! goal().wide ? "Width needs a stereo recording of your own as target. Drop one on the graph" : ! hasSides (wideness) ? "Your sound is mono, so there are no sides to change" : (offered.empty() ? juce::String ("The width already fits. ") : juce::String (offered.size()) + (offered.size() == 1 ? " band" : " bands") + " on the sides only. ") + side, r, Skin::muted, 4);
    }
    if (task == cuts) text (! any || busy ? (busy ? "Listening" : "Listen first") : limits.low <= 0 && limits.high <= 0 ? "Your sound fills the whole range, so no cut is needed" : "Placed where your sound ends. Nothing is cut until you switch it on", any && ! busy && (limits.low > 0 || limits.high > 0) ? area : area.withY (hear.getY() + 6));
    text ("Becomes normal bands. One undo removes them", { change.getX(), done.getBottom() + 7, 176, 34 }, Skin::muted, 2);
}
