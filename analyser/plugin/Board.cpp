#include "Editor.h"

using namespace openwork::analyser;
using juce::Colour;

Board::Board (AnalyserProcessor& p) : processor (p)
{
    for (int i = 0; i < modules; ++i) panes[(size_t) i] = makePane (i, p);
    setOpaque (true);
    setTitle ("Modules");
    sync();
}

void Board::sync()
{
    auto now = processor.plan();
    const std::lock_guard hold (desk);
    if (now == plan) return;
    plan = std::move (now);
    lay();
    if (big < 0) listen();
}

void Board::listen()
{
    const bool wanted = big >= 0;
    if (wanted == getWantsKeyboardFocus()) return;
    setWantsKeyboardFocus (wanted);
    if (wanted) return grabKeyboardFocus();
    if (auto* p = getParentComponent(); p != nullptr && p->getWantsKeyboardFocus()) p->grabKeyboardFocus();
    else giveAwayKeyboardFocus();
}

void Board::lay()
{
    const Box all { gap, gap, juce::jmax (1.0, getWidth() - 2.0 * gap), juce::jmax (1.0, getHeight() - 2.0 * gap) };
    if (big >= 0 && ! plan.has (big)) big = -1;
    look = big >= 0 ? Plan::Look { { { big, all } }, {} } : plan.lay (all, gap);
    for (const auto& c : look.cells)
    {
        auto& q = *panes[(size_t) c.module];
        q.w = juce::jmax (1.0f, (float) c.box.w - 2);
        q.h = juce::jmax (1.0f, (float) c.box.h - title - 2);
    }
}

void Board::resized()
{
    const std::lock_guard hold (desk);
    lay();
}

void Board::change (Plan p)
{
    processor.keep (p);
    sync();
    repaint();
}

void Board::fill (int module)
{
    {
        const std::lock_guard hold (desk);
        big = big >= 0 ? -1 : module;
        lay();
    }
    listen();
}

juce::Rectangle<float> Board::button (juce::Rectangle<float> r, int i) { return { r.getRight() - 25.0f - 23.0f * (float) i, r.getY() + 2, 22, 21 }; }

Board::Spot Board::at (juce::Point<float> q) const
{
    const std::lock_guard hold (desk);
    for (size_t i = 0; i < look.bars.size(); ++i) if (box (look.bars[i].box).expanded (look.bars[i].across ? 1.0f : 0.0f, look.bars[i].across ? 0.0f : 1.0f).contains (q)) return { bar, -1, (int) i };
    for (const auto& c : look.cells)
    {
        const auto r = box (c.box);
        if (! r.contains (q)) continue;
        if (q.y > r.getY() + title) return { body, c.module, -1 };
        for (const auto& [part, i] : { std::pair { cross, 0 }, { grow, 1 }, { dots, 2 } }) if (button (r, i).contains (q)) return { part, c.module, -1 };
        return { name, c.module, -1 };
    }
    return {};
}

juce::String Board::getTooltip()
{
    switch (over.part)
    {
        case dots: return "Settings of this module";
        case grow: return big >= 0 ? "Back to all modules (Escape)" : "Fill the window with this module";
        case cross: return "Hide this module. Modules brings it back";
        case name: return big >= 0 ? "Double-click or press Escape to see all modules again" : "Drag onto another module: near an edge to put it beside, in the middle to trade places. Double-click to fill the window";
        case bar: return "Drag to share the space differently";
        default: return {};
    }
}

int Board::touched (int module, juce::Point<float> at) const
{
    const std::lock_guard hold (desk);
    for (const auto& c : look.cells)
        if (c.module == module) return panes[(size_t) module]->button (at.translated (-std::floor ((float) c.box.x + 1), -std::floor ((float) c.box.y + title)));
    return -1;
}

void Board::mouseMove (const juce::MouseEvent& e)
{
    const auto now = at (e.position);
    const bool live = now.part == body && touched (now.module, e.position) >= 0;
    const std::lock_guard hold (desk);
    over = now;
    pointer = e.position;
    const auto wanted = over.part == bar ? (look.bars[(size_t) over.bar].across ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::UpDownResizeCursor)
                      : over.part == name && big < 0 ? juce::MouseCursor::DraggingHandCursor
                      : over.part > name || live ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor;
    setMouseCursor (wanted);
}

void Board::mouseExit (const juce::MouseEvent&)
{
    const std::lock_guard hold (desk);
    over = {};
    pointer = { -1, -1 };
}

void Board::mouseDown (const juce::MouseEvent& e)
{
    mouseMove (e);
    pressed = over;
    moving = false;
    if (e.mods.isPopupMenu())
    {
        const int m = pressed.module;
        pressed = {};
        if (m >= 0) menu (m);
        return;
    }
    if (pressed.part == bar)
    {
        const std::lock_guard hold (desk);
        before = plan;
        held = look.bars[(size_t) pressed.bar];
    }
}

void Board::mouseDrag (const juce::MouseEvent& e)
{
    if (pressed.part == bar)
    {
        auto p = before;
        p.drag (held, held.across ? e.getDistanceFromDragStartX() : e.getDistanceFromDragStartY(), 90);
        const std::lock_guard hold (desk);
        plan = p;
        lay();
        return;
    }
    if (pressed.part != name || big >= 0 || (! moving && e.getDistanceFromDragStart() < 6)) return;
    const std::lock_guard hold (desk);
    moving = true;
    pointer = e.position;
    target = -1;
    for (const auto& c : look.cells)
    {
        if (c.module == pressed.module || ! c.box.holds (e.position.x, e.position.y)) continue;
        const double x = (e.position.x - c.box.x) / c.box.w, y = (e.position.y - c.box.y) / c.box.h;
        const std::array<double, 4> far { x, 1 - x, y, 1 - y };
        const auto least = std::min_element (far.begin(), far.end());
        target = c.module;
        side = *least < 0.28 ? (int) (least - far.begin()) : -1;
    }
}

void Board::mouseUp (const juce::MouseEvent& e)
{
    const auto was = std::exchange (pressed, {});
    if (was.part == bar)
    {
        Plan p;
        { const std::lock_guard hold (desk); p = plan; }
        processor.keep (p);
        return;
    }
    if (std::exchange (moving, false))
    {
        Plan p;
        int to, edge;
        {
            const std::lock_guard hold (desk);
            p = plan;
            to = std::exchange (target, -1);
            edge = side;
        }
        if (to < 0) return;
        if (edge < 0) p.trade (was.module, to);
        else p.put (was.module, to, (Plan::Side) edge);
        return change (p);
    }
    if (was.part == body && was.module >= 0 && ! e.mouseWasDraggedSinceMouseDown())
        if (const int i = touched (was.module, e.position); i >= 0) { panes[(size_t) was.module]->press (i); return; }
    if (was.part <= name || ! (at (e.position) == was)) return;
    if (was.part == dots) menu (was.module);
    else if (was.part == grow) fill (was.module);
    else if (was.part == cross)
    {
        auto p = processor.plan();
        p.hide (was.module);
        change (p);
    }
}

void Board::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (const auto s = at (e.position); e.mods.isLeftButtonDown() && (s.part == name || (s.part == body && touched (s.module, e.position) < 0))) fill (s.module);
}

// Settings of a module

void Board::menu (int module, juce::Component*)
{
    juce::PopupMenu m;
    m.setLookAndFeel (&getLookAndFeel());
    m.addSectionHeader (titles[module]);
    for (size_t i = 0; i < options().size(); ++i)
    {
        const auto& o = options()[i];
        if (o.module != module) continue;
        const auto s = (AnalyserProcessor::Set) i;
        const int now = processor.get (s);
        if (o.flag()) { m.addItem (o.name, true, now != 0, [this, s, now] { processor.choose (s, 1 - now); }); continue; }
        juce::PopupMenu sub;
        sub.setLookAndFeel (&getLookAndFeel());
        juce::String said;
        const int count = (int) o.items.size(), rows = count > 40 ? 12 : count > 16 ? (count + 1) / 2 : 100;
        for (int k = 0; k < count; ++k)
        {
            const auto& item = o.items[(size_t) k];
            if (k > 0 && k % rows == 0) sub.addColumnBreak();
            if (item.value == now) said = item.name;
            sub.addItem (item.name, true, item.value == now, [this, s, v = item.value] { processor.choose (s, v); });
        }
        if (said.isEmpty()) said = juce::String (now / 100.0) + o.unit;
        if (o.typed()) { sub.addSeparator(); sub.addItem ("Another...", [this, s] { ask (s); }); }
        m.addSubMenu (o.name + ":  " + said.upToFirstOccurrenceOf (",", false, false), sub);
    }
    if (const auto more = panes[(size_t) module]->offers(); ! more.empty())
    {
        m.addSeparator();
        for (const auto& o : more) m.addItem (o.name, [this, module, i = o.press] { panes[(size_t) module]->press (i); });
    }
    m.addSeparator();
    m.addItem ("Usual settings", [this, module]
    {
        for (size_t i = 0; i < options().size(); ++i) if (options()[i].module == module) processor.choose ((AnalyserProcessor::Set) i, options()[i].start);
    });
    m.addItem (big >= 0 ? "Back to all modules" : "Fill the window", [this, module] { fill (module); });
    m.addItem ("Hide", [this, module] { auto p = processor.plan(); p.hide (module); change (p); });
    const auto mouse = juce::Desktop::getMousePosition();
    open (m, juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea ({ mouse.x, mouse.y, 1, 1 }));
}

void Board::ask (AnalyserProcessor::Set s)
{
    const auto& o = options()[(size_t) s];
    question = std::make_unique<juce::AlertWindow> (o.name, "From " + juce::String (o.low) + " to " + juce::String (o.high) + o.unit, juce::MessageBoxIconType::NoIcon, this);
    question->setLookAndFeel (&getLookAndFeel());
    question->addTextEditor ("value", juce::String (processor.get (s) / 100.0));
    question->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    question->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    question->enterModalState (true, juce::ModalCallbackFunction::create ([this, s, &o, safe = juce::Component::SafePointer<Board> (this)] (int result)
    {
        if (safe == nullptr) return;
        const double v = question->getTextEditorContents ("value").replaceCharacter (',', '.').getDoubleValue();
        if (result == 1 && v >= o.low && v <= o.high) processor.choose (s, juce::roundToInt (v * 100));
        question->setVisible (false);
    }));
}

// Drawing

void Board::advance (double passed)
{
    const std::lock_guard hold (desk);
    shown = juce::jmax (0.0, shown - passed);
    if (const int now = processor.restarts(); now != serial)
    {
        serial = now;
        for (auto& p : panes) p->restart();
    }
    if (processor.frozen) return;
    sound.read (processor);
    sound.quiet = sound.fresh > 0 ? 0 : sound.quiet + passed;
    for (const auto& c : look.cells)
    {
        auto& q = *panes[(size_t) c.module];
        q.scale = scale;
        if (q.w > 24 && q.h > q.least()) q.advance (passed, sound);
    }
}

void Board::draw (juce::Graphics& g, juce::Rectangle<float> area, float s)
{
    const std::lock_guard hold (desk);
    scale = s;
    g.setColour (Colour (0xff06070d));
    g.fillRect (area);
    if (look.cells.empty())
    {
        pen::text (g, "Every module is hidden", area.getCentreX(), area.getCentreY() - 12, 20, Skin::ivory, juce::Justification::horizontallyCentred, Skin::light);
        pen::text (g, "Modules, at the top right, brings them back", area.getCentreX(), area.getCentreY() + 14, 13, pen::dim, juce::Justification::horizontallyCentred);
    }
    for (const auto& c : look.cells)
    {
        const auto r = box (c.box);
        const bool hot = over.module == c.module && ! moving;
        auto& q = *panes[(size_t) c.module];
        const float x = std::floor (r.getX() + 1), y = std::floor (r.getY() + title);
        g.setColour (Colour (0xff0c0e18));
        g.fillRoundedRectangle (r, 6);
        g.setColour (Colour (0xff131626));
        g.fillRoundedRectangle (r.withHeight (title), 6);
        g.fillRect (r.withHeight (title).withTrimmedTop (12));
        q.over = over.part == body && over.module == c.module && ! moving ? pointer.translated (-x, -y) : juce::Point<float> (-1, -1);
        {
            const juce::Graphics::ScopedSaveState keep (g);
            g.reduceClipRegion (juce::Rectangle<float> (x, y, q.w, q.h).getSmallestIntegerContainer());
            g.addTransform (juce::AffineTransform::translation (x, y));
            if (q.w > 24 && q.h > q.least()) q.draw (g, q.w, q.h, s);
        }
        const auto words = hot ? q.words() : juce::String();
        const float room = r.getWidth() - (hot ? 84.0f : 14.0f);
        {
            const juce::Graphics::ScopedSaveState keep (g);
            g.reduceClipRegion (r.withHeight (title).withWidth (juce::jmax (0.0f, room + 9)).toNearestInt());
            pen::text (g, titles[c.module], r.getX() + 9, r.getY() + title / 2, 12, hot ? Skin::ivory : pen::dim, juce::Justification::left, Skin::bold);
            if (words.isNotEmpty())
            {
                const float wide = juce::GlyphArrangement::getStringWidth (Skin::font (11.5f), words), named = juce::GlyphArrangement::getStringWidth (Skin::font (12, Skin::bold), titles[c.module]);
                if (wide + named + 24 < room) pen::text (g, words, r.getX() + room, r.getY() + title / 2, 11.5f, Skin::glass (0), juce::Justification::right);
            }
        }
        g.setColour (hot ? Colour (0xff343a5c) : Colour (0xff1f2338));
        g.drawRoundedRectangle (r.reduced (0.5f), 6, 1);
        if (hot)
            for (const auto& [part, i] : { std::pair { cross, 0 }, { grow, 1 }, { dots, 2 } })
            {
                const auto b = button (r, i), k = b.withSizeKeepingCentre (9, 9);
                if (over.part == part) { g.setColour (Skin::rim); g.fillRoundedRectangle (b, 5); }
                g.setColour (over.part == part ? Skin::ivory : pen::dim);
                if (part == cross) { g.drawLine ({ k.getTopLeft(), k.getBottomRight() }, 1.5f); g.drawLine ({ k.getTopRight(), k.getBottomLeft() }, 1.5f); }
                else if (part == dots) for (int d = -1; d < 2; ++d) g.fillEllipse (juce::Rectangle<float> (2.8f, 2.8f).withCentre (b.getCentre().translated ((float) d * 5, 0)));
                else if (big >= 0) { g.drawRect (k.withTrimmedTop (3).withTrimmedRight (3), 1.3f); g.drawLine (k.getX() + 3, k.getY(), k.getRight(), k.getY(), 1.3f); g.drawLine (k.getRight(), k.getY(), k.getRight(), k.getBottom() - 3, 1.3f); }
                else g.drawRect (k, 1.3f);
            }
        if (moving && pressed.module == c.module) { g.setColour (Colour (0xff06070d).withAlpha (0.6f)); g.fillRoundedRectangle (r, 6); }
    }
    if (const int i = pressed.part == bar ? pressed.bar : over.part == bar ? over.bar : -1; i >= 0 && i < (int) look.bars.size())
    {
        g.setColour (Skin::glass (4));
        g.fillRoundedRectangle (box (look.bars[(size_t) i].box), 3);
    }
    if (shown > 0)
    {
        const float wide = juce::jmin (area.getWidth() - 20, juce::GlyphArrangement::getStringWidth (Skin::font (13), message) + 36);
        const auto r = juce::Rectangle<float> (wide, 34).withCentre ({ area.getCentreX(), area.getBottom() - 34 });
        g.setColour (Colour (0xf0262a44));
        g.fillRoundedRectangle (r, 8);
        pen::text (g, message, r.getCentreX(), r.getCentreY(), 13, Skin::ivory, juce::Justification::horizontallyCentred);
    }
    if (! moving) return;
    for (const auto& c : look.cells)
    {
        if (c.module != target) continue;
        auto r = box (c.box);
        if (side == Plan::left) r = r.removeFromLeft (r.getWidth() / 2);
        else if (side == Plan::right) r = r.removeFromRight (r.getWidth() / 2);
        else if (side == Plan::top) r = r.removeFromTop (r.getHeight() / 2);
        else if (side == Plan::bottom) r = r.removeFromBottom (r.getHeight() / 2);
        g.setColour (Skin::glass (4).withAlpha (0.27f));
        g.fillRoundedRectangle (r, 6);
        g.setColour (Skin::glass (4));
        g.drawRoundedRectangle (r.reduced (1), 6, 2);
        pen::text (g, side < 0 ? "Trade places" : "Put it here", r.getCentreX(), r.getCentreY(), 14, Skin::ivory, juce::Justification::horizontallyCentred, Skin::bold);
    }
    g.setColour (Colour (0xff202338));
    const auto tag = juce::Rectangle<float> (150, 26).withPosition (pointer.translated (10, 10));
    g.fillRoundedRectangle (tag, 6);
    pen::text (g, titles[juce::jmax (0, pressed.module)], tag.getCentreX(), tag.getCentreY(), 12, Skin::ivory, juce::Justification::horizontallyCentred, Skin::bold);
}
