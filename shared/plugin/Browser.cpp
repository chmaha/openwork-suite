#include "Browser.h"

Browser::Browser (Library& l) : library (l)
{
    query.setTextToShowWhenEmpty ("Type to search names, folders and tags", Skin::faint);
    query.setFont (Skin::font (15));
    query.setIndents (10, 7);
    query.setTitle ("Search presets");
    query.onTextChange = [this] { look(); };
    for (auto* list : { &sideList, &nameList }) { list->setRowHeight (28); list->setWantsKeyboardFocus (false); addAndMakeVisible (list); }
    const char* hints[] { "Author", "Tags, separated by commas", "Notes" };
    for (size_t i = 0; i < 3; ++i)
    {
        auto& t = info[i];
        t.setFont (Skin::font (14));
        t.setTextToShowWhenEmpty (hints[i], Skin::faint);
        t.setTitle (hints[i]);
        t.setMultiLine (i == 2);
        t.setReturnKeyStartsNewLine (i == 2);
        t.onReturnKey = t.onFocusLost = [this] { describe(); };
        addAndMakeVisible (t);
    }
    for (auto* t : { &shut, &save, &over, &start, &copy, &paste, &options }) addAndMakeVisible (*t);
    addAndMakeVisible (query);
    over.setColour (juce::TextButton::buttonOnColourId, Skin::glass (2));
    start.setTooltip ("New instances of this plugin open with the settings you have now");
    copy.setTooltip ("Copy every setting, to paste into another instance");
    paste.setTooltip ("Paste settings copied from another instance");
    shut.onClick = [this] { close(); };
    save.onClick = [this] { library.askToSave ([safe = SafePointer<Browser> (this)] { if (safe != nullptr) safe->refresh(); }); };
    over.onClick = [this]
    {
        if (sure) library.saveOver();
        sure = ! sure;
        refresh();
    };
    start.onClick = [this] { library.saveStart(); refresh(); };
    copy.onClick = [this] { juce::SystemClipboard::copyTextToClipboard (library.copied()); refresh(); };
    paste.onClick = [this] { library.paste (juce::SystemClipboard::getTextFromClipboard()); refresh(); };
    options.onClick = [this] { more(); };
}

void Browser::open (juce::Rectangle<int> room, bool showNumbers)
{
    numbers = showNumbers;
    sure = false;
    setBounds (room);
    query.setText ({}, false);
    library.scan();
    side = 0;
    setVisible (true);
    toFront (false);
    refresh();
    if (now >= 0) nameList.scrollToEnsureRowIsOnscreen (now);
    if (! isShowing()) return;
    if (library.settings.get ("typing") != "0") query.grabKeyboardFocus();
    else
    {
        setWantsKeyboardFocus (true);
        grabKeyboardFocus();
    }
}

void Browser::rename()
{
    if (! juce::isPositiveAndBelow (now, shown())) return;
    asker = std::make_unique<juce::AlertWindow> ("Rename preset", juce::String(), juce::MessageBoxIconType::NoIcon, this);
    asker->setLookAndFeel (&getLookAndFeel());
    asker->addTextEditor ("name", entry (now).name);
    asker->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
    asker->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    asker->enterModalState (true, juce::ModalCallbackFunction::create ([safe = SafePointer<Browser> (this), e = entry (now)] (int answer)
    {
        if (safe == nullptr) return;
        if (answer == 1) safe->library.rename (e, safe->asker->getTextEditorContents ("name"));
        juce::MessageManager::callAsync ([safe] { if (safe != nullptr) { safe->asker.reset(); safe->refresh(); } });
    }));
}

void Browser::close()
{
    describe();
    setVisible (false);
    if (closed) closed();
}

void Browser::refresh()
{
    sides = { { "All", {} }, { "Favourites", {} } };
    juce::String heading;
    for (const auto& e : library.entries())
    {
        const auto head = e.group.contains ("|") ? e.group.upToFirstOccurrenceOf ("|", false, false) : juce::String();
        if (std::any_of (sides.begin(), sides.end(), [&] (const Side& s) { return s.group == e.group; })) continue;
        if (head.isNotEmpty() && head != heading) sides.push_back ({ head, "|", true });
        heading = head;
        sides.push_back ({ e.group.fromLastOccurrenceOf ("|", false, false), e.group });
    }
    side = juce::jlimit (0, groups() - 1, side);
    sideList.updateContent();
    filter();
}

void Browser::look()
{
    if (query.getText().trim().isNotEmpty()) side = 0;
    filter();
}

void Browser::filter()
{
    rows.clear();
    const auto words = juce::StringArray::fromTokens (query.getText().trim(), " ", {});
    const auto& all = library.entries();
    for (int i = 0; i < (int) all.size(); ++i)
    {
        const auto& e = all[(size_t) i];
        const bool here = side == 0 || (side == 1 ? library.favourite (e) : e.group == sides[(size_t) side].group);
        if (here && e.fits (words)) rows.push_back (i);
    }
    const auto at = std::find (rows.begin(), rows.end(), library.current());
    now = at == rows.end() ? -1 : (int) (at - rows.begin());
    nameList.updateContent();
    if (now >= 0) nameList.selectRow (now, false, true);
    else nameList.deselectAllRows();
    sideList.repaint();
    nameList.repaint();
    detail();
}

void Browser::detail()
{
    const int i = library.current();
    const bool own = i >= 0 && library.entries()[(size_t) i].own();
    const Library::Info blank;
    const auto& kept = i >= 0 ? library.entries()[(size_t) i].info : blank;
    const juce::ScopedValueSetter<bool> busy (filling, true);
    for (size_t k = 0; k < 3; ++k)
    {
        const auto& text = k == 0 ? kept.author : k == 1 ? kept.tags : kept.notes;
        if (! info[k].hasKeyboardFocus (true) && info[k].getText() != text) info[k].setText (text, false);
        info[k].setVisible (own);
    }
    over.setEnabled (own);
    if (! own) sure = false;
    over.setButtonText (sure ? "Really?" : "Save over");
    over.setToggleState (sure, juce::dontSendNotification);
    start.setButtonText (library.hasStart() ? "Replace default" : "Set as default");
    repaint();
}

void Browser::describe()
{
    const int i = library.current();
    if (filling || i < 0) return;
    const auto e = library.entries()[(size_t) i];
    const Library::Info typed { info[0].getText().trim(), info[1].getText().trim(), info[2].getText().trim() };
    if (! e.own() || (typed.author == e.info.author && typed.tags == e.info.tags && typed.notes == e.info.notes)) return;
    library.describe (e, typed);
    refresh();
}

void Browser::group (int row)
{
    if (! juce::isPositiveAndBelow (row, groups()) || sides[(size_t) row].heading) return;
    side = row;
    query.setText ({}, false);
    filter();
}

void Browser::choose (int row)
{
    if (! juce::isPositiveAndBelow (row, shown())) return;
    describe();
    sure = false;
    library.pick (rows[(size_t) row]);
    now = row;
    nameList.selectRow (row);
    nameList.scrollToEnsureRowIsOnscreen (row);
    for (auto& t : info) if (t.hasKeyboardFocus (true)) query.grabKeyboardFocus();
    detail();
}

void Browser::star (int row)
{
    library.star (entry (row));
    filter();
}

bool Browser::press (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey || k == juce::KeyPress::returnKey) { close(); return true; }
    const auto c = k.getTextCharacter();
    if (k == juce::KeyPress::downKey || c == ']') { choose (juce::jmin (shown() - 1, now + 1)); return true; }
    if (k == juce::KeyPress::upKey || c == '[') { choose (juce::jmax (0, now - 1)); return true; }
    return false;
}

void Browser::more()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&getLookAndFeel());
    const auto again = [safe = SafePointer<Browser> (this)] { if (safe != nullptr) safe->refresh(); };
    const bool own = juce::isPositiveAndBelow (now, shown()) && entry (now).own();
    m.addItem ("Rename...", own, false, [this] { rename(); });
    m.addItem ("Move to trash", own, false, [this, e = own ? entry (now) : Library::Entry()] { library.discard (e); refresh(); });
    m.addSeparator();
    m.addItem ("Open a preset file...", [this, again] { library.askToOpen (again); });
    m.addItem ("Show the preset folder", [this] { library.folder().createDirectory(); library.folder().revealToUser(); });
    m.addItem ("Use another preset folder...", [this, again] { library.askToMove (again); });
    m.addItem ("Type to search", true, library.settings.get ("typing") != "0", [this] { library.settings.set ("typing", library.settings.get ("typing") == "0" ? "" : "0"); });
    m.addItem ("Forget the default", library.hasStart(), false, [this] { library.clearStart(); refresh(); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (options));
}

// Drawing

void Browser::Sides::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool)
{
    if (! juce::isPositiveAndBelow (row, browser.groups())) return;
    const auto& s = browser.sides[(size_t) row];
    const bool lit = row == browser.side;
    if (lit)
    {
        g.setColour (Skin::raised.brighter (0.1f));
        g.fillRoundedRectangle (juce::Rectangle<int> (w, h).toFloat().reduced (4, 1), 6);
    }
    g.setColour (s.heading ? Skin::faint : lit ? Skin::ivory : Skin::muted);
    g.setFont (s.heading ? Skin::font (12.5f, Skin::bold) : Skin::font (14.5f));
    g.drawText (s.title, 14, s.heading ? 5 : 0, w - 20, s.heading ? h - 5 : h, juce::Justification::centredLeft);
}

void Browser::Names::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool)
{
    if (! juce::isPositiveAndBelow (row, browser.shown())) return;
    const auto& e = browser.entry (row);
    const bool lit = row == browser.now, liked = browser.library.favourite (e);
    if (lit)
    {
        g.setColour (Skin::glass (4).withAlpha (0.24f));
        g.fillRoundedRectangle (juce::Rectangle<int> (w, h).toFloat().reduced (4, 1), 6);
    }
    int x = 14;
    if (browser.numbers)
    {
        const int n = browser.rows[(size_t) row];
        g.setColour (Skin::faint);
        g.setFont (Skin::font (12));
        g.drawText (n < 128 ? juce::String (n) : juce::String (n / 128) + "/" + juce::String (n % 128), x, 0, 36, h, juce::Justification::centredLeft);
        x += 42;
    }
    g.setColour (lit ? Skin::ivory : Skin::ivory.withAlpha (0.82f));
    g.setFont (Skin::font (14.5f));
    g.drawText (e.name, x, 0, w - x - 40, h, juce::Justification::centredLeft);
    const auto star = Skin::icon (Skin::Icon::star, juce::Rectangle<float> (14, 14).withCentre ({ (float) w - 22, (float) h / 2 }));
    g.setColour (liked ? Skin::glass (0) : Skin::rim.brighter (0.2f));
    if (liked) g.fillPath (star);
    else g.strokePath (star, juce::PathStrokeType (1.2f));
}

void Browser::Names::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (e.x > browser.nameList.getVisibleRowWidth() - 40) browser.star (row);
    else browser.choose (row);
}

void Browser::paint (juce::Graphics& g)
{
    const auto box = getLocalBounds().toFloat().reduced (0.5f);
    g.setGradientFill (juce::ColourGradient (Skin::raised, 0, 0, Skin::panel, 0, 90, false));
    g.fillRoundedRectangle (box, 10);
    g.setColour (Skin::rim);
    g.drawRoundedRectangle (box, 10, 1);
    g.fillRect (sideList.getRight() + 5, sideList.getY(), 1, sideList.getHeight());
    g.fillRect (nameList.getRight() + 5, sideList.getY(), 1, sideList.getHeight());
    if (rows.empty())
    {
        g.setColour (Skin::muted);
        g.setFont (Skin::font (14.5f));
        g.drawText (side == 1 && query.isEmpty() ? "Click a star to add a favourite" : "Nothing found", nameList.getBounds().withHeight (60), juce::Justification::centred);
    }
    auto area = about;
    const int i = library.current();
    const auto line = [&] (const juce::String& text, int height, float size, Skin::Weight weight, juce::Colour colour)
    {
        g.setColour (colour);
        g.setFont (Skin::font (size, weight));
        g.drawFittedText (text, area.removeFromTop (height), juce::Justification::centredLeft, 2, 1);
    };
    line (library.name(), 44, 18, Skin::bold, Skin::ivory);
    if (i >= 0)
    {
        const auto& e = library.entries()[(size_t) i];
        line (e.group.replace ("|", ", "), 22, 14, Skin::medium, Skin::muted);
        if (! e.own()) line ("Comes with the plugin", 22, 14, Skin::medium, Skin::faint);
    }
}

void Browser::resized()
{
    auto area = getLocalBounds().reduced (14);
    auto top = area.removeFromTop (34);
    shut.setBounds (top.removeFromRight (34));
    top.removeFromRight (8);
    query.setBounds (top);
    area.removeFromTop (10);
    auto low = area.removeFromBottom (32);
    for (auto [t, wide] : { std::pair { &save, 92 }, std::pair { &over, 92 }, std::pair { &start, 122 }, std::pair { &copy, 64 }, std::pair { &paste, 64 } })
    {
        t->setBounds (low.removeFromLeft (wide));
        low.removeFromLeft (6);
    }
    options.setBounds (low.removeFromRight (70));
    area.removeFromBottom (10);
    sideList.setBounds (area.removeFromLeft (190));
    area.removeFromLeft (11);
    about = area.removeFromRight (230);
    area.removeFromRight (11);
    nameList.setBounds (area);
    auto own = about.withTrimmedTop (76);
    info[0].setBounds (own.removeFromTop (30));
    own.removeFromTop (8);
    info[1].setBounds (own.removeFromTop (30));
    own.removeFromTop (8);
    info[2].setBounds (own);
}
