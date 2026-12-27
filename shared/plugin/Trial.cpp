#include "Trial.h"
#include "Base.h"
#include <random>

static int coin()
{
    static std::random_device source;
    return (int) (source() & 1u);
}

Trial::Trial (Base& b, Skin& skin) : base (b)
{
    setLookAndFeel (&skin);
    setTitle ("Blind test");
    choices[compare] = { "Compare", { "With and without the plugin", "A and B" }, 0, {} };
    choices[question] = { "Question", { "Can I hear it?", "Which do I like?" }, 0, {} };
    choices[tries] = { "Tries", { "10", "12", "16" }, 0, {} };
    choices[switching] = { "At each switch", { "From the start", "Carry on" }, 0, {} };
    choices[passage] = { "Passage", { "6 s", "10 s", "15 s" }, 0, {} };
    for (int r = 0; r < rows; ++r)
        for (int i = 0; i < choices[(size_t) r].options.size(); ++i)
        {
            auto* t = choices[(size_t) r].tools.add (new Tool (choices[(size_t) r].options[i]));
            t->setTitle (juce::String (choices[(size_t) r].name) + ": " + choices[(size_t) r].options[i]);
            t->setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
            t->onClick = [this, r, i] { choose ((Row) r, i); };
            addChildComponent (t);
        }
    door.setTooltip ("Blind test: find out if you really hear a difference");
    door.setColour (juce::TextButton::buttonOnColourId, Skin::glass (4));
    door.onClick = [this] { turn (! open()); };
    shut.onClick = [this] { turn (false); };
    start.onClick = [this] { begin(); };
    halt.onClick = [this] { base.replay.stop(); lit = -1; lay(); };
    again.onClick = [this] { answers.clear(); go (test); };
    fresh.onClick = [this] { base.replay.leave(); go (setup); };
    for (auto* t : { &start, &again, &fresh }) { t->setColour (juce::TextButton::buttonOnColourId, Skin::glass (4)); t->setToggleState (true, juce::dontSendNotification); }
    for (int i = 0; i < 3; ++i)
    {
        sounds[(size_t) i].setColour (juce::TextButton::buttonOnColourId, Skin::glass (0));
        sounds[(size_t) i].onClick = [this, i] { listen (i); };
        addChildComponent (sounds[(size_t) i]);
    }
    for (int i = 0; i < 2; ++i)
    {
        votes[(size_t) i].onClick = [this, i] { answer (i); };
        addChildComponent (votes[(size_t) i]);
    }
    for (auto* t : { &shut, &start, &halt, &again, &fresh }) addChildComponent (t);
    setVisible (false);
}

Trial::~Trial()
{
    if (open()) base.replay.leave();
    setLookAndFeel (nullptr);
}

void Trial::turn (bool on)
{
    if (on == open()) return;
    base.replay.leave();
    setVisible (on);
    door.setToggleState (on, juce::dontSendNotification);
    if (! on) return;
    toFront (false);
    go (setup);
}

void Trial::choose (Row r, int option)
{
    choices[r].now = option;
    lay();
}

void Trial::begin()
{
    base.replay.record (sides(), choices[passage].options[choices[passage].now].getDoubleValue());
    answers.clear();
    go (record);
}

void Trial::go (Step s)
{
    at = s;
    heard = {};
    lit = -1;
    idle = 0;
    asleep = false;
    if (s == test) { base.replay.stop(); secret = coin(); }
    lay();
}

void Trial::listen (int button)
{
    if (at != test) return;
    base.replay.play (likes() ? (button == 0 ? secret : 1 - secret) : button == 2 ? secret : button, choices[switching].now == 0);
    heard[(size_t) button] = true;
    lit = button;
    lay();
}

void Trial::answer (int button)
{
    if (at != test) return;
    answers.push_back (likes() ? (button == 0 ? secret : 1 - secret) : button == secret ? 1 : 0);
    base.replay.stop();
    go ((int) answers.size() >= number() ? result : test);
}

void Trial::advance()
{
    if (! open()) return;
    auto& r = base.replay;
    r.advance();
    if (r.state() == Replay::failed && at != setup) go (setup);
    if (at == record && r.state() == Replay::ready) go (test);
    if (at == setup) start.setEnabled (! sides() || ! base.sidesMatch());
    const int now = r.calls();
    idle = std::exchange (calls, now) == now ? idle + 1 : 0;
    asleep = idle > 10 && (at == record ? r.state() == Replay::waiting || r.state() == Replay::taking : at == test && lit >= 0);
    repaint (card());
}

// Result

int Trial::count() const { return (int) std::count (answers.begin(), answers.end(), 1); }

juce::String Trial::often (double p) { return p >= 0.095 ? juce::String (juce::roundToInt (p * 100)) + " times in 100" : "once in " + juce::String (juce::roundToInt (1 / p)) + " tests"; }

bool Trial::good() const
{
    const int n = (int) answers.size(), k = count();
    return likes() ? 2 * Replay::luck (n, juce::jmax (k, n - k)) < 0.05 : Replay::luck (n, k) < 0.05;
}

juce::String Trial::score() const
{
    const int n = (int) answers.size(), k = count();
    if (! likes()) return juce::String (k) + " of " + juce::String (n) + " right";
    if (2 * k == n) return juce::String (k) + " to " + juce::String (k);
    return names()[2 * k > n ? 1 : 0] + ": " + juce::String (juce::jmax (k, n - k)) + " of " + juce::String (n);
}

juce::String Trial::verdict() const
{
    const int n = (int) answers.size(), k = count();
    if (! likes())
    {
        const auto luck = often (Replay::luck (n, k));
        return good() ? "You hear the difference. Luck alone would do this well only " + luck + "."
                      : "Not shown. Luck alone would do this well " + luck + ". The difference may still be there, but this test did not find it.";
    }
    if (! good()) return "No clear favourite. Choose by what the music needs, or keep the simpler one.";
    const int won = 2 * k > n ? 1 : 0;
    return "You clearly prefer " + (sides() ? names()[won] : juce::String (won == 0 ? "the sound with the plugin" : "the sound without the plugin")) + ". Luck alone would be this one-sided only " + often (2 * Replay::luck (n, juce::jmax (k, n - k))) + ".";
}

// Layout

void Trial::hide()
{
    for (auto* c : getChildren()) c->setVisible (false);
}

void Trial::resized() { lay(); }

void Trial::lay()
{
    hide();
    const auto put = [] (juce::Component& c, juce::Rectangle<int> r) { c.setBounds (r); c.setVisible (true); };
    const auto line = [&] (Choice& c, juce::Rectangle<int> r)
    {
        const int many = c.tools.size(), wide = (r.getWidth() - 6 * (many - 1)) / many;
        for (int i = 0; i < many; ++i)
        {
            put (*c.tools[i], r.removeFromLeft (wide));
            r.removeFromLeft (6);
            c.tools[i]->setToggleState (i == c.now, juce::dontSendNotification);
        }
    };
    auto r = card().reduced (26, 22);
    put (shut, r.withHeight (30).removeFromRight (64));
    auto foot = r.removeFromBottom (40);
    r.removeFromTop (46);
    if (at == setup)
    {
        for (auto& c : choices)
        {
            line (c, r.removeFromTop (30).withTrimmedLeft (140));
            r.removeFromTop (12);
        }
        put (start, foot);
    }
    if (at == test)
    {
        r.setTop (wave().getBottom() + 16);
        const auto called = names();
        const int many = likes() ? 2 : 3, wide = (r.getWidth() - 12 * (many - 1)) / many;
        auto big = r.removeFromTop (74);
        for (int i = 0; i < many; ++i)
        {
            auto& t = sounds[(size_t) i];
            t.setButtonText (likes() ? juce::String (i + 1) : i == 2 ? juce::String ("?") : called[i]);
            t.setTitle (likes() ? "Play " + juce::String (i + 1) : i == 2 ? juce::String ("Play the hidden one") : "Play " + called[i]);
            t.setToggleState (i == lit, juce::dontSendNotification);
            put (t, big.removeFromLeft (wide));
            big.removeFromLeft (12);
        }
        r.removeFromTop (16);
        auto low = r.removeFromTop (30);
        put (halt, low.removeFromRight (64));
        line (choices[switching], low.removeFromLeft (250));
        for (int i = 2; --i >= 0;)
        {
            auto& t = votes[(size_t) i];
            t.setButtonText (likes() ? juce::String (i + 1) : called[i]);
            t.setTitle ((likes() ? "I like better: " : "The hidden one is: ") + t.getButtonText());
            t.setEnabled (likes() ? heard[0] && heard[1] : heard[2]);
            put (t, foot.removeFromRight (110));
            foot.removeFromRight (10);
        }
    }
    if (at == result)
    {
        put (again, foot.removeFromLeft (foot.getWidth() / 2 - 4));
        put (fresh, foot.withTrimmedLeft (8));
    }
    repaint();
}

// Drawing

void Trial::paint (juce::Graphics& g)
{
    const auto left = juce::Justification::centredLeft;
    const auto text = [&] (const juce::String& s, juce::Rectangle<int> r, juce::Colour c, float size, Skin::Weight weight = Skin::medium, juce::Justification how = juce::Justification::centredLeft)
    {
        g.setColour (c);
        g.setFont (Skin::font (size, weight));
        g.drawFittedText (s, r, how, 3, 1.0f);
    };
    auto& replay = base.replay;
    g.fillAll (Skin::night.withAlpha (0.95f));
    const auto box = card();
    g.setColour (Skin::panel);
    g.fillRoundedRectangle (box.toFloat(), 12);
    g.setColour (Skin::rim);
    g.drawRoundedRectangle (box.toFloat().reduced (0.5f), 12, 1);
    auto r = box.reduced (26, 22);
    const bool making = replay.state() == Replay::making || replay.state() == Replay::taken, waits = replay.state() == Replay::waiting;
    text (at == setup ? juce::String ("Blind test") : at == record ? juce::String (making ? "Making both versions" : waits ? "Waiting for the first sound" : "Recording the passage") : at == test ? "Try " + juce::String (answers.size() + 1) + " of " + juce::String (number()) : juce::String ("Result"), r.removeFromTop (30), Skin::ivory, 18, Skin::bold);
    r.removeFromTop (16);
    const char* sleeping = "Your host is not sending sound. Start playback to go on.";
    if (at == setup)
    {
        for (const auto& c : choices)
        {
            text (c.name, r.removeFromTop (30), Skin::muted, 14);
            r.removeFromTop (12);
        }
        const bool failed = replay.state() == Replay::failed, same = sides() && base.sidesMatch();
        text (same ? "A and B are the same. Make them different first." : failed ? juce::String (replay.trouble()) + "." : juce::String ("Play your music from the place you want to compare, best with this track alone. Recording begins with the first sound."), r.removeFromTop (40), same || failed ? Skin::glass (0) : Skin::muted, 13);
    }
    if (at == record)
    {
        const auto bar = r.withSizeKeepingCentre (r.getWidth(), 10).toFloat();
        g.setColour (Skin::rim);
        g.fillRoundedRectangle (bar, 5);
        g.setColour (Skin::glass (2));
        if (replay.progress() > 0.01) g.fillRoundedRectangle (bar.withWidth (juce::jmax (10.0f, bar.getWidth() * (float) replay.progress())), 5);
        text (asleep ? sleeping : waits ? "Play your music now." : making ? "Both are made from what was played, and set to the same loudness." : "Then both versions are made from it and set to the same loudness.", bar.toNearestInt().translated (0, 24).withHeight (36), asleep ? Skin::glass (0) : Skin::muted, 13, Skin::medium, left);
    }
    const auto dots = [&] (int y, bool shown)
    {
        for (int i = 0; i < number(); ++i)
        {
            const bool past = i < (int) answers.size();
            g.setColour (! past ? Skin::rim : ! shown ? Skin::muted : likes() ? Skin::glass (answers[(size_t) i] == 0 ? 4 : 1) : answers[(size_t) i] == 1 ? Skin::glass (3) : Skin::glass (2));
            g.fillEllipse ((float) (box.getX() + 26 + 18 * i), (float) y, 12, 12);
        }
    };
    if (at == test)
    {
        dots (r.getY(), false);
        const auto area = wave().toFloat();
        g.setColour (Skin::night);
        g.fillRoundedRectangle (area, 8);
        const auto& shape = replay.shape();
        const float most = shape.empty() ? 1 : juce::jmax (1e-6f, *std::max_element (shape.begin(), shape.end()));
        const float wide = area.getWidth() / (float) juce::jmax ((size_t) 1, shape.size()), here = lit >= 0 ? (float) replay.place() : -1;
        for (size_t i = 0; i < shape.size(); ++i)
        {
            const float tall = juce::jmax (1.0f, shape[i] / most * (area.getHeight() - 14) / 2);
            g.setColour ((float) i / (float) shape.size() < here ? Skin::glass (0) : Skin::faint.withAlpha (0.6f));
            g.fillRect (area.getX() + (float) i * wide, area.getCentreY() - tall, wide - 0.8f, 2 * tall);
        }
        auto foot = box.reduced (26, 22).removeFromBottom (40);
        text (asleep ? juce::String (sleeping) : juce::String (likes() ? "I like better" : "? is"), foot.withTrimmedRight (240), asleep ? Skin::glass (0) : Skin::ivory, asleep ? 13.0f : 15.0f, Skin::bold);
    }
    if (at == result)
    {
        text (score(), r.removeFromTop (48), Skin::ivory, 38, Skin::bold);
        r.removeFromTop (12);
        dots (r.getY(), true);
        r.removeFromTop (30);
        const auto say = r.removeFromTop (72);
        g.setColour (Skin::night);
        g.fillRoundedRectangle (say.toFloat(), 8);
        g.setColour (good() ? Skin::glass (3) : Skin::glass (0));
        g.fillRoundedRectangle (say.toFloat().withWidth (4), 2);
        text (verdict(), say.reduced (16, 8), Skin::ivory, 14);
        r.removeFromTop (12);
        const auto called = names();
        text (called[0] + (replay.apart() < 0 ? " was turned down " : " was turned up ") + Controls::write (std::abs (replay.apart()), 1, "dB") + " to be as loud as " + called[1] + ".", r.removeFromTop (20), Skin::muted, 13);
    }
}
