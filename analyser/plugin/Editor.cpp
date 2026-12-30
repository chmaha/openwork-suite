#include "Editor.h"

using namespace openwork::analyser;

const std::array<Layout, 7>& AnalyserEditor::ready()
{
    static const std::array<Layout, 7> all {{
        { "Overview", AnalyserProcessor::start },
        { "Mastering", "h(v(loud:660,check:340):320,v(spec:620,h(bit:500,corr:500):380):420,v(gonio:450,phase:120,h(true:450,k:550):430):260)" },
        { "Stereo image", "v(h(gonio:340,wheel:330,field:330):620,h(v(phase:320,corr:680):430,check:240,osc:330):380)" },
        { "Old school", "v(h(vu:500,needle:500):520,h(k:250,osc:450,tune:300):480)" },
        { "Tuning and tone", "h(tune:380,v(spec:500,gram:500):620)" },
        { "Visual", "h(sight:760,v(loud:500,gonio:500):240)" },
        { "Everything", "v(h(loud:240,spec:340,gram:240,gonio:180):400,h(vu:190,needle:190,k:110,true:110,bit:135,tune:130,check:135):270,h(v(phase:350,corr:650):240,wheel:160,field:180,osc:220,sight:200):330)" } }};
    return all;
}

AnalyserEditor::AnalyserEditor (AnalyserProcessor& p)
    : Frame (p, "Seventeen meters, scopes and pictures in one window. It never changes the sound", {}, {}, false, false), board (p), processor (p)
{
    levels.setVisible (false);
    notes.setVisible (false);
    add (board);
    for (auto* t : { &earlier, &later, &layouts, &freeze, &restart, &modules, &paper }) addAndMakeVisible (t);
    freeze.setColour (juce::TextButton::buttonOnColourId, Skin::glass (1));
    freeze.setTooltip ("Stop every picture at the same moment. The numbers go on in the background");
    restart.setTooltip ("Clear the numbers, peaks and histories and start again");
    modules.setTooltip ("Show or hide modules. Hidden ones use no processor time");
    paper.setTooltip ("Make a report as PDF, web page or plain text, of what was played or of whole files");
    paper.onClick = [this] { juce::PopupMenu m; m.setLookAndFeel (&skin); press.offer (m); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (paper)); };
    press.tell = [this] (const juce::String& s) { board.say (s); };
    layouts.setTooltip ("Ready-made layouts and your own");
    earlier.onClick = [this] { step (-1); };
    later.onClick = [this] { step (1); };
    freeze.onClick = [&p] { p.frozen = ! p.frozen; };
    restart.onClick = [&p] { p.restartMeters(); };
    layouts.onClick = [this] { layoutMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (layouts)); };
    modules.onClick = [this] { moduleMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (modules)); };
    speakers()->offer ({ [] { return juce::String ("Stereo modules show"); }, [] { return true; }, [&p] { return p.view ("focus", 0); }, [] { return 0; }, nullptr, [&p] (int g) { p.show ("focus", g); }, [] (int) {}, [] (int) {},
                         "Loudness, True Peak and K-Meter show every speaker. The needles, spectra, scopes and the picture show all speakers mixed to stereo, without the LFE, or only the group chosen here. The Bit Meter reads the first two channels.",
                         false, true, true });
    bare = loose = true;
    begin (1360, 820, 760, 460);
    startTimerHz (30);
}

std::vector<Layout> AnalyserEditor::own() const
{
    std::vector<Layout> all;
    for (const auto& line : juce::StringArray::fromLines (store::Settings ("Analyser").get ("layouts")))
        if (const auto name = line.upToFirstOccurrenceOf ("|", false, false); name.isNotEmpty()) all.push_back ({ name, line.fromFirstOccurrenceOf ("|", false, false) });
    return all;
}

void AnalyserEditor::load (const Layout& l)
{
    if (board.filled() >= 0) board.fill (-1);
    processor.keep (Plan::read (l.plan.toStdString()));
    processor.called (l.name);
    follow();
}

Paperwork AnalyserEditor::report (std::vector<Piece> pieces, const juce::String& title) const
{
    Paperwork r;
    r.title = title;
    r.pieces = std::move (pieces);
    r.maker = "Openwork Analyser";
    r.compares = false;
    return r;
}

void AnalyserEditor::step (int by)
{
    std::vector<Layout> all (ready().begin(), ready().end());
    for (const auto& l : own()) all.push_back (l);
    int at = 0;
    for (size_t i = 0; i < all.size(); ++i) if (all[i].name == processor.layoutName()) at = (int) i;
    load (all[(size_t) ((at + by + (int) all.size()) % (int) all.size())]);
}

void AnalyserEditor::save (juce::String name)
{
    name = name.removeCharacters ("|\r\n").trim().substring (0, 40);
    for (const auto& l : ready()) if (l.name == name) name << " (own)";
    if (name.isEmpty()) return;
    auto all = own();
    const auto text = juce::String (processor.plan().text());
    bool found = false;
    for (auto& l : all) if (l.name == name) { l.plan = text; found = true; }
    if (! found) all.push_back ({ name, text });
    juce::StringArray lines;
    for (const auto& l : all) lines.add (l.name + "|" + l.plan);
    store::Settings ("Analyser").set ("layouts", lines.joinIntoString ("\n"));
    processor.called (name);
}

void AnalyserEditor::forget (const juce::String& name)
{
    juce::StringArray lines;
    for (const auto& l : own()) if (l.name != name) lines.add (l.name + "|" + l.plan);
    store::Settings ("Analyser").set ("layouts", lines.joinIntoString ("\n"));
}

bool AnalyserEditor::changed() const
{
    const auto now = processor.plan();
    for (const auto& l : ready()) if (l.name == processor.layoutName()) return ! (Plan::read (l.plan.toStdString()) == now);
    for (const auto& l : own()) if (l.name == processor.layoutName()) return ! (Plan::read (l.plan.toStdString()) == now);
    return true;
}

juce::PopupMenu AnalyserEditor::layoutMenu()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&skin);
    const auto mine = own();
    const auto now = processor.layoutName();
    for (const auto& l : ready()) m.addItem (l.name, true, l.name == now, [this, l] { load (l); });
    if (! mine.empty()) m.addSectionHeader ("Your own");
    for (const auto& l : mine) m.addItem (l.name, true, l.name == now, [this, l] { load (l); });
    m.addSeparator();
    m.addItem ("Save this layout as...", [this]
    {
        box = std::make_unique<juce::AlertWindow> ("Save this layout", "It is then offered in every session", juce::MessageBoxIconType::NoIcon, this);
        box->setLookAndFeel (&skin);
        box->addTextEditor ("name", {});
        box->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        box->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        box->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<AnalyserEditor> (this)] (int result)
        {
            if (safe == nullptr) return;
            if (result == 1) safe->save (safe->box->getTextEditorContents ("name"));
            safe->box->setVisible (false);
        }));
    });
    if (! mine.empty())
    {
        juce::PopupMenu gone;
        gone.setLookAndFeel (&skin);
        for (const auto& l : mine) gone.addItem (l.name, [this, l] { forget (l.name); });
        m.addSubMenu ("Delete", gone);
    }
    m.addSeparator();
    m.addItem ("Start new ones like this, settings too", [this] { processor.startLikeThis(); });
    m.addItem ("Start new ones as delivered", store::Settings ("Analyser").get ("start").isNotEmpty(), false, [this] { processor.startUsual(); });
    return m;
}

void AnalyserEditor::toggle (int module)
{
    auto p = processor.plan();
    if (p.has (module)) p.hide (module);
    else
    {
        if (board.filled() >= 0) board.fill (-1);
        Plan::Look look;
        look.cells = board.cells();
        p.add (module, look);
    }
    processor.keep (p);
    follow();
}

juce::PopupMenu AnalyserEditor::moduleMenu()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&skin);
    const auto p = processor.plan();
    const auto group = [&] (const char* name, int from, int to)
    {
        m.addSectionHeader (name);
        for (int i = from; i <= to; ++i)
            m.addItem (titles[i], true, p.has (i), [this, i] { toggle (i); moduleMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (modules)); });
    };
    group ("Level", loud, bits);
    m.addColumnBreak();
    group ("Frequency", spectrum, tuner);
    group ("Waveform and picture", scope, sight);
    m.addColumnBreak();
    group ("Stereo", gonio, field);
    return m;
}

bool AnalyserEditor::keyPressed (const juce::KeyPress& k)
{
    if (k.getTextCharacter() == '[') step (-1);
    else if (k.getTextCharacter() == ']') step (1);
    else if (k.getTextCharacter() == 'f') processor.frozen = ! processor.frozen;
    else if (k == juce::KeyPress::escapeKey && board.filled() >= 0) board.fill (-1);
    else return Frame::keyPressed (k);
    return true;
}

void AnalyserEditor::follow()
{
    processor.watch (processor.view ("focus", 0));
    board.sync();
    press.follow (paper);
    const auto name = processor.layoutName() + (changed() ? "  (changed)" : "");
    if (layouts.getButtonText() != name) layouts.setButtonText (name);
    freeze.setToggleState (processor.frozen, juce::dontSendNotification);
}

void AnalyserEditor::header (juce::Rectangle<int>& bar)
{
    const auto right = [&] (juce::Component& c, int wide, int gap) { c.setBounds (bar.removeFromRight (wide)); bar.removeFromRight (gap); };
    right (paper, 70, 6);
    right (modules, 78, 6);
    right (restart, 72, 6);
    right (freeze, 68, 6);
    const int end = bar.getRight() - 48, wide = juce::jlimit (150, 300, end - title.getRight() - 24);
    auto centre = juce::Rectangle<int> (wide, 32).withCentre ({ juce::jlimit (title.getRight() + 12 + wide / 2, juce::jmax (title.getRight() + 12 + wide / 2, end - wide / 2), getWidth() / 2), 27 });
    earlier.setBounds (centre.removeFromLeft (32));
    later.setBounds (centre.removeFromRight (32));
    layouts.setBounds (centre.reduced (4, 0));
}

bool AnalyserEditor::arrange (juce::Rectangle<int> area)
{
    dock = strip = {};
    notes.setVisible (false);
    board.setBounds (area);
    return true;
}
