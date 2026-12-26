#include "Pane.h"

namespace openwork::analyser
{
using Just = juce::Justification;
using juce::Colour;

static Colour lit (float v, float reference) { return v > reference + 9 ? Skin::glass (2) : v > reference ? Skin::glass (0) : v > reference - 12 ? Skin::glass (3) : Skin::glass (1); }

class LoudPane : public Pane
{
public:
    using Pane::Pane;
    double reads (size_t i) const override { return std::array { topRecent, top, truth, sample, livelyAll, lively }[i]; }
    void advance (double, const Sound&) override
    {
        const auto& l = p.loudIn;
        now = l.momentary;
        recent = l.recent;
        whole = l.whole;
        range = l.range;
        rangeLow = l.rangeLow;
        rangeHigh = l.rangeHigh;
        top = l.topMomentary;
        topRecent = l.topRecent;
        const auto most = [&] (const auto& all) { float v = 0; for (int c = 0; c < p.channels(); ++c) v = juce::jmax (v, all[(size_t) c].load()); return v > 1e-5f ? 20 * std::log10 (v) : -100.0f; };
        for (size_t c = 0; c < 2; ++c) { const auto db = [] (float v) { return v > 1e-5f ? 20 * std::log10 (v) : -100.0f; }; apart[c] = db (p.highest[c]); apart[c + 2] = db (p.sampled[c]); }
        truth = most (p.highest);
        lively = recent > -70 ? p.dynamics.recent.load() : -1;
        livelyAll = p.dynamics.overall();
        sample = most (p.sampled);
        const int n = p.moments();
        if (n < filled) { filled = 0; past.clear(); counts.fill (0); }
        filled = juce::jmax (filled, n - AnalyserProcessor::stored + 1);
        for (; filled < n; ++filled)
        {
            const auto m = p.moment (filled);
            past.push_back (m);
            for (int s = 0; s < 2; ++s)
                if (const float v = s == 0 ? m.recent : m.momentary; v > -70) ++counts[(size_t) s * bins + (size_t) juce::jlimit (0, bins - 1, (int) (v + 60))];
        }
        if (past.size() > 7000) past.erase (past.begin(), past.begin() + 1000);
    }

    void draw (juce::Graphics& g, float W, float H, float s) override
    {
        const float reference = (float) get (loudGoal);
        const bool units = get (loudUnit) == 1;
        const auto say = [&] (float v) { return v <= -70 ? pen::number (-100) : (units && v > reference ? "+" : "") + pen::number (units ? v - reference : v); };
        const juce::String unit = units ? ", LU" : ", LUFS";
        const auto peak = [] (float v) { return v <= -100 ? pen::number (-100) : (v > 0.04f ? "+" : "") + pen::number (v); };
        struct Row { juce::String name, value; bool bad = false; juce::String longer = {}; };
        const auto pair = [&] (size_t i) { return p.channels() == 2 ? peak (apart[i]) + "  " + peak (apart[i + 1]) : juce::String(); };
        const Row total { "Integrated" + unit, say (whole) }, slow { "Short-term", say (recent) }, quick { "Momentary", say (now) }, spread { "Range", range > 0 ? pen::number (range) + " LU" : pen::number (-100) };
        std::vector<Row> rows { total, slow, quick, spread };
        const bool wide = W > H * 1.25f, both = get (loudMost) != 0 && (wide ? W > 290 && H > 110 : W > 150 && H > 210);
        if (both) rows = { total, spread, slow, { "Short-term max", say (topRecent) }, quick, { "Momentary max", say (top) }, { "True peak max, dBTP", peak (truth), truth > (float) get (trueTop), pair (0) }, { "Peak max, dBFS", peak (sample), sample >= 0, pair (2) } };
        const auto gap = [] (float v) { return v < 0 ? pen::number (-100) : pen::number (v) + " dB"; };
        if (both && get (loudLive) != 0 && H > (wide ? 150.0f : 290.0f))
            for (const auto& r : { Row { "Dynamics", gap (livelyAll) }, Row { "Dynamics now", gap (lively) } }) rows.push_back (r);
        const int across = wide && ! both ? 1 : 2, down = (int) rows.size() / across;
        juce::Rectangle<float> all (W, H), pic;
        const float each = wide ? juce::jmin (62.0f, H / (float) down) : juce::jlimit (24.0f, 58.0f, H * (rows.size() > 8 ? 0.09f : both ? 0.11f : 0.16f));
        auto text = wide ? all.removeFromLeft (both ? juce::jlimit (190.0f, 290.0f, W * 0.5f) : juce::jlimit (96.0f, 168.0f, W * 0.34f)) : all.removeFromBottom (each * (float) down + 4);
        pic = all;
        const float first = wide ? text.getCentreY() - each * (float) down / 2 : text.getY(), column = (text.getWidth() - 12) / (float) across;
        for (int i = 0; i < (int) rows.size(); ++i)
        {
            const float x = 12 + (float) (i % across) * column, y = first + (float) (i / across) * each;
            pen::text (g, rows[(size_t) i].name, x, y + each * 0.2f, juce::jlimit (9.0f, 11.5f, each * 0.23f), pen::dim);
            const auto& row = rows[(size_t) i];
            const float size = each * (i == 0 && wide ? 0.5f : 0.44f);
            const bool fits = row.longer.isNotEmpty() && juce::GlyphArrangement::getStringWidth (Skin::font (size, Skin::light), row.longer) < column - 8;
            pen::text (g, fits ? row.longer : row.value, x, y + each * 0.6f, size, row.bad ? Skin::glass (2) : Skin::ivory, Just::left, Skin::light);
        }
        pic = pic.reduced (6);
        const int view = get (loudView);
        if (pic.getWidth() < 40 || pic.getHeight() < 40) return;
        if (view == 0) radar (g, pic, reference, units, s);
        else if (view == 1) history (g, pic, reference, units);
        else often (g, pic, reference, units);
        swap = {};
        if (view == 2 || pic.getWidth() < 90 || pic.getHeight() < 90) return;
        swap = juce::Rectangle<float> (22, 18).withPosition (pic.getRight() - 22, pic.getY() - 3);
        const bool hot = swap.contains (over);
        g.setColour (hot ? Skin::rim : Colour (0xff131626));
        g.fillRoundedRectangle (swap, 5);
        g.setColour (hot ? Skin::ivory : pen::dim);
        const auto c = swap.getCentre();
        if (view == 1) { g.drawEllipse (c.x - 5, c.y - 5, 10, 10, 1.2f); g.drawLine (c.x, c.y, c.x + 3.5f, c.y - 3.5f, 1.2f); return; }
        juce::Path wave;
        wave.startNewSubPath (c.x - 6, c.y + 3);
        for (const auto& [dx, dy] : { std::pair { -3.0f, -2.0f }, { 0.0f, 1.0f }, { 3.0f, -4.0f }, { 6.0f, 0.0f } }) wave.lineTo (c.x + dx, c.y + dy);
        g.strokePath (wave, juce::PathStrokeType (1.3f));
    }

    int button (juce::Point<float> at) const override { return swap.contains (at) ? 0 : -1; }
    void press (int) override { p.choose (loudView, 1 - juce::jlimit (0, 1, get (loudView))); }
    juce::String words() const override { return swap.contains (over) ? get (loudView) == 1 ? "Show the radar" : "Show the moving graph" : ""; }

private:
    float at (const AnalyserProcessor::Moment& m) const { return get (loudSource) == 1 ? m.momentary : m.recent; }

    void radar (juce::Graphics& g, juce::Rectangle<float> a, float reference, bool units, float s)
    {
        const float above = get (loudWide) ? 18.0f : 9.0f, low = reference - 2 * above, high = reference + above, r = juce::jmin (a.getWidth(), a.getHeight()) / 2 - 7, inner = r - 9;
        const auto c = a.getCentre();
        const auto far = [&] (float v) { return inner * juce::jlimit (0.0f, 1.0f, (v - low) / (high - low)); };
        const int each = 3, wedges = get (loudTime) * 10 / each, done = filled / each, size = juce::roundToInt (inner * 2 * s);
        const std::array<int, 7> key { wedges, done, size, get (loudSource), (int) reference, (int) above, (int) past.size() < each ? 0 : 1 };
        if (key != drawn && size > 8)
        {
            drawn = key;
            if (disc.getWidth() != size) disc = juce::Image (juce::Image::ARGB, size, size, true, juce::SoftwareImageType());
            else disc.clear (disc.getBounds());
            juce::Graphics d (disc);
            d.addTransform (juce::AffineTransform::scale (s));
            const float turn = juce::MathConstants<float>::twoPi / (float) wedges;
            for (int i = juce::jmin (wedges - 1, done); --i >= 0;)
            {
                float v = -100;
                for (int k = 0; k < each; ++k)
                    if (const int q = (int) past.size() - 1 - filled % each - i * each - k; q >= 0) v = juce::jmax (v, at (past[(size_t) q]));
                if (v <= low) continue;
                const float from = turn * (float) ((done - 1 - i) % wedges);
                juce::Path wedge;
                wedge.addPieSegment (juce::Rectangle<float> (2 * far (v), 2 * far (v)).withCentre ({ inner, inner }), from, from + turn * 1.15f, 0);
                d.setColour (Colour (0xff10121f).interpolatedWith (lit (v, reference), 0.92f * (1 - 0.8f * (float) i / (float) wedges)));
                d.fillPath (wedge);
            }
        }
        g.setColour (Colour (0xff10121f));
        g.fillEllipse (juce::Rectangle<float> (2 * inner, 2 * inner).withCentre (c));
        if (disc.isValid()) { g.setOpacity (1); g.drawImage (disc, juce::Rectangle<float> (2 * inner, 2 * inner).withCentre (c)); }
        for (float v = low + above / 3; v < high; v += above / 3)
        {
            const bool main = std::abs (v - reference) < 0.1f;
            g.setColour (main ? Skin::ivory.withAlpha (0.45f) : Skin::ivory.withAlpha (0.1f));
            g.drawEllipse (juce::Rectangle<float> (2 * far (v), 2 * far (v)).withCentre (c), main ? 1.3f : 1.0f);
            if (inner > 70 && (main || std::abs (std::remainder (v - reference, above)) < 0.1f)) pen::text (g, pen::number (units ? v - reference : v, 0), c.x + 3, c.y - far (v) - 6, 9.5f, main ? Skin::ivory : pen::soft);
        }
        const float hand = juce::MathConstants<float>::twoPi * (float) (filled % (wedges * each)) / (float) (wedges * each);
        g.setColour (Skin::ivory.withAlpha (0.5f));
        g.drawLine ({ c, c.getPointOnCircumference (inner, hand) }, 1);
        for (int i = 0; i < 60; ++i)
        {
            const float t = (float) i / 60, v = low + t * (high - low), from = juce::degreesToRadians (-135 + 270 * t);
            juce::Path tick;
            tick.addCentredArc (c.x, c.y, r, r, 0, from, from + juce::degreesToRadians (3.4f), true);
            g.setColour (v < now ? lit (v, reference) : Colour (0xff1c2036));
            g.strokePath (tick, juce::PathStrokeType (6));
        }
    }

    // Drawn like the graph in the reports of the Meter. It grows from the left, then moves

    void history (juce::Graphics& g, juce::Rectangle<float> a, float reference, bool units)
    {
        const float above = get (loudWide) ? 18.0f : 9.0f, low = reference - 2 * above, high = reference + above, step = above / 3;
        a.removeFromTop (16);
        auto plot = a.withTrimmedLeft (26).withTrimmedBottom (17).withTrimmedTop (4);
        const bool bracket = plot.getWidth() > 300, side = plot.getWidth() > 170;
        if (bracket) plot.removeFromRight (22);
        auto bars = side ? plot.removeFromRight (juce::jlimit (30.0f, 76.0f, plot.getWidth() * 0.16f)).withTrimmedLeft (8) : juce::Rectangle<float>();
        const auto y = [&] (float v) { return juce::jmap (juce::jlimit (low, high, v), low, high, plot.getBottom(), plot.getY()); };
        const int many = get (loudTime) * 10, end = juce::jmax (many, filled), start = end - many;
        const auto x = [&] (double at) { return plot.getX() + (float) ((at - start) / many) * plot.getWidth(); };
        const auto across = [&] (float v, float tall) { g.fillRect (plot.getX(), y (v) - tall / 2, plot.getWidth(), tall); if (side) g.fillRect (bars.getX(), y (v) - tall / 2, bars.getWidth(), tall); };

        int every = 1;
        for (int s : { 1, 2, 5, 10, 15, 30, 60, 120, 300 }) if ((every = s) * 10.0f / (float) many * plot.getWidth() > 52) break;
        for (int t = (start / (every * 10)) * every; t * 10 <= end; t += every)
        {
            const float at = x (t * 10);
            if (at < plot.getX() - 0.5f) continue;
            g.setColour (pen::line);
            g.fillRect (at, plot.getY(), 1.0f, plot.getHeight());
            if (at < plot.getRight() - 12) pen::text (g, juce::String (t / 60) + ":" + juce::String (t % 60).paddedLeft ('0', 2), juce::jmax (at, plot.getX() + 9), a.getBottom() - 6, 9.5f, pen::soft, Just::horizontallyCentred);
        }
        float before = 1e6f;
        for (float v = low; v <= high + 0.1f; v += step)
        {
            const bool main = std::abs (v - reference) < 0.1f;
            g.setColour (main ? Skin::glass (3).withAlpha (0.55f) : pen::line);
            across (v, 1);
            if (before - y (v) < 13 && ! main) continue;
            before = y (v);
            pen::text (g, pen::number (units ? v - reference : v, 0), plot.getX() - 6, y (v), 9.5f, main ? Skin::glass (3) : pen::soft, Just::right);
        }

        const int base = filled - (int) past.size(), group = juce::jmax (1, (int) ((float) many / juce::jmax (60.0f, plot.getWidth())));
        const auto curve = [&] (bool momentary)
        {
            juce::Path path;
            bool open = false;
            for (int i = (juce::jmax (start, base) + group - 1) / group * group; i + group <= filled; i += group)
            {
                float v = -100;
                for (int k = 0; k < group; ++k) { const auto& m = past[(size_t) (i + k - base)]; v = juce::jmax (v, momentary ? m.momentary : m.recent); }
                if (v <= -70 || i < (momentary ? 4 : 30)) { open = false; continue; }
                const float at = x (i + group);
                open ? path.lineTo (at, y (v)) : path.startNewSubPath (at, y (v));
                open = true;
            }
            return path;
        };
        g.setColour (Skin::glass (0).withAlpha (0.85f));
        g.strokePath (curve (true), juce::PathStrokeType (1.1f));
        g.setColour (Skin::glass (4));
        g.strokePath (curve (false), juce::PathStrokeType (2.2f, juce::PathStrokeType::curved));
        if (side)
        {
            const int two = 2, first = (int) std::floor (low), rows = (int) (high - low) / two;
            const auto sum = [&] (int r) { int v = 0; for (int k = 0; k < two; ++k) if (const int i = first + r * two + k + 60; i >= 0 && i < bins) v += counts[(size_t) i]; return v; };
            int most = 1;
            for (int r = 0; r < rows; ++r) most = juce::jmax (most, sum (r));
            g.setColour (Skin::glass (4).withAlpha (0.8f));
            for (int r = 0; r < rows; ++r)
                if (const int n = sum (r); n > 0)
                {
                    const float upper = y ((float) (first + (r + 1) * two)), lower = y ((float) (first + r * two));
                    g.fillRoundedRectangle (bars.getX(), upper + 0.5f, juce::jmax (2.0f, bars.getWidth() * (float) n / (float) most), juce::jmax (1.0f, lower - upper - 1), 1.5f);
                }
            if (bars.getWidth() > 48) pen::text (g, "How often", bars.getX(), a.getBottom() - 6, 9.5f, pen::soft);
        }
        if (bracket && range > 0)
        {
            const float at = a.getRight() - 9, upper = y (rangeHigh), lower = y (rangeLow);
            g.setColour (pen::soft);
            g.fillRect (at - 0.75f, upper, 1.5f, lower - upper);
            for (float v : { upper, lower }) g.fillRect (at - 4, v - 0.75f, 8.0f, 1.5f);
            pen::text (g, "LRA", at, a.getBottom() - 6, 9.5f, pen::soft, Just::horizontallyCentred);
        }
        if (whole > low)
        {
            g.setColour (Skin::ivory);
            const float dash[] { 4, 3 };
            g.drawDashedLine ({ plot.getX(), y (whole), side ? bars.getRight() : plot.getRight(), y (whole) }, dash, 2, 1.2f);
        }
        if (a.getWidth() <= 300) return;
        float at = plot.getX();
        for (const auto& [words, ink] : { std::pair { "Short-term", Skin::glass (4) }, { "Momentary", Skin::glass (0) }, { "Integrated", Skin::ivory }, { "Reference", Skin::glass (3) } })
        {
            g.setColour (ink);
            g.fillRect (at, a.getY() - 9, 9.0f, 2.0f);
            pen::text (g, words, at + 13, a.getY() - 8, 9.5f, pen::dim);
            at += 21 + juce::GlyphArrangement::getStringWidth (Skin::font (9.5f), words);
        }
    }

    void often (juce::Graphics& g, juce::Rectangle<float> a, float reference, bool units)
    {
        const float above = get (loudWide) ? 18.0f : 9.0f, low = reference - 2 * above, high = reference + above, base = a.getBottom() - 16;
        const size_t from = get (loudSource) == 1 ? bins : 0;
        int most = 1;
        for (size_t i = 0; i < bins; ++i) most = juce::jmax (most, counts[from + i]);
        const float each = a.getWidth() / (high - low);
        for (int v = (int) low; v < (int) high; ++v)
        {
            const int i = v + 60;
            const float x = a.getX() + ((float) v - low) * each;
            if (i >= 0 && i < bins)
            {
                const float tall = (float) counts[from + (size_t) i] / (float) most * (base - a.getY() - 6);
                g.setColour (lit ((float) v + 0.5f, reference));
                g.fillRect (x + 0.5f, base - tall, juce::jmax (1.0f, each - 1), tall);
            }
            if (v % 6 == 0) pen::text (g, pen::number (units ? (float) v - reference : (float) v, 0), x, a.getBottom() - 6, 9.5f, pen::soft, Just::horizontallyCentred);
        }
        g.setColour (pen::line);
        g.fillRect (a.getX(), base, a.getWidth(), 1.0f);
        g.setColour (Skin::ivory.withAlpha (0.5f));
        g.fillRect (a.getX() + (reference - low) * each, a.getY(), 1.0f, base - a.getY());
    }

    static constexpr int bins = 70;
    float now = -100, recent = -100, whole = -100, range = 0, lively = -1, livelyAll = -1, rangeLow = -100, rangeHigh = -100, top = -100, topRecent = -100, truth = -100, sample = -100;
    juce::Rectangle<float> swap;
    std::array<float, 4> apart { -100, -100, -100, -100 };
    std::vector<AnalyserProcessor::Moment> past;
    std::array<int, 2 * bins> counts {};
    int filled = 0;
    std::array<int, 7> drawn {};
    juce::Image disc;
};

// Bars for each channel

class BarPane : public Pane
{
public:
    BarPane (AnalyserProcessor& a, bool average) : Pane (a), k (average) { level.fill (-100); peak.fill (-100); hold.fill (0); }
    void restart() override { peak.fill (-100); tallest = -100; }
    double reads (size_t c) const override { return level[c]; }
    void advance (double passed, const Sound&) override
    {
        const int n = p.channels();
        for (size_t c = 0; c < (size_t) n; ++c)
        {
            float v = 0;
            if (k)
            {
                level[c] = p.averages[c].take (v) ? analyser::level (v) : idle > 0.3 ? level[c] - (float) passed * 30 : level[c];
                const float to = p.peaks[c].take (v) ? analyser::level (v) : -200;
                if (to >= peak[c]) { peak[c] = to; hold[c] = 0.5f; }
                else if (hold[c] > 0) hold[c] -= (float) passed;
                else peak[c] = juce::jmax (-100.0f, peak[c] - 15 * (float) passed);
                tallest = juce::jmax (tallest, to);
            }
            else
            {
                const float to = p.tops[c].take (v) ? analyser::level (v) : -200;
                level[c] = juce::jmax (to, level[c] - 20 / 1.7f * (float) passed, -100.0f);
                peak[c] = analyser::level (p.highest[c]);
            }
        }
        const int seen = p.moments();
        idle = seen == last ? idle + passed : 0;
        last = seen;
    }

    void draw (juce::Graphics& g, float W, float H, float) override
    {
        const int n = p.channels(), scaleOf = get (kScale) == 0 ? 12 : get (kScale) == 1 ? 14 : 20;
        const float shift = k ? (float) scaleOf : 0, low = k ? -40.0f : -48.0f, high = k ? (float) scaleOf : 3.0f, limit = (float) get (trueTop);
        const bool numbers = ! k || get (kEvery) != 0;
        const float top = numbers ? 24.0f : 10.0f, base = H - 22, room = W - 44;
        const auto y = [&] (float v) { return juce::jmap (juce::jlimit (low, high, v), low, high, base, top); };
        const float wide = juce::jlimit (3.0f, 46.0f, room / (float) n - 5), all = wide * (float) n + 5 * (float) (n - 1), x0 = (W - all) / 2 - 12;
        const auto& labels = p.speakers().labels;
        for (int i = 0; i < n; ++i)
        {
            const auto c = (size_t) i;
            const float x = x0 + (float) i * (wide + 5), v = level[c] + shift, m = peak[c] + shift;
            g.setColour (pen::hollow);
            g.fillRect (x, top, wide, base - top);
            const auto part = [&] (float a, float b, Colour colour) { const float t = juce::jmin (b, v); if (t > a) { g.setColour (colour); g.fillRect (x, y (t), wide, y (a) - y (t)); } };
            if (k) { part (low, 0, Skin::glass (3)); part (0, 4, Skin::glass (0)); part (4, high, Skin::glass (2)); }
            else { part (low, -18, Skin::glass (6)); part (-18, -6, Skin::glass (3)); part (-6, limit, Skin::glass (0)); part (limit, high, Skin::glass (2)); }
            if (m > low) { g.setColour (! k && peak[c] > limit ? Skin::glass (2) : Skin::ivory); g.fillRect (x, y (m) - 1, wide, 1.8f); }
            if (wide >= 14 || n < 3) pen::text (g, n == 1 ? juce::String ("M") : labels[i], x + wide / 2, H - 10, 10.5f, pen::dim, Just::horizontallyCentred);
            if (numbers && n < 3) pen::text (g, pen::number (k ? v : peak[c]), x + wide / 2, 12, 12, ! k && peak[c] > limit ? Skin::glass (2) : Skin::ivory, Just::horizontallyCentred, Skin::bold);
        }
        if (numbers && n > 2)
        {
            int loudest = 0;
            for (int i = 1; i < n; ++i) if ((k ? level : peak)[(size_t) i] > (k ? level : peak)[(size_t) loudest]) loudest = i;
            pen::text (g, labels[loudest] + "  " + pen::number ((k ? level : peak)[(size_t) loudest] + shift), W / 2, 12, 12, ! k && peak[(size_t) loudest] > limit ? Skin::glass (2) : Skin::ivory, Just::horizontallyCentred, Skin::bold);
        }
        float last = -100;
        for (float v : k ? std::vector<float> { (float) scaleOf, 4, 0, -4, -10, -20, -30, -40 } : std::vector<float> { 3, 0, -3, -6, -12, -18, -24, -36, -48 })
        {
            if (y (v) - last < 11) continue;
            last = y (v);
            pen::text (g, (v > 0 ? "+" : "") + pen::number (v, 0), x0 + all + 7, y (v), 10, v == 0 ? Skin::ivory : pen::soft);
            g.setColour (Colour (0xff06070d).withAlpha (0.45f));
            g.fillRect (x0, y (v), all, 1.0f);
        }
        if (k) { if (x0 > 36) pen::text (g, "K-" + juce::String (scaleOf), 8, H - 10, 10.5f, pen::dim); }
        else { g.setColour (Skin::glass (2).withAlpha (0.8f)); g.fillRect (x0 - 4, y (limit), all + 8, 1.0f); }
    }

private:
    bool k;
    std::array<float, Speakers::most> level {}, peak {}, hold {};
    float tallest = -100;
    double idle = 0;
    int last = 0;
};

// Needles. The scales follow the standards, in volts or in decibels, and the needle turns 90 degrees

float Pane::turn (int style, double above)
{
    if (style < 0) return (float) (std::pow (10.0, above / 20) / 1.41254);
    if (style == 3) return (float) juce::jmax (0.0, (above + 36) / 48);
    if (style == 2) return (float) juce::jmax (0.0, std::pow (2.002353 * std::pow (10.0, (above - 15) / 20), 0.25) - 0.1885);
    const double v = 3.17 * std::pow (10.0, (above - 18) / 20);
    return (float) (v < 0.1 ? 0.855 * v : 0.3 * std::log (v) + 0.77633);
}

class NeedlePane : public Pane
{
public:
    NeedlePane (AnalyserProcessor& a, bool programme) : Pane (a), ppm (programme) {}
    void advance (double passed, const Sound&) override
    {
        const int seen = p.moments();
        idle = seen == last ? idle + passed : 0;
        last = seen;
        for (size_t c = 0; c < 2; ++c)
            if (! (ppm ? p.programme : p.swing)[c].take (at[c]) && idle > 0.3) at[c] *= (float) std::exp (-6 * passed);
    }

    double reads (size_t c) const override { return at[c] > 0 ? analyser::level (at[c]) - (float) get (ppm ? needleTest : vuZero) : -200; }

    void draw (juce::Graphics& g, float W, float H, float s) override
    {
        const int style = ppm ? get (needleStyle) : -1;
        const bool one = (ppm ? get (needleOne) : get (vuOne)) != 0 || p.channels() == 1, both = ppm && one && p.channels() > 1;
        const float gap = 8;
        juce::Rectangle<float> all = juce::Rectangle<float> (W, H).reduced (gap);
        if (one) return dial (g, all, style, 0, both, both ? style == 4 ? "Middle and sides" : "Left and right" : p.channels() == 1 ? "Mono" : "Left + right", s);
        const auto fit = [] (juce::Rectangle<float> r) { return juce::jmin (r.getWidth() / 300, r.getHeight() / 170); };
        const auto beside = all.withWidth ((all.getWidth() - gap) / 2), under = all.withHeight ((all.getHeight() - gap) / 2);
        const bool row = fit (beside) >= fit (under);
        const auto first = row ? beside : under, second = row ? first.withRightX (all.getRight()) : first.withBottomY (all.getBottom());
        dial (g, first, style, 0, false, style == 4 ? "Middle" : "Left", s);
        dial (g, second, style, 1, false, style == 4 ? "Sides" : "Right", s);
    }

private:
    struct Face { juce::Image image; juce::String key; };

    void dial (juce::Graphics& g, juce::Rectangle<float> a, int style, size_t c, bool both, const juce::String& name, float s)
    {
        a = a.withSizeKeepingCentre (juce::jmin (a.getWidth(), a.getHeight() * 1.9f), juce::jmin (a.getHeight(), a.getWidth() * 0.66f));
        if (a.getWidth() < 30 || a.getHeight() < 20) return;
        const bool cream = style < 0 && get (vuDark) == 0;
        const float z = juce::jmin (a.getWidth() / 300, a.getHeight() / 170);
        auto& face = faces[c];
        const auto key = juce::String (style) + "|" + name + "|" + a.toString() + "|" + juce::String (s) + (cream ? "c" : "d") + juce::String (get (ppm ? needleTest : vuZero));
        if (face.key != key)
        {
            face.key = key;
            face.image = juce::Image (juce::Image::ARGB, juce::jmax (1, juce::roundToInt (a.getWidth() * s)), juce::jmax (1, juce::roundToInt (a.getHeight() * s)), true, juce::SoftwareImageType());
            juce::Graphics d (face.image);
            d.addTransform (juce::AffineTransform::scale (s));
            plate (d, a.withZeroOrigin(), z, style, cream, name);
        }
        g.setOpacity (1);
        g.drawImage (face.image, a);
        const juce::Graphics::ScopedSaveState keep (g);
        g.reduceClipRegion (a.toNearestInt());
        const auto pivot = centre (a, z);
        const auto hand = [&] (size_t i, Colour colour)
        {
            const float t = juce::degreesToRadians (-45 + 90 * juce::jlimit (-0.03f, 1.06f, turn (style, reads (i))));
            const auto from = pivot.getPointOnCircumference (48 * z, t), to = pivot.getPointOnCircumference (176 * z, t);
            g.setColour (juce::Colours::black.withAlpha (0.25f));
            g.drawLine ({ from.translated (2.5f * z, 2.5f * z), to.translated (2.5f * z, 2.5f * z) }, 2.4f * z);
            g.setColour (colour);
            g.drawLine ({ from, to }, 2 * z);
        };
        if (both) { hand (1, style == 4 ? Skin::glass (0) : Skin::glass (3)); hand (0, style == 4 ? juce::Colours::white : Skin::glass (2)); }
        else hand (c, cream ? Colour (0xff1a1512) : ppm ? juce::Colours::white : Skin::glass (5));
        g.setColour (cream ? Colour (0xff1a1512) : Colour (0xff2b2e3d));
        g.fillEllipse (juce::Rectangle<float> (100 * z, 100 * z).withCentre (pivot));
    }

    static juce::Point<float> centre (juce::Rectangle<float> a, float z) { return { a.getCentreX(), a.getCentreY() + 126 * z }; }

    void plate (juce::Graphics& g, juce::Rectangle<float> a, float z, int style, bool cream, const juce::String& name) const
    {
        juce::Path edge;
        edge.addRoundedRectangle (a, 6);
        g.reduceClipRegion (edge);
        const auto c = centre (a, z);
        if (cream)
        {
            juce::ColourGradient light (Colour (0xffffe9b4), c.x, a.getCentreY() + 40 * z, Colour (0xffd9ad66), c.x, a.getCentreY() - 130 * z, true);
            g.setGradientFill (light);
        }
        else g.setGradientFill (juce::ColourGradient (Colour (0xff1a1d2b), c.x, a.getY(), Colour (0xff0b0c13), c.x, a.getBottom(), false));
        g.fillRect (a);
        const Colour ink = cream ? Colour (0xff2b2418) : Colour (0xffe8e6df), red = cream ? Colour (0xffc8322b) : Skin::glass (2);
        const auto angle = [&] (double above) { return juce::degreesToRadians (-45 + 90 * turn (style, above)); };
        const auto tick = [&] (double above, float from, float to, Colour colour, float thick = 1.6f) { const float t = angle (above); g.setColour (colour); g.drawLine ({ c.getPointOnCircumference (from * z, t), c.getPointOnCircumference (to * z, t) }, thick * z); };
        const auto label = [&] (double above, float far, const juce::String& s, Colour colour, float size = 12) { const auto q = c.getPointOnCircumference (far * z, angle (above)); pen::text (g, s, q.x, q.y, size * z, colour, Just::horizontallyCentred, Skin::bold); };
        const auto arc = [&] (double from, double to, float far, float thick, Colour colour) { juce::Path q; q.addCentredArc (c.x, c.y, far * z, far * z, 0, angle (from), angle (to), true); g.setColour (colour); g.strokePath (q, juce::PathStrokeType (thick * z)); };
        const auto plus = [] (int v) { return (v > 0 ? "+" : "") + pen::number (v, 0); };
        if (style < 0)
        {
            arc (-60, 0, 160, 1.5f, ink);
            arc (0, 3, 162, 5, red);
            for (int v : { -20, -10, -7, -6, -5, -4, -3, -2, -1, 0, 1, 2, 3 })
            {
                const bool said = v != -6 && v != -4;
                tick (v, 160, said ? 170 : 166, v >= 0 ? red : ink);
                if (said) label (v, 179, v == -20 || v == 3 ? plus (v) : juce::String (std::abs (v)), v >= 0 ? red : ink);
            }
            for (int i = 0; i <= 10; ++i)
            {
                const double above = i == 0 ? -200 : 20 * std::log10 (i / 10.0);
                tick (above, 153, 160, ink, 1);
                if (i % 2 == 0) label (above, 146, juce::String (i * 10), ink, 8.5f);
            }
        }
        else if (style == 2)
        {
            arc (-49, 9, 160, 1.5f, ink);
            arc (9, 14, 163, 6, red);
            for (int v = -50; v <= 5; v += v < -5 ? 5 : 1)
            {
                const bool said = v == -50 || v == -30 || v == -20 || v == -10 || v == -5 || v == 0 || v == 5;
                tick (v + 9, 160, said ? 172 : 166, v == 0 ? red : ink);
                if (said) label (v + 9, 180, plus (v), v == 0 ? red : ink, 11);
            }
            tick (0, 160, 170, red);
            for (const auto& [part, db] : { std::pair { 1, -40.0 }, { 3, -30.457 }, { 5, -26.021 }, { 10, -20.0 }, { 30, -10.458 }, { 50, -6.0205 }, { 100, 0.0 } })
            {
                tick (db + 9, 154, 160, part >= 50 ? red : ink, 1);
                label (db + 9, 146, juce::String (part) + (part == 100 ? " %" : ""), part >= 50 ? red : ink, 8.5f);
            }
        }
        else if (style == 3)
        {
            arc (-36, 6, 160, 1.5f, ink);
            arc (6, 12, 163, 7, red);
            for (int v = -36; v <= 12; v += 3)
            {
                const bool said = v % 6 == 0 && v < 12;
                tick (v, 160, said || v == 9 ? 172 : 166, ink);
                if (said || v == 9) label (v, 181, v == 0 ? juce::String ("TEST") : plus (v), ink, v == 0 ? 10.0f : 11.0f);
            }
        }
        else if (style == 1)
        {
            for (int v = -12; v <= 12; v += 2)
            {
                const bool said = v % 4 == 0;
                tick (v, said ? 156 : 160, 170, ink);
                if (said) label (v, 180, v == 0 ? juce::String ("TEST") : plus (v), ink, v == 0 ? 11.0f : 13.0f);
            }
            tick (9, 160, 170, red);
        }
        else
            for (int i = 1; i <= 7; ++i)
            {
                tick ((i - 4) * 4, 158, 170, ink, 2);
                label ((i - 4) * 4, 182, juce::String (i), ink, 17);
            }
        static const char* const names[] { "BBC", "EBU", "DIN", "Nordic", "BBC" };
        pen::text (g, style < 0 ? "VU" : names[style], a.getCentreX(), a.getCentreY() + 20 * z, 16 * z, ink, Just::horizontallyCentred, Skin::bold);
        pen::text (g, name, a.getCentreX(), a.getCentreY() + 39 * z, 11 * z, ink.withAlpha (0.8f), Just::horizontallyCentred);
        pen::text (g, (style < 0 ? "0 VU = " : "Reference = ") + pen::number (get (ppm ? needleTest : vuZero), 0) + " dBFS", a.getCentreX(), a.getCentreY() + 54 * z, 8.5f * z, ink.withAlpha (0.6f), Just::horizontallyCentred);
    }

    bool ppm;
    std::array<float, 2> at {};
    std::array<Face, 2> faces;
    double idle = 0;
    int last = 0;
};

class BitPane : public Pane
{
public:
    using Pane::Pane;
    void advance (double, const Sound&) override { look = p.look(); }
    double reads (size_t i) const override { return look.all[i].samples > 0 ? look.all[i].sum / (double) look.all[i].samples : 0; }
    void draw (juce::Graphics& g, float W, float H, float) override
    {
        const auto& from = get (bitWhen) == 1 ? look.all : look.now;
        Bits::Count c;
        for (size_t i = 0; i < 2; ++i) if (get (bitSide) == 0 || get (bitSide) == (int) i + 1) Bits::join (c, from[i]);
        const bool more = get (bitMore) != 0;
        const float below = more ? (W > 330 ? 97.0f : 102.0f) : 36.0f, tall = H - below - 8, each = (W - 20) / Bits::depth;
        const int used = Bits::used (c);
        for (int i = 0; i < Bits::depth; ++i)
        {
            const float x = 10 + (float) i * each, part = c.samples > 0 ? (float) ((double) c.set[(size_t) i] / (double) c.samples) : 0;
            g.setColour (pen::hollow);
            g.fillRect (x + 1, 8.0f, each - 2, tall);
            g.setColour (i < 16 ? Skin::glass (3) : i < 20 ? Skin::glass (0) : Skin::glass (5));
            if (part > 0) g.fillRect (x + 1, 8 + tall * (1 - part), each - 2, juce::jmax (1.5f, tall * part));
            if (each > 13 || i % 4 == 3) pen::text (g, juce::String (i + 1), x + each / 2, 8 + tall + 9, 9.5f, i < used ? pen::dim : pen::soft, Just::horizontallyCentred);
        }
        g.setColour (Skin::ivory.withAlpha (0.18f));
        g.fillRect (10.0f, 8 + tall / 2, W - 20, 1.0f);
        const auto part = [&] (long long n) { return pen::number (c.samples > 0 ? 100.0 * (double) n / (double) c.samples : 0, 1) + " %"; };
        const auto say = c.samples == 0 || used == 0 ? juce::String ("Silence") : c.finer > c.samples / 100 ? juce::String ("Finer than 24 bits") : juce::String (used) + " of 24 bits in use";
        pen::text (g, say, W / 2, 8 + tall + 25, 11.5f, Skin::ivory, Just::horizontallyCentred);
        if (! more) return;
        const auto shift = [&] (size_t i) { const auto& a = look.all[i]; return pen::number (a.samples > 0 ? 100 * a.sum / (double) a.samples : 0, 3) + " %"; };
        const juce::String rows[] { "Highest  " + pen::number (level (c.high)) + " dBFS", "Quietest that is not 0  " + pen::number (level (c.low)) + " dBFS", "At full scale or over  " + juce::String (c.over), "Finer than 24 bits  " + part (c.finer), "DC offset, left  " + shift (0), "DC offset, right  " + shift (1) };
        for (int i = 0; i < 6; ++i) pen::text (g, rows[i], W > 330 ? 12 + (float) (i % 2) * W / 2 : 12, 8 + tall + 42 + (W > 330 ? (float) (i / 2) * 15 : (float) i * 10), W > 330 ? 10.5f : 8.5f, pen::dim);
    }

private:
    AnalyserProcessor::Look look;
};

std::unique_ptr<Pane> levelPane (int kind, AnalyserProcessor& p)
{
    if (kind == loud) return std::make_unique<LoudPane> (p);
    if (kind == bits) return std::make_unique<BitPane> (p);
    if (kind == vu || kind == needle) return std::make_unique<NeedlePane> (p, kind == needle);
    return std::make_unique<BarPane> (p, kind == kMeter);
}
}
