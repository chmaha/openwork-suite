#include "Editor.h"

static juce::String number (float v, int places = 1) { return v <= -70 ? juce::String ("--") : juce::String (std::abs (v) < 0.05f ? 0.0f : v, places); }

// Map

void Map::refresh()
{
    const int now = processor.dynamics.written();
    if (now == seen && ++wait < 20) return;
    seen = now;
    wait = 0;
    repaint();
}

void Map::paint (juce::Graphics& g)
{
    g.fillAll (Skin::night);
    if (processor.view ("history", 0) != 0) return history (g);
    const auto& d = processor.dynamics;
    const auto area = getLocalBounds().toFloat().withTrimmedLeft (112).withTrimmedRight (24).withTrimmedTop (24).withTrimmedBottom (52);
    constexpr float left = 3, right = 27, low = -36, high = -4;
    const auto x = [&] (float v) { return juce::jmap (juce::jlimit (left, right, v), left, right, area.getX(), area.getRight()); };
    const auto y = [&] (float v) { return juce::jmap (juce::jlimit (low, high, v), low, high, area.getBottom(), area.getY()); };
    g.setFont (Skin::font (12));
    for (float v = low; v <= high; v += 4)
    {
        g.setColour (Skin::rim.withAlpha (0.45f));
        g.fillRect (area.getX(), y (v), area.getWidth(), 1.0f);
        g.setColour (Skin::muted);
        g.drawText (juce::String (juce::roundToInt (v)), juce::Rectangle<float> (6, y (v) - 8, 30, 16), juce::Justification::centredRight);
    }
    for (float v = 4; v <= 26; v += 2)
    {
        g.setColour (Skin::rim.withAlpha (0.45f));
        g.fillRect (x (v), area.getY(), 1.0f, area.getHeight());
        g.setColour (Skin::muted);
        g.drawText (juce::String (juce::roundToInt (v)), juce::Rectangle<float> (x (v) - 16, area.getBottom() + 10, 32, 16), juce::Justification::centred);
    }
    g.setColour (Skin::muted);
    g.drawText ("LUFS", juce::Rectangle<float> (8, 2, 60, 16), juce::Justification::left);
    g.drawText ("Dynamics: highest peak over the loudness of the whole piece, dB", juce::Rectangle<float> (area.getX(), area.getBottom() + 30, area.getWidth(), 16), juce::Justification::centred);
    g.setColour (Skin::faint);
    g.drawText ("denser", juce::Rectangle<float> (area.getX(), area.getBottom() + 30, 80, 16), juce::Justification::left);
    g.drawText ("livelier", juce::Rectangle<float> (area.getRight() - 80, area.getBottom() + 30, 80, 16), juce::Justification::right);

    const auto z = zone (processor, shelf);
    g.setColour (Skin::glass (3).withAlpha (0.05f));
    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x (z.least), area.getY(), x (z.most), area.getBottom()));
    if (z.any)
    {
        const auto r = juce::Rectangle<float>::leftTopRightBottom (x (z.least), y (z.high), x (z.most), y (z.low));
        g.setColour (Skin::glass (3).withAlpha (0.13f));
        g.fillRect (r);
        g.setColour (Skin::glass (3));
        g.drawRect (r, 1.3f);
        g.drawText ("Goal", r.withTrimmedLeft (8).translated (0, -18).withHeight (16), juce::Justification::left);
    }

    // How often each loudness and each dynamics occurred, and single moments of three seconds

    const auto violet = Skin::glass (4);
    int most = 1;
    for (int i = 0; i < openwork::Dynamics::levels; ++i) most = juce::jmax (most, d.countAt (i));
    g.setColour (violet.withAlpha (0.7f));
    for (int i = 0; i < openwork::Dynamics::levels; ++i)
    {
        const float v = openwork::Dynamics::loudnessOf (i), wide = 56 * (float) d.countAt (i) / (float) most;
        if (wide > 0 && v > low && v < high) g.fillRect (area.getX() - 10 - wide, y (v) - 2, wide, juce::jmax (2.0f, area.getHeight() / 64 - 1.5f));
    }
    std::array<int, 48> often {};
    const float slot = (right - left) / (float) often.size();
    for (int i = 0; i < openwork::Dynamics::bins; ++i)
        if (const float v = ((float) i + 0.5f) / 20; v > left && v < right) often[(size_t) juce::jmin ((int) often.size() - 1, (int) ((v - left) / slot))] += d.count (i);
    const int peak = juce::jmax (1, *std::max_element (often.begin(), often.end()));
    for (size_t i = 0; i < often.size(); ++i)
        if (const float tall = 56 * (float) often[i] / (float) peak; tall > 0)
            g.fillRect (x (left + slot * (float) i) + 0.75f, area.getBottom() - tall, area.getWidth() / (float) often.size() - 1.5f, tall);
    const int end = d.written(), count = juce::jmin (end, 1800);
    for (int i = end - count; i < end; i += 3)
    {
        const auto p = d.at (i);
        g.setColour (violet.withAlpha (0.2f + 0.6f * (float) (i - end + count) / (float) juce::jmax (1, count)));
        if (p.dynamics > left && p.dynamics < right && p.loudness > low && p.loudness < high) g.fillEllipse (juce::Rectangle<float> (6, 6).withCentre ({ x (p.dynamics), y (p.loudness) }));
    }
    if (processor.view ("goal", MeterProcessor::usual) == MeterProcessor::mine)
        for (size_t i = 0; i < shelf.records.size(); ++i)
        {
            const juce::Point<float> at (x (shelf.records[i].dynamics), y (shelf.records[i].loudness));
            g.setColour (Skin::glass (0));
            g.fillRect (juce::Rectangle<float> (14, 2).withCentre (at));
            g.fillRect (juce::Rectangle<float> (2, 14).withCentre (at));
            g.drawText (juce::String (i + 1), juce::Rectangle<float> (at.x + 7, at.y - 17, 20, 15), juce::Justification::left);
        }
    if (const float lively = d.overall(); lively > 0)
    {
        const juce::Point<float> at (x (lively), y (d.loud.whole));
        g.setColour (Skin::night.withAlpha (0.7f));
        g.drawEllipse (juce::Rectangle<float> (26, 26).withCentre (at), 7);
        g.setColour (Skin::ivory);
        g.drawEllipse (juce::Rectangle<float> (26, 26).withCentre (at), 3);
        g.setFont (Skin::font (14, Skin::medium));
        const bool turned = at.x > area.getRight() - 110;
        g.drawText ("Your music", juce::Rectangle<float> (turned ? at.x - 120 : at.x + 20, at.y - 9, 100, 18), turned ? juce::Justification::right : juce::Justification::left);
    }
    else
    {
        g.setColour (Skin::muted);
        g.setFont (Skin::font (20, Skin::light));
        g.drawText (d.loud.recent > -70 ? "Listening" : "Play your music", area, juce::Justification::centred);
    }
}

void Map::history (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat().withTrimmedLeft (48).withTrimmedRight (24).withTrimmedTop (24).withTrimmedBottom (48);
    std::vector<Moment> all;
    const int each = processor.trace.story.read (all);
    constexpr float low = -48, high = 0;
    const auto y = [&] (float v) { return juce::jmap (juce::jlimit (low, high, v), low, high, area.getBottom(), area.getY()); };
    g.setFont (Skin::font (12));
    for (float v = low; v <= high; v += 6)
    {
        g.setColour (Skin::rim.withAlpha (0.45f));
        g.fillRect (area.getX(), y (v), area.getWidth(), 1.0f);
        g.setColour (Skin::muted);
        g.drawText (juce::String (juce::roundToInt (v)), juce::Rectangle<float> (6, y (v) - 8, 32, 16), juce::Justification::centredRight);
    }
    const auto z = zone (processor, shelf);
    const double length = (double) all.size() * each / Trace::perSecond;
    if (all.size() < 8) return;
    const int columns = juce::jmax (1, (int) area.getWidth());
    juce::Path peaks, loud;
    peaks.startNewSubPath (area.getX(), area.getBottom());
    bool begun = false;
    for (int c = 0; c < columns; ++c)
    {
        const size_t from = all.size() * (size_t) c / (size_t) columns, to = juce::jmax (from + 1, all.size() * (size_t) (c + 1) / (size_t) columns);
        Moment m = all[from];
        for (size_t i = from; i < juce::jmin (to, all.size()); ++i) m = ::most (m, all[i]);
        const float px = area.getX() + (float) c;
        peaks.lineTo (px, y (juce::Decibels::gainToDecibels (m.out, -100.0f)));
        if (m.loud > -70) { begun ? loud.lineTo (px, y (m.loud)) : loud.startNewSubPath (px, y (m.loud)); begun = true; }
    }
    peaks.lineTo (area.getRight(), area.getBottom());
    peaks.closeSubPath();
    g.setColour (Skin::glass (4).withAlpha (0.35f));
    g.fillPath (peaks);
    if (z.any)
    {
        g.setColour (Skin::glass (3).withAlpha (0.4f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (area.getX(), y (z.high), area.getRight(), y (z.low)));
    }
    g.setColour (Skin::ivory);
    g.strokePath (loud, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved));
    const double steps[] { 1, 2, 5, 10, 20, 30, 60, 120, 300, 600, 1200, 1800, 3600 };
    double step = 7200;
    for (double s : steps) if (length / s <= 9) { step = s; break; }
    g.setColour (Skin::muted);
    for (double t = 0; t < length; t += step)
        g.drawText (juce::String ((int) t / 60) + ":" + juce::String ((int) t % 60).paddedLeft ('0', 2), juce::Rectangle<float> (area.getX() + (float) (t / length) * area.getWidth() - 24, area.getBottom() + 8, 48, 16), juce::Justification::centred);
    g.setColour (Skin::ivory);
    g.drawText ("Line: short-term loudness", juce::Rectangle<float> (area.getX(), area.getBottom() + 28, 200, 16), juce::Justification::left);
    g.setColour (Skin::glass (4));
    g.drawText ("Area: peaks", juce::Rectangle<float> (area.getX() + 180, area.getBottom() + 28, 120, 16), juce::Justification::left);
}

// Numbers

void Numbers::refresh (double passed)
{
    many = processor.speakers().surround() ? (size_t) processor.speakers().count : 2;
    for (size_t c = 0; c < many; ++c)
    {
        const float db = juce::jmax (-80.0f, juce::Decibels::gainToDecibels (many == 2 ? processor.peak (2 + (int) c) : processor.speakerOut ((int) c), -100.0f));
        level[c] = juce::jmax (db, level[c] - (float) (24 * passed));
        hold[c] = juce::jmax (db, hold[c] - (float) (4 * passed));
    }
    repaint();
}

juce::String Numbers::verdict() const
{
    const auto& d = processor.dynamics;
    const auto z = zone (processor, shelf);
    if (shelf.working()) return "Reading your recordings";
    if (shelf.message.isNotEmpty()) return shelf.message;
    if (d.loud.whole <= -70) return {};
    juce::StringArray say;
    if (z.any)
    {
        const float off = d.loud.whole < z.low ? d.loud.whole - z.low : d.loud.whole > z.high ? d.loud.whole - z.high : 0, from = d.loud.whole - z.middle;
        say.add (z.usual ? (off == 0 ? juce::String ("Loudness is usual for this music.") : "It is " + juce::String (std::abs (off), 1) + " LU " + (off < 0 ? "quieter" : "louder") + " than usual for this music.") : off == 0 ? juce::String ("Loudness meets the goal.") : z.mine ? "Loudness is " + juce::String (std::abs (off), 1) + " LU " + (off < 0 ? "below" : "above") + " your recordings." : "Loudness is " + juce::String (std::abs (from), 1) + " LU " + (from < 0 ? "below" : "above") + " the goal.");
    }
    if (const float lively = d.overall(); lively > 0)
    {
        const juce::String like = z.alike ? "your recordings" : "this music";
        say.add (lively < z.least ? (z.alike ? "It is denser than " : "It is denser than usual for ") + like + "." : lively > z.most ? (z.alike ? "It is livelier than " : "It is livelier than usual for ") + like + "." : (z.alike ? "Dynamics are like " : "Dynamics suit ") + like + ".");
    }
    if (const float top = processor.highestPeak(); top > (z.any && ! z.mine ? z.peak : 0) + 0.05f) say.add ("Peaks pass " + juce::String (juce::roundToInt (z.any && ! z.mine ? z.peak : 0)) + " dBTP.");
    return say.joinIntoString (" ");
}

void Numbers::paint (juce::Graphics& g)
{
    g.fillAll (Skin::panel);
    g.setColour (Skin::rim);
    g.fillRect (0, 0, 1, getHeight());
    const auto& d = processor.dynamics;
    const auto& l = d.loud;
    const auto z = zone (processor, shelf);
    auto area = getLocalBounds().toFloat().reduced (22, 16);

    // Integrated loudness

    const bool heard = l.whole > -70, meets = z.any && heard && l.whole >= z.low && l.whole <= z.high, over = z.any && heard && l.whole > z.high;
    const auto tint = meets ? Skin::glass (3) : over ? Skin::glass (0) : Skin::ivory;
    auto head = area.removeFromTop (22);
    g.setFont (Skin::font (15, Skin::medium));
    g.setColour (Skin::muted);
    g.drawText ("Integrated loudness", head, juce::Justification::left);
    const int s = (int) l.seconds;
    g.setFont (Skin::font (13));
    g.setColour (l.paused ? Skin::glass (0) : Skin::faint);
    g.drawText ((l.paused ? "paused, " : "") + juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2), head, juce::Justification::right);
    auto big = area.removeFromTop (78);
    g.setColour (tint);
    g.setFont (Skin::font (74, Skin::medium));
    g.drawText (number (l.whole), big.withTrimmedRight (92), juce::Justification::centredLeft);
    auto unit = big.removeFromRight (100).withTrimmedTop (18);
    g.setColour (Skin::muted);
    g.setFont (Skin::font (17));
    g.drawText ("LUFS", unit.removeFromTop (22), juce::Justification::right);
    if (z.any && heard && ! z.mine)
    {
        const float off = l.whole - z.middle;
        g.setColour (tint);
        g.setFont (Skin::font (z.usual ? 13.5f : 17.0f, Skin::medium));
        g.drawText (z.usual ? number (z.low) + " to " + number (z.high) : (off > 0.05f ? "+" : "") + number (off) + " LU", unit.removeFromTop (24), juce::Justification::right);
    }
    area.removeFromTop (6);
    const auto words = area.removeFromBottom (44);
    g.setColour (Skin::ivory.withAlpha (0.85f));
    g.setFont (Skin::font (13.5f));
    g.drawFittedText (verdict(), words.toNearestInt(), juce::Justification::centredLeft, 2, 1.0f);
    area.removeFromBottom (8);

    // Bars

    auto bars = area.removeFromLeft (152);
    area.removeFromLeft (20);
    const float top = bars.getY() + 20, foot = bars.getBottom();
    constexpr float low = -48, high = 0;
    const auto y = [&] (float v) { return juce::jmap (juce::jlimit (low, high, v), low, high, foot, top); };
    const auto bar = [&] (int i, const char* name, float v, float held)
    {
        const bool thin = i < 0;
        const float each = 40.0f / (float) many;
        const auto b = thin ? juce::Rectangle<float> (bars.getX() + (float) (-1 - i) * each, top, each * 0.75f, foot - top) : juce::Rectangle<float> (bars.getX() + (float) i * 22 + (i > 1 ? 10.0f : 0.0f), top, 18, foot - top);
        g.setColour (Skin::muted);
        g.setFont (Skin::font (12.5f));
        if (! thin) g.drawText (name, b.withY (bars.getY()).withHeight (16).expanded (4, 0), juce::Justification::centred);
        g.setColour (Skin::raised);
        const float round = thin ? b.getWidth() / 3 : 3.0f;
        g.fillRoundedRectangle (b, round);
        juce::ColourGradient light (Skin::glass (2), 0, top, Skin::glass (4), 0, foot, false);
        const float mark = z.any && i > 1 ? z.middle : i > 1 ? -14.0f : -9.0f, at = juce::jlimit (0.04f, 0.96f, (y (mark) - top) / (foot - top));
        light.addColour (juce::jmax (0.01f, at - 0.04f), Skin::glass (0));
        light.addColour (at + 0.03f, Skin::glass (3));
        g.setGradientFill (light);
        if (v > low) g.fillRoundedRectangle (b.withTop (y (v)), round);
        g.setColour (Skin::ivory.withAlpha (0.9f));
        if (held > low) g.fillRect (b.withTop (y (held)).withHeight (1.6f));
    };
    if (many == 2)
    {
        bar (0, "L", level[0], hold[0]);
        bar (1, "R", level[1], hold[1]);
    }
    else
    {
        for (size_t c = 0; c < many; ++c) bar (-1 - (int) c, "", level[c], hold[c]);
        g.setColour (Skin::muted);
        g.setFont (Skin::font (12.5f));
        g.drawText ("Peaks", bars.withHeight (16).withWidth (40), juce::Justification::centred);
    }
    bar (2, "M", l.momentary, l.topMomentary);
    bar (3, "S", l.recent, l.topRecent);
    bar (4, "I", l.whole, -100);
    g.setFont (Skin::font (11));
    for (float v = low; v <= high; v += 6)
    {
        g.setColour (Skin::faint);
        g.drawText (juce::String (juce::roundToInt (v)), juce::Rectangle<float> (bars.getRight() - 30, juce::jlimit (top - 4, foot - 12, y (v) - 7), 30, 14), juce::Justification::centredRight);
    }
    if (z.any)
    {
        g.setColour (Skin::ivory);
        if (z.usual) for (float v : { z.low, z.high }) g.fillRect (bars.getX() + 52, y (v) - 0.75f, 66.0f, 1.5f);
        else g.fillRect (bars.getX() + 52, y (z.middle) - 0.75f, 66.0f, 1.5f);
    }

    // Other numbers

    const float peak = processor.highestPeak(), limit = z.any && ! z.mine ? z.peak : 0;
    const float lively = d.overall();
    const bool hot = peak > limit + 0.05f;
    struct Row { const char* name; juce::String text, side; juce::Colour tint; };
    const Row rows[] {
        { "Short term", number (l.recent), l.topRecent > -70 ? "max " + number (l.topRecent) : juce::String(), Skin::ivory },
        { "Momentary", number (l.momentary), l.topMomentary > -70 ? "max " + number (l.topMomentary) : juce::String(), Skin::ivory },
        { "Loudness range", l.seconds < 10 ? juce::String ("--") : juce::String (l.range.load(), 1), "LU", Skin::ivory },
        { "Dynamics", lively > 0 ? juce::String (lively, 1) : juce::String ("--"), juce::String (z.least, z.least == std::round (z.least) ? 0 : 1) + " to " + juce::String (z.most, z.most == std::round (z.most) ? 0 : 1) + " dB", lively <= 0 ? Skin::ivory : lively >= z.least && lively <= z.most ? Skin::glass (3) : lively < z.least ? Skin::glass (0) : Skin::ivory },
        { "True peak max", number (peak), many > 2 && peak > -70 ? "dBTP at " + processor.speakers().labels[d.loudest] : juce::String ("dBTP"), hot ? Skin::glass (peak > 0.005f ? 2 : 0) : Skin::ivory } };
    const float each = area.getHeight() / 5;
    for (const auto& [name, text, side, colour] : rows)
    {
        auto r = area.removeFromTop (each);
        g.setColour (Skin::muted);
        g.setFont (Skin::font (13.5f));
        g.drawText (name, r.removeFromTop (17), juce::Justification::left);
        r = r.removeFromTop (36);
        g.setColour (colour);
        g.setFont (Skin::font (31, Skin::medium));
        g.drawText (text, r, juce::Justification::centredLeft);
        g.setColour (Skin::muted);
        g.setFont (Skin::font (13));
        g.drawText (side, r, juce::Justification::centredRight);
    }
}
