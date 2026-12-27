#include "Acoustics.h"
#include "Numbers.h"

using namespace openwork;

MusicChoice::MusicChoice (ReverbProcessor& p, Skin& skin) : Tool ("Any music"), processor (p)
{
    setTitle ("Kind of music");
    setTooltip ("Marks in green what is usual in good halls and churches for this music. Suggest uses the same choice");
    onClick = [this, &skin]
    {
        juce::PopupMenu m;
        m.setLookAndFeel (&skin);
        for (size_t i = 0; i < reverb::musics.size(); ++i)
        {
            m.addItem (reverb::musics[i].name, true, processor.view ("music", 0) == (int) i, [this, i] { processor.show ("music", (int) i); if (changed) changed(); });
            if (i == 0) m.addSeparator();
        }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
    };
}

const reverb::Music& MusicChoice::chosen (const ReverbProcessor& p) { return reverb::musics[(size_t) juce::jlimit (0, (int) reverb::musics.size() - 1, p.view ("music", 0))]; }
void MusicChoice::follow() { setButtonText (chosen (processor).name); }

Acoustics::Acoustics (ReverbProcessor& p, Skin& skin) : music (p, skin), processor (p)
{
    setTitle ("Room readings");
    addAndMakeVisible (music);
}

void Acoustics::stop()
{
    turn = -1;
    pool.removeAllJobs (true, 10000);
}

// Measuring

bool Acoustics::same (const reverb::Settings& a, const reverb::Settings& b) { return reverb::Readings::bare (a) == reverb::Readings::bare (b); }

void Acoustics::advance()
{
    if (! isVisible()) return;
    if (fresh.exchange (false))
    {
        const std::lock_guard lock (desk);
        now = arrived;
    }
    const auto s = processor.settings();
    if (! busy && (! any || ! same (s, asked)))
    {
        any = busy = true;
        asked = s;
        pool.addJob ([this, s]
        {
            const auto found = reverb::read (s, turn, 0);
            {
                const std::lock_guard lock (desk);
                arrived = found;
            }
            fresh = true;
            busy = false;
        });
    }
    juce::String all = verdict();
    for (const auto& r : rows()) all << r.value << r.verdict();
    if (now.ready) all << now.mixed (s);
    if (all != shown) { shown = all; repaint(); }
}

int Acoustics::Row::verdict() const
{
    if (! usual.known()) return 0;
    const double scale = std::pow (10, step), v = std::round (at * scale);
    return v < std::round (usual.low * scale) ? -1 : v > std::round (usual.high * scale) ? 1 : 2;
}

std::vector<Acoustics::Row> Acoustics::rows() const
{
    if (! now.ready) return {};
    const auto& m = MusicChoice::chosen (processor);
    const auto s = processor.settings();
    const auto seconds = [] (double t) { return fixed (t, t < 10 ? 2 : 1) + " s"; };
    const auto share = [] (double v) { return fixed (100 * v, 0) + " %"; };
    const double clear = now.clarity();
    return { { "Decay", seconds (now.decay), now.decay, 0.3, 12, m.decay, 1, "shorter", "longer", "the decay is ", true },
             { "Sounds like", seconds (now.early), now.early, 0.3, 12, {}, 1, "", "", "", true },
             { "Clarity, reverb alone", clear > 40 ? juce::String ("over 40 dB") : fixed (clear, 1) + " dB", clear, -18, 14, m.clarity, 0, "less clear", "clearer", "the reverb is " },
             { "First echo after", fixed (now.echo (s), 0) + " ms", now.echo (s), 0, 80, m.first, 0, "sooner", "later", "the first echo comes " },
             { "Bass against middle", share (now.bass), now.bass, 0.6, 1.6, m.bass, 2, "shorter", "longer", "the bass rings " },
             { "Treble against middle", share (now.treble), now.treble, 0.4, 1.2, m.treble, 2, "shorter", "longer", "the treble rings " } };
}

juce::String Acoustics::verdict() const
{
    if (! now.ready) return "Measuring";
    if (! MusicChoice::chosen (processor).decay.known()) return "Choose a kind of music to compare with real halls.";
    juce::StringArray out;
    for (const auto& r : rows())
        if (const int v = r.verdict(); v == -1 || v == 1) out.add (juce::String (r.says) + (v < 0 ? r.below : r.above));
    if (out.isEmpty()) return "Everything is as in good rooms for this music.";
    const auto all = out[0] + (out.size() > 1 ? " and " + out[1] : juce::String()) + " than usual for this music.";
    return all.substring (0, 1).toUpperCase() + all.substring (1);
}

// Drawing

void Acoustics::follow()
{
    music.follow();
    repaint();
}

void Acoustics::resized()
{
    auto r = getLocalBounds().reduced (18, 12).removeFromTop (30);
    r.removeFromLeft (92);
    music.setBounds (r);
}

void Acoustics::paint (juce::Graphics& g)
{
    const auto left = juce::Justification::centredLeft, right = juce::Justification::centredRight;
    const auto text = [&] (const juce::String& t, juce::Rectangle<float> at, juce::Justification how, juce::Colour c, float size = 13, Skin::Weight weight = Skin::medium)
    {
        g.setColour (c);
        g.setFont (Skin::font (size, weight));
        g.drawText (t, at, how, false);
    };
    g.fillAll (Skin::panel);
    g.setColour (Skin::rim);
    g.fillRect (0, 0, 1, getHeight());
    auto r = getLocalBounds().toFloat().reduced (18, 12);
    text ("Compare with", r.removeFromTop (30), left, Skin::muted);
    const auto say = verdict();
    const auto lines = rows();
    const bool judged = MusicChoice::chosen (processor).decay.known() && now.ready, good = judged && say.startsWith ("Everything");
    auto word = r.removeFromBottom (46);
    g.setColour (Skin::night.withAlpha (0.6f));
    g.fillRoundedRectangle (word, 6);
    g.setColour (! judged ? Skin::faint : good ? Skin::glass (3) : Skin::glass (0));
    g.fillRoundedRectangle (word.withWidth (3), 1.5f);
    g.setColour (Skin::ivory);
    g.setFont (Skin::font (13));
    g.drawFittedText (say, word.reduced (13, 4).toNearestInt(), left, 2, 1.0f);
    if (lines.empty()) return;
    r.removeFromTop (6);
    r.removeFromBottom (4);
    const float tall = juce::jmin (43.0f, (r.getHeight() - 20) / (float) lines.size());
    for (const auto& row : lines)
    {
        auto box = r.removeFromTop (tall);
        auto top = box.removeFromTop (22);
        const int v = row.verdict();
        text (v == 0 ? juce::String() : v == 2 ? juce::String ("usual") : juce::String (v < 0 ? row.below : row.above), top.removeFromRight (74), right, v == 2 ? Skin::glass (3) : Skin::glass (0), 12);
        text (row.value, top, right, Skin::ivory, 16, Skin::bold);
        text (row.name, top, left, Skin::muted);
        const auto bar = box.removeFromTop (6).translated (0, 1).withHeight (5);
        const auto x = [&] (double value)
        {
            const double t = row.ratio ? std::log (value / row.low) / std::log (row.high / row.low) : (value - row.low) / (row.high - row.low);
            return bar.getX() + bar.getWidth() * (float) juce::jlimit (0.0, 1.0, t);
        };
        g.setColour (Skin::rim);
        g.fillRoundedRectangle (bar, 2.5f);
        if (row.usual.known())
        {
            g.setColour (Skin::glass (3).withAlpha (0.5f));
            g.fillRoundedRectangle (bar.withX (x (row.usual.low)).withRight (x (row.usual.high)), 2.5f);
        }
        g.setColour (Skin::ivory);
        g.fillRoundedRectangle (juce::Rectangle<float> (3, 13).withCentre ({ x (row.at), bar.getCentreY() }), 1.5f);
    }
    const auto s = processor.settings();
    const double mixed = now.mixed (s);
    if (s.mix < 0.995) text ("With your sound at this Mix, clarity is " + (mixed > 40 ? juce::String ("over 40 dB") : fixed (mixed, 1) + " dB"), r.removeFromTop (20), left, Skin::muted, 12);
}
