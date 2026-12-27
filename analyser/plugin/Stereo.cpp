#include "Canvas.h"
#include "Pane.h"

namespace openwork::analyser
{
using Just = juce::Justification;
using juce::Colour;

static float keep (int glow, double passed) { static constexpr double times[] { 0.06, 0.2, 0.8 }; return (float) std::exp (-passed / times[juce::jlimit (0, 2, glow)]); }

// Four points between two samples, on a curve through the samples around them

template <typename Use> static void smooth (const float* l, const float* r, int n, int parts, Use&& use)
{
    const auto curve = [] (const float* v, float t) { return v[0] + 0.5f * t * (v[1] - v[-1] + t * (2 * v[-1] - 5 * v[0] + 4 * v[1] - v[2] + t * (3 * (v[0] - v[1]) + v[2] - v[-1]))); };
    for (int i = 0; i < n; ++i)
        for (int k = 0; k < parts; ++k) { const float t = (float) k / (float) parts; use (curve (l + i, t), curve (r + i, t)); }
}

class GonioPane : public Pane
{
public:
    using Pane::Pane;
    void restart() override { glow.clear(); }
    void advance (double passed, const Sound& s) override
    {
        glow.size ((int) (w * juce::jmin (scale, 1.5f)), (int) (h * juce::jmin (scale, 1.5f)));
        glow.fade (keep (get (gonioGlow), passed));
        const int n = juce::jmin (s.fresh, (int) (s.rate * 0.1));
        if (n < 1) return;
        const float top = s.peak (n);
        held = top > held ? top : juce::jmax (top, held * (float) std::exp (-passed / 1.5));
        const float zoom = factor(), r = (float) juce::jmin (glow.w, glow.h) / 2 - 12, cx = (float) glow.w / 2, cy = (float) glow.h / 2, amount = 90.0f / (float) juce::jmax (60.0, s.rate / 60);
        const bool dots = get (gonioDots) == 1;
        const auto place = [&] (float a, float b) { return juce::Point<float> (cx + (b - a) * 0.5f * zoom * r, cy - (a + b) * 0.5f * zoom * r); };
        const float *l = s.last (0, n + 3), *q = s.last (1, n + 3);
        if (dots) { for (int i = 0; i < n; ++i) { const auto at = place (l[i + 1], q[i + 1]); glow.spark (at.x, at.y, amount * 2.2f); } return; }
        auto from = place (l[1], q[1]);
        smooth (l + 1, q + 1, n, s.rate > 60000 ? 2 : 4, [&] (float a, float b) { const auto to = place (a, b); glow.line (from.x, from.y, to.x, to.y, amount); from = to; });
    }

    void draw (juce::Graphics& g, float W, float H, float) override
    {
        const float r = juce::jmin (W, H) / 2 - 12, cx = W / 2, cy = H / 2;
        static const std::array<Colour, 8> inks { Skin::glass (4), Skin::glass (1), Colour (0xff35d6ee), Skin::glass (3), Skin::glass (0), Colour (0xffff6a22), Colour (0xffff3b3f), Skin::ivory };
        glow.draw (g, { W, H }, inks[(size_t) juce::jlimit (0, 7, get (gonioColour))]);
        g.setColour (Skin::ivory.withAlpha (0.16f));
        juce::Path edge;
        edge.addQuadrilateral (cx, cy - r, cx + r, cy, cx, cy + r, cx - r, cy);
        g.strokePath (edge, juce::PathStrokeType (1));
        g.drawLine (cx - r / 2, cy - r / 2, cx + r / 2, cy + r / 2, 1);
        g.drawLine (cx + r / 2, cy - r / 2, cx - r / 2, cy + r / 2, 1);
        g.setColour (Skin::ivory.withAlpha (0.08f));
        g.drawLine (cx, cy - r, cx, cy + r, 1);
        g.drawLine (cx - r, cy, cx + r, cy, 1);
        pen::text (g, "L", cx - r / 2 - 10, cy - r / 2 - 7, 11.5f, pen::dim);
        pen::text (g, "R", cx + r / 2 + 4, cy - r / 2 - 7, 11.5f, pen::dim);
        pen::text (g, juce::String::charToString (0x00d7) + juce::String (factor(), factor() < 10 ? 1 : 0), W - 8, H - 11, 10.5f, pen::soft, Just::right);
    }

private:
    float factor() const { const int z = get (gonioZoom); return z > 0 ? (float) z : juce::jlimit (1.0f, 200.0f, 0.92f / juce::jmax (0.004f, held)); }
    Glow glow;
    float held = 0.5f;
};

class PhasePane : public Pane
{
public:
    using Pane::Pane;
    void restart() override { kin.clear(); }
    float least() const override { return 12; }
    double reads (size_t) const override { return kin.now(); }
    void advance (double, const Sound& s) override
    {
        const int now = get (phaseLow) * 10000 + get (phaseTime);
        if (std::exchange (was, now) != now) kin.clear();
        kin.process (s.last (0, s.fresh), s.last (1, s.fresh), s.fresh, get (phaseTime) / 1000.0, get (phaseLow) == 1, s.rate);
    }

    void draw (juce::Graphics& g, float W, float H, float) override
    {
        const bool flat = W > H * 0.9f, heard = kin.heard(), named = flat ? H > 44 : W > 44;
        const float size = juce::jlimit (14.0f, 34.0f, (flat ? H : W) * 0.24f), above = named ? size + 8 : 5, v = (float) kin.now();
        const auto ink = [] (float q) { return q < 0 ? Skin::glass (2) : q < 0.4f ? Skin::glass (0) : Skin::glass (3); };
        if (named) pen::text (g, heard ? (v > 0.004f ? "+" : "") + pen::number (v, 2) : juce::String::charToString (0x2013), W / 2, above / 2 + 1, size, heard ? (v < 0 ? ink (v) : Skin::ivory) : pen::soft, Just::horizontallyCentred, Skin::light);
        const auto bar = flat ? juce::Rectangle<float> (18, above, W - 36, juce::jlimit (6.0f, 46.0f, H - above - 20))
                              : juce::Rectangle<float> (juce::jlimit (8.0f, 60.0f, W * 0.45f), H - above - 18).withPosition (0, above + 9).withX (W / 2 - juce::jlimit (8.0f, 60.0f, W * 0.45f) / 2 - 8);
        const auto at = [&] (float q) { return flat ? bar.getX() + (q + 1) / 2 * bar.getWidth() : bar.getY() + (1 - q) / 2 * bar.getHeight(); };
        const auto line = [&] (float q, float thick) { return flat ? juce::Rectangle<float> (thick, bar.getHeight()).withCentre ({ at (q), bar.getCentreY() }) : juce::Rectangle<float> (bar.getWidth(), thick).withCentre ({ bar.getCentreX(), at (q) }); };
        g.setColour (Colour (0xff161a2e));
        g.fillRoundedRectangle (bar, 3);
        if (heard)
        {
            const float a = juce::jmin (at (v), at (0)), b = juce::jmax (at (v), at (0));
            g.setColour (ink (v).withAlpha (0.3f));
            g.fillRect (flat ? bar.withX (a).withWidth (b - a) : bar.withY (a).withHeight (b - a));
        }
        const float room = flat ? bar.getWidth() : bar.getHeight();
        for (float q : { -1.0f, -0.5f, 0.0f, 0.5f, 1.0f })
        {
            g.setColour (q == 0 ? Colour (0xff6a70a0) : Colour (0xff3a3f62));
            if (std::abs (q) < 1) g.fillRect (line (q, 1));
            if (std::abs (q) == 0.5f && room < 120) continue;
            const auto words = (q > 0 ? "+" : "") + pen::number (q, std::abs (q) == 0.5f ? 1 : 0);
            if (flat && H < 24) continue;
            if (flat) pen::text (g, words, at (q), bar.getBottom() + 9, 10, pen::soft, Just::horizontallyCentred);
            else pen::text (g, words, bar.getRight() + 5, at (q), 10, pen::soft);
        }
        if (kin.settled() && get (phaseWorst)) { g.setColour (ink ((float) kin.lowest())); g.fillRect (line ((float) kin.lowest(), 2)); }
        if (! heard) return;
        g.setColour (ink (v));
        g.fillRoundedRectangle (line (v, 7), 2);
    }

    juce::String words() const override { return kin.settled() ? "Lowest " + pen::number (kin.lowest(), 2) : juce::String(); }

private:
    Kinship kin;
    int was = -1;
};

// Balance between the sides, what mono loses, and how often the peaks went over

class CheckPane : public Pane
{
public:
    using Pane::Pane;
    double reads (size_t i) const override { return std::array<double, 4> { now.lean, now.loss, all.lean, all.loss }[i]; }
    void advance (double, const Sound&) override
    {
        const auto take = [] (Tilt& to, const AnalyserProcessor::Tilt& from) { to = { from.heard, from.lean, from.loss }; };
        take (now, p.lately);
        take (all, p.since);
        count = p.overs();
        last.clear();
        for (int i = count; --i >= juce::jmax (0, count - 40);) last.push_back (p.over (i));
    }

    void draw (juce::Graphics& g, float W, float H, float) override
    {
        const float each = juce::jmin (86.0f, (H - 8) / 3), size = juce::jlimit (10.0f, 22.0f, each * 0.36f), line = juce::jmin (each / 2, size * 0.5f + 7);
        const bool bars = each > 42;
        const auto side = [] (const Tilt& t) { return ! t.heard ? juce::String::charToString (0x2013) : std::abs (t.lean) < 0.05f ? juce::String ("Even") : std::abs (t.lean) > 50 ? juce::String (t.lean < 0 ? "Only left" : "Only right") : (t.lean < 0 ? "Left " : "Right ") + pen::number (std::abs (t.lean)) + " dB"; };
        const auto loss = [] (const Tilt& t) { return ! t.heard ? juce::String::charToString (0x2013) : t.loss < -50 ? juce::String ("Everything") : pen::number (t.loss > -0.05f ? 0 : t.loss) + " dB"; };
        const auto row = [&] (int i, const juce::String& name, const juce::String& value, const juce::String& whole, Colour ink)
        {
            const float y = 4 + each * (float) i, wide = juce::GlyphArrangement::getStringWidth (Skin::font (size, Skin::light), value), named = juce::GlyphArrangement::getStringWidth (Skin::font (11), name);
            if (i > 0) { g.setColour (pen::line); g.fillRect (12.0f, y, W - 24, 1.0f); }
            if (named + wide + 30 < W) pen::text (g, name, 12, y + line, 11, pen::dim);
            pen::text (g, value, W - 12, y + line, size, ink, Just::right, Skin::light);
            const auto more = "overall " + whole.substring (0, 1).toLowerCase() + whole.substring (1);
            if (whole.isNotEmpty() && named + wide + juce::GlyphArrangement::getStringWidth (Skin::font (10), more) + 52 < W) pen::text (g, more, 20 + named, y + line + 0.5f, 10, pen::soft);
            return juce::Rectangle<float> (12, y + 2 * line + 1, W - 24, juce::jlimit (4.0f, 12.0f, each * 0.16f));
        };
        const auto tick = [&] (const juce::Rectangle<float>& bar, float x, const juce::String& words)
        {
            g.setColour (Colour (0xff3a3f62));
            g.fillRect (x - 0.5f, bar.getY(), 1.0f, bar.getHeight());
            if (bar.getBottom() + 14 < bar.getY() - 2 * line - 1 + each) pen::text (g, words, juce::jlimit (bar.getX() + 5, bar.getRight() - 8, x), bar.getBottom() + 8, 9.5f, pen::soft, Just::horizontallyCentred);
        };
        const auto ground = [&] (const juce::Rectangle<float>& bar) { g.setColour (Colour (0xff161a2e)); g.fillRoundedRectangle (bar, 3); };

        const auto balance = row (0, "Balance", side (now), all.heard ? side (all) : juce::String(), Skin::ivory);
        if (bars)
        {
            const auto at = [&] (float v) { return balance.getCentreX() + juce::jlimit (-1.0f, 1.0f, v / 6) * (balance.getWidth() / 2 - 4); };
            ground (balance);
            const float here = at (now.lean), middle = at (0);
            if (now.heard) { g.setColour (Skin::glass (1).withAlpha (0.35f)); g.fillRect (juce::jmin (here, middle), balance.getY(), std::abs (here - middle), balance.getHeight()); }
            for (float v : { -6.0f, -3.0f, 0.0f, 3.0f, 6.0f }) tick (balance, at (v), v == 0 ? juce::String ("0") : (v < 0 ? "L " : "R ") + pen::number (std::abs (v), 0));
            if (all.heard) { g.setColour (Skin::ivory.withAlpha (0.7f)); g.fillRect (at (all.lean) - 1, balance.getY(), 2.0f, balance.getHeight()); }
            if (now.heard) { g.setColour (Skin::glass (1)); g.fillRoundedRectangle (juce::Rectangle<float> (7, balance.getHeight()).withCentre ({ here, balance.getCentreY() }), 2); }
        }
        const auto ink = [] (float v) { return v < -6 ? Skin::glass (2) : v < -3.2f ? Skin::glass (0) : Skin::glass (3); };
        const auto mono = row (1, "Lost in mono", loss (now), all.heard ? loss (all) : juce::String(), now.heard && now.loss < -3.2f ? ink (now.loss) : Skin::ivory);
        if (bars)
        {
            const auto at = [&] (float v) { return mono.getX() + 4 + juce::jlimit (0.0f, 1.0f, -v / 12) * (mono.getWidth() - 8); };
            ground (mono);
            if (now.heard) { g.setColour (ink (now.loss)); g.fillRoundedRectangle (mono.withRight (juce::jmax (mono.getX() + 4, at (now.loss))), 3); }
            for (float v : { 0.0f, -3.0f, -6.0f, -9.0f, -12.0f }) tick (mono, at (v), pen::number (v, 0));
            if (all.heard) { g.setColour (Skin::ivory.withAlpha (0.7f)); g.fillRect (at (all.loss) - 1, mono.getY(), 2.0f, mono.getHeight()); }
        }
        const int limit = get (checkLimit);
        const auto list = row (2, (W > 230 ? "Peaks over " : "Over ") + pen::number (limit, 0) + " dBTP", count == 0 ? juce::String ("None") : juce::String (count), {}, count > 0 ? Skin::glass (2) : Skin::ivory);
        const int across = juce::jmax (1, (int) (list.getWidth() / 104)), down = (int) ((H - list.getY() - 2) / 14);
        for (int i = 0; i < juce::jmin ((int) last.size(), across * down); ++i)
        {
            const auto& o = last[(size_t) i];
            const int t = juce::roundToInt (o.time * 10);
            const auto when = juce::String (t / 600) + ":" + juce::String (t / 10 % 60).paddedLeft ('0', 2) + "." + juce::String (t % 10);
            const float x = list.getX() + (float) (i % across) * list.getWidth() / (float) across, y = list.getY() + 7 + (float) (i / across) * 14;
            pen::text (g, when, x, y, 10.5f, pen::dim);
            const float db = level (o.top);
            pen::text (g, (db > 0 ? "+" : "") + pen::number (db) + " dB", x + 48, y, 10.5f, Skin::glass (2));
        }
    }

private:
    struct Tilt { bool heard = false; float lean = 0, loss = 0; };
    Tilt now, all;
    int count = 0;
    std::vector<AnalyserProcessor::Over> last;
};

class CorrelationPane : public Pane
{
public:
    using Pane::Pane;
    void advance (double, const Sound& s) override
    {
        alike.set (get (corrBands), get (corrNarrow) / 10.0, s.rate);
        alike.process (s.last (0, s.fresh), s.last (1, s.fresh), s.fresh, get (corrTime) / 1000.0);
    }

    void draw (juce::Graphics& g, float W, float H, float) override
    {
        const int n = alike.bands();
        const float left = 28, top = 9, tall = H - 28, wide = W - left - 6;
        const auto y = [&] (double v) { return top + (float) (1 - v) / 2 * tall; };
        for (float v : { 1.0f, 0.5f, 0.0f, -0.5f, -1.0f })
        {
            g.setColour (v == 0 ? Colour (0xff4b5078) : pen::line.withMultipliedAlpha (std::abs (v) == 0.5f ? 0.6f : 1.0f));
            g.fillRect (left, y (v), wide, 1.0f);
            if (tall > 70 || std::abs (v) != 0.5f) pen::text (g, (v > 0 ? "+" : "") + pen::number (v, std::abs (v) == 0.5f ? 1 : 0), left - 4, y (v), 10, pen::soft, Just::right);
        }
        const float each = wide / (float) juce::jmax (1, n);
        for (int i = 0; i < n; ++i)
        {
            const double v = alike.at (i);
            if (! alike.heard (i)) continue;
            g.setColour (v < 0 ? Skin::glass (2) : v < 0.4 ? Skin::glass (0) : Skin::glass (3));
            g.fillRect (left + 1 + (float) i * each, juce::jmin (y (v), y (0)), juce::jmax (1.0f, each - 2), juce::jmax (1.5f, std::abs (y (v) - y (0))));
        }
        float before = 0;
        for (double hz : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
        {
            const float x = left + pen::across (hz, wide, 20, 20000);
            if (x - before < 32) continue;
            before = x;
            pen::text (g, hz < 1000 ? juce::String (juce::roundToInt (hz)) : juce::String (juce::roundToInt (hz / 1000)) + "k", x, H - 8, 10, pen::soft, Just::horizontallyCentred);
        }
    }

    juce::String words() const override
    {
        const int n = alike.bands(), i = (int) std::floor ((over.x - 28) / (w - 34) * (float) n);
        if (i < 0 || i >= n || over.x < 0) return {};
        return pen::hertz (alike.hz (i)) + "   " + (alike.heard (i) ? (alike.at (i) > 0 ? "+" : "") + pen::number (alike.at (i), 2) : juce::String ("silent"));
    }

private:
    Alike alike;
};

// From blue for quiet to red for loud

static Ink warmth (float v, bool deep)
{
    static const auto make = [] (float first, float dark)
    {
        std::array<Ink, 257> t;
        for (int i = 0; i <= 256; ++i)
        {
            const float q = (float) i / 256, hue = first - 0.72f * q, bright = dark + 0.4f * q, wide = 0.9f * (1 - std::abs (2 * bright - 1));
            const auto part = [&] (float at) { return bright + wide * (juce::jlimit (0.0f, 1.0f, std::abs (std::fmod (hue + at + 1, 1.0f) * 6 - 3) - 1) - 0.5f); };
            t[(size_t) i] = { part (0), part (2.0f / 3), part (1.0f / 3) };
        }
        return t;
    };
    static const auto light = make (0.7f, 0.3f), rich = make (0.68f, 0.2f);
    return (deep ? rich : light)[(size_t) juce::jlimit (0, 256, (int) (v * 256))];
}

// The wheel puts a dot at each phase. The other scope draws a bar from the centre to where the frequency sits

class BandPane : public Pane
{
public:
    BandPane (AnalyserProcessor& a, bool turning) : Pane (a), round (turning) {}
    void restart() override { glow.fill ({}); mist.clear(); loud.clear(); top = 0; }
    void advance (double passed, const Sound& s) override
    {
        const bool cloud = ! round && get (fieldLook) == 1;
        const float f = juce::jmin (scale, 1.5f, (cloud ? 1000 : 1920) / juce::jmax (1.0f, w), (cloud ? 800 : 1200) / juce::jmax (1.0f, h));
        if (glow.size ((int) (w * f), (int) (h * f)) || mist.size() != glow.pixels.size()) { mist.assign (glow.pixels.size(), 0); tint = mist; }
        static constexpr float times[] { 0.33f, 1, 4 };
        const float stay = (float) std::exp (-passed / (times[juce::jlimit (0, 2, get (round ? wheelGlow : fieldGlow))] * (round ? 0.18 : 0.3)));
        if (cloud) { spread (mist, stay, passed, f); if (get (fieldColour) == 0) spread (tint, stay, passed, f); }
        else for (auto& c : glow.pixels) c = c * stay;
        const int size = get (round ? wheelSize : fieldSize) * (s.rate < 60000 ? 1 : s.rate < 120000 ? 2 : 4);
        shot.set (size, 0);
        since += passed;
        if (s.fresh < 1 || (round && since < 0.038)) return;
        const double span = juce::jmin (0.2, std::exchange (since, 0.0));
        shot.take (s.last (0, size), s.last (1, size));
        if (cloud)
        {
            const int longer = juce::jmin (size * 4, juce::jmax (size, 32768));
            deep.set (longer, 0);
            deep.take (s.last (0, longer), s.last (1, longer));
            bright = juce::jmax (-54.0f, bright - (float) span * 4);
            loudest = juce::jmax (-54.0f, loudest - (float) span * 4);
            return drift (s.rate, size, longer, f, (float) juce::jmin (3.0, span / 0.04));
        }
        const int parts = get (round ? wheelBands : fieldBands);
        const float range = (float) get (round ? wheelRange : fieldRange);
        const double line = s.rate / size, last = juce::jmin (20000.0, s.rate * 0.48);
        const double part = 1 - std::exp (-span / 0.38);
        const float most = round ? (get (wheelGain) == 99 ? (float) juce::jlimit (-20.0, 74.0, -10 * std::log10 (top + 1e-12)) : (float) get (wheelGain) + 6) : 12;
        const bool lifted = get (round ? wheelEven : fieldEven) != 0;
        double peak = 0;
        if (loud.size() != (size_t) size) { loud.assign ((size_t) size, 0); side.assign ((size_t) size, 0); }
        for (int k = juce::jmax (1, (int) (20 / line)); k * line < last;)
        {
            const int first = k;
            const double from = k * line, to = parts > 0 ? from * std::pow (2.0, 1.0 / parts) : from;
            double l = 0, r = 0, middle = 0;
            Complex both = 0;
            do
            {
                const auto a = shot.one[(size_t) k], b = shot.two[(size_t) k];
                l += std::norm (a);
                r += std::norm (b);
                middle += (std::norm (a) + std::norm (b)) * k;
                both += b * std::conj (a);
                ++k;
            }
            while (k * line < to && k < size / 2);
            double power = juce::jmax (l, r);
            peak = juce::jmax (peak, power);
            if (round && parts == 0 && juce::jmin (l, r) < std::pow (10, -(80 + most) / 10)) continue;
            if (! round)
            {
                auto &slow = loud[(size_t) first], &lean = side[(size_t) first];
                if (power < 1e-20) { slow = lean = 0; continue; }
                slow += part * (power - slow);
                lean += part * ((std::sqrt (r) - std::sqrt (l)) / std::sqrt (power) - lean);
                power = slow;
            }
            if (power < 1e-14) continue;
            const double hz = l + r > 0 ? middle / (l + r) * line : from;
            const float level = 1 + ((float) (10 * std::log10 (power)) + (lifted ? 4 * (float) std::log2 (hz / 1000) : 0) + most) / range;
            if (level <= 0) continue;
            const float v = juce::jmin (1.0f, level);
            if (round)
            {
                const float far = ((float) juce::jmin (glow.w, glow.h) / 2 - 18 * f) * pen::across (hz, 1), t = (float) std::arg (both);
                glow.disc ((float) glow.w / 2 + far * std::sin (t), (float) glow.h / 2 - far * std::cos (t), (1.5f + (parts > 0 ? 1.5f * v : 0)) * f, warmth (v, true), 0.3f + 0.7f * v);
            }
            else
            {
                const auto height = [&] (double at) { return (h - 20) * f - pen::across (juce::jlimit (20.0, 22000.0, at), (h - 28) * f); };
                const float lean = (float) side[(size_t) first], centre = (float) glow.w / 2, end = centre + 0.45f * lean * (float) glow.w;
                float upper = height ((k - 0.5) * line), tall = height ((first - 0.5) * line) - upper;
                if (parts > 0)
                {
                    tall = juce::jmin (tall, (std::abs (lean) < 0.1f ? 3.0f : 1.5f) * f);
                    upper = height (hz) - tall / 2;
                }
                const float wide = juce::jmax (2 * f, std::abs (end - centre));
                glow.rect (std::abs (end - centre) < 2 * f ? centre - f : juce::jmin (centre, end), upper, wide, tall, ink (v, lean), 1 - std::pow (1 - (parts > 0 ? 0.8f : 0.05f + 0.2f * v), (float) (span / 0.04)));
            }
        }
        top += (1 - std::exp (-span / 1.0)) * (peak - top);
    }

    void draw (juce::Graphics& g, float W, float H, float) override
    {
        if (round)
        {
            const float r = juce::jmin (W, H) / 2 - 18, cx = W / 2, cy = H / 2;
            g.setColour (pen::line);
            for (double hz : { 100.0, 1000.0, 10000.0 }) { const float q = pen::across (hz, r); g.drawEllipse (cx - q, cy - q, 2 * q, 2 * q, 1); }
            g.drawEllipse (cx - r, cy - r, 2 * r, 2 * r, 1);
            g.drawLine (cx - r, cy, cx + r, cy, 1);
            g.drawLine (cx, cy - r, cx, cy + r, 1);
            glow.show (g, { W, H }, true);
            for (double hz : { 100.0, 1000.0, 10000.0 }) { const float q = pen::across (hz, r) * 0.7071f; pen::text (g, hz < 1000 ? "100" : hz < 5000 ? "1k" : "10k", cx + q + 3, cy + q + 5, 9.5f, pen::soft); }
            const auto degree = juce::String::charToString (0x00b0), minus = juce::String::charToString (0x2212);
            pen::text (g, "0" + degree, cx, cy - r - 9, 10.5f, pen::dim, Just::horizontallyCentred);
            pen::text (g, "180" + degree, cx, cy + r + 9, 10.5f, pen::dim, Just::horizontallyCentred);
            pen::text (g, "+90" + degree, cx + r - 3, cy - 8, 10.5f, pen::dim, Just::right);
            pen::text (g, minus + "90" + degree, cx - r + 3, cy - 8, 10.5f, pen::dim);
            return;
        }
        if (get (fieldLook) == 1) condense();
        float before = H;
        for (double hz : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
        {
            const float y = H - 20 - pen::across (hz, H - 28);
            g.setColour (pen::line);
            g.fillRect (0.0f, y, W, 1.0f);
            if (before - y < 13) continue;
            before = y;
            pen::text (g, hz < 1000 ? juce::String (juce::roundToInt (hz)) : juce::String (juce::roundToInt (hz / 1000)) + "k", 5, y - 6, 9.5f, pen::soft);
        }
        g.setColour (Colour (0xff4b5078));
        g.fillRect (W / 2, 4.0f, 1.0f, H - 24);
        for (int way : { -1, 1 })
        {
            float past = W / 2;
            for (int db : { 1, 3, 6, 10, 20 })
            {
                const float x = W / 2 + (float) way * 0.45f * W * (1 - std::pow (10.0f, (float) -db / 20));
                g.setColour (pen::line);
                g.fillRect (x, 16.0f, 1.0f, H - 36);
                if (std::abs (x - past) < (W > 420 ? 26.0f : 13.0f)) continue;
                past = x;
                pen::text (g, juce::String (db) + (W > 420 ? " dB" : ""), x, 8, 9.5f, pen::soft, Just::horizontallyCentred);
            }
        }
        glow.show (g, { W, H }, true);
        pen::text (g, "Left", W * 0.05f, H - 9, 10.5f, pen::dim);
        pen::text (g, "Centre", W / 2, H - 9, 10.5f, pen::dim, Just::horizontallyCentred);
        pen::text (g, "Right", W * 0.95f, H - 9, 10.5f, pen::dim, Just::right);
    }

    juce::String words() const override
    {
        if (over.x < 0) return {};
        if (! round) return over.y < h - 20 ? pen::hertz (pen::hertzAt (h - 20 - over.y, h - 28)) : juce::String();
        const float x = over.x - w / 2, y = h / 2 - over.y, far = std::sqrt (x * x + y * y), r = juce::jmin (w, h) / 2 - 18;
        return far < r ? pen::hertz (pen::hertzAt (far, r)) + "   " + pen::number (juce::radiansToDegrees (std::atan2 (x, y)), 0) + juce::String::charToString (0x00b0) : juce::String();
    }

private:
    // Each frequency leaves a soft spot where it sits. The spots gather, spread and fade like smoke

    void drift (double rate, int size, int longer, float f, float amount)
    {
        const double last = juce::jmin (20000.0, rate * 0.48);
        const float range = (float) get (fieldRange), foot = (h - 20) * f, tall = (h - 28) * f, soft = juce::jmax (1.2f * f, 0.006f * (float) glow.w), wide = 3.5f * soft;
        const float slope = get (fieldEven) != 0 ? 6 : 4, open = bright, most = loudest;
        const bool tinted = get (fieldColour) == 0;
        const int reach = (int) std::ceil (wide * 2.4f);
        const auto drop = [&] (int y, double l, double r, double hz, float share)
        {
            const double power = juce::jmax (l, r);
            if (power < 1e-14) return;
            const float plain = (float) (10 * std::log10 (power)), high = juce::jlimit (0.0f, 1.0f, 1 + (plain - most + 12) / (0.8f * range)), loudness = plain + slope * (float) std::log2 (hz / 1000), v = juce::jlimit (0.0f, 1.0f, 1 + (loudness - open + 6) / range);
            bright = juce::jmax (bright, loudness);
            loudest = juce::jmax (loudest, plain);
            if (v <= 0) return;
            const float x = (float) glow.w * (0.5f + 0.45f * (float) ((std::sqrt (r) - std::sqrt (l)) / std::sqrt (power))), a = amount * share * v * v * v * v;
            float *to = mist.data() + y * glow.w, *hue = tint.data() + y * glow.w;
            for (int i = juce::jmax (0, (int) x - reach), end = juce::jmin (glow.w - 1, (int) x + reach); i <= end; ++i)
            {
                const float d = ((float) i + 0.5f - x) / soft, q = juce::jmax (0.0f, 1 - d * d / (2.4f * 2.4f * 12.25f));
                const float more = a * (0.55f / (1 + d * d) * q + 0.16f * q * q);
                to[i] += more;
                if (tinted) hue[i] += more * high;
            }
        };
        const auto row = [&] (int y, const Shot& from, int points, float part)
        {
            const double line = rate / points, low = pen::hertzAt (foot - (float) y - 1, tall), high = pen::hertzAt (foot - (float) y, tall);
            const int first = (int) std::ceil (low / line), beyond = juce::jmin (points / 2 - 1, (int) std::ceil (high / line));
            if (beyond - first >= 2)
            {
                const float share = part / std::sqrt ((float) (beyond - first));
                for (int k = first; k < beyond; ++k) drop (y, std::norm (from.one[(size_t) k]), std::norm (from.two[(size_t) k]), k * line, share);
                return;
            }
            const double hz = std::sqrt (low * high), at = juce::jmax (1.0, hz / line);
            const auto k = (size_t) juce::jmin (points / 2 - 2, (int) at);
            const double t = at - (double) k;
            const auto between = [&] (const auto& v) { return std::exp ((1 - t) * std::log (std::norm (v[k]) + 1e-20) + t * std::log (std::norm (v[k + 1]) + 1e-20)); };
            drop (y, between (from.one), between (from.two), hz, part);
        };
        for (int y = juce::jmax (0, (int) (foot - tall)); y < juce::jmin (glow.h, (int) foot); ++y)
        {
            const double hz = pen::hertzAt (foot - (float) y - 0.5f, tall);
            if (hz > last) continue;
            const float exact = juce::jlimit (0.0f, 1.0f, (float) std::log2 (1600 / hz) / 2);
            if (exact < 1) row (y, shot, size, 1 - exact);
            if (exact > 0) row (y, deep, longer, exact);
        }
        tops.clear();
        for (int y = 0; y < glow.h; y += 3)
        {
            const float* v = mist.data() + y * glow.w;
            tops.push_back (*std::max_element (v, v + glow.w));
        }
        const auto at = tops.begin() + (long) (tops.size() * 4 / 5);
        std::nth_element (tops.begin(), at, tops.end());
        thick += (1 - std::exp (-amount * 0.04f / (*at > thick ? 0.15f : 1.2f))) * (*at - thick);
    }

    void spread (std::vector<float>& smoke, float stay, double passed, float f)
    {
        const int across = glow.w, tall = glow.h;
        const float part = juce::jlimit (0.0f, 0.24f, (float) (passed * 60 * 0.09) * f * f), own = (1 - 2 * part) * stay, side = part * stay;
        if (smoke.empty()) return;
        above.assign ((size_t) across, 0);
        level.resize ((size_t) across);
        for (int y = 0; y < tall; ++y)
        {
            float* v = smoke.data() + y * across;
            const float* below = y + 1 < tall ? v + across : nullptr;
            std::copy (v, v + across, level.begin());
            for (int x = 0; x < across; ++x) v[x] = own * v[x] + side * (above[(size_t) x] + (below != nullptr ? below[x] : 0.0f));
            std::swap (above, level);
        }
        const float middle = 1 - 2 * part;
        for (int y = 0; y < tall; ++y)
        {
            float* v = smoke.data() + y * across;
            std::copy (v, v + across, level.begin());
            for (int x = 1; x + 1 < across; ++x) v[x] = middle * level[(size_t) x] + part * (level[(size_t) x - 1] + level[(size_t) x + 1]);
        }
    }

    void condense()
    {
        if (mist.size() != glow.pixels.size()) return;
        const float open = 1.7f / juce::jmax (0.12f, thick);
        const bool tinted = get (fieldColour) == 0;
        static const auto lit = [] { std::array<float, 4097> t; for (size_t i = 0; i < t.size(); ++i) { const float q = (float) i / 4096; t[i] = 1 - std::exp (-std::pow (8 * q * q, 0.72f)); } return t; }();
        for (int y = 0; y < glow.h; ++y)
            for (int x = 0; x < glow.w; ++x)
            {
                const float d = mist[(size_t) (y * glow.w + x)] * open, v = d < 0.0005f ? 0 : lit[(size_t) (std::sqrt (juce::jmin (8.0f, d) / 8) * 4096)];
                if (tinted && v >= 0.01f) { glow.row (y)[x] = vivid (tint[(size_t) (y * glow.w + x)] / mist[(size_t) (y * glow.w + x)]).towards ({ 1, 1, 1 }, 0.45f * juce::jmax (0.0f, v - 0.7f)) * juce::jmin (1.0f, 1.45f * v); continue; }
                glow.row (y)[x] = v < 0.01f ? Ink {} : ink (v, ((float) x / (float) glow.w - 0.5f) / 0.45f) * juce::jmin (1.0f, v * 2.5f);
            }
    }

    static Ink vivid (float level)
    {
        static constexpr Ink scale[] { { 0.16f, 0.38f, 1 }, { 0.08f, 0.72f, 1 }, { 0.03f, 0.98f, 0.95f }, { 0, 0.98f, 0.6f }, { 0.1f, 0.98f, 0.1f }, { 0.7f, 0.92f, 0.05f }, { 1, 0.8f, 0.05f }, { 1, 0.52f, 0.05f }, { 1, 0.08f, 0.09f } };
        const float at = juce::jlimit (0.0f, 7.999f, level * 8);
        const auto i = (size_t) at;
        return scale[i].towards (scale[i + 1], at - (float) i);
    }

    Ink ink (float v, float lean) const
    {
        const int kind = get (fieldColour);
        if (kind == 0) return warmth (v, false);
        if (kind > 1) { const auto c = pen::heat (kind - 2, v); return { (float) c.getRed() / 255, (float) c.getGreen() / 255, (float) c.getBlue() / 255 }; }
        static constexpr Ink left { 0.2f, 0.62f, 1 }, middle { 0.72f, 0.5f, 1 }, right { 1, 0.36f, 0.45f };
        const auto c = middle.towards (lean < 0 ? left : right, juce::jmin (1.0f, 1.6f * std::abs (lean)));
        return c.towards ({ 1, 1, 1 }, 0.5f * juce::jmax (0.0f, v - 0.7f)) * (0.25f + 0.75f * v);
    }

    std::vector<float> mist, tint, above, level, tops;
    Shot deep;
    bool round;
    Shot shot;
    Canvas glow;
    std::vector<double> loud, side;
    double top = 0, since = 0;
    float bright = -54, loudest = -54, thick = 1;
};

class ScopePane : public Pane
{
public:
    using Pane::Pane;
    void restart() override { glow.clear(); }
    void advance (double passed, const Sound& s) override
    {
        if (get (oscHold) != 0) return;
        if (get (oscView) == 2) return xy (passed, s);
        const int n = juce::jmax (4, (int) (get (oscTime) * s.rate / 1000)), slack = juce::jmin (Sound::room - n - 8, juce::jmax (n, (int) (0.05 * s.rate)));
        int back = 0;
        const float *l = s.last (0, n + slack + 4), *r = s.last (1, n + slack + 4);
        if (get (oscSync) != 0)
        {
            const float top = s.peak (n + slack), low = -0.05f * top;
            const auto v = [&] (int i) { return l[i] + r[i]; };
            std::array<float, marks> best {};
            float least = 1e9f;
            bool armed = false;
            int found = -1, tried = 0;
            for (int i = 2; i < slack && tried < 80; ++i)
            {
                if (v (i) < 2 * low) armed = true;
                if (! armed || ! (v (i) >= 0 && v (i - 1) < 0)) continue;
                armed = false;
                ++tried;
                std::array<float, marks> now;
                float off = 0;
                for (int k = 0; k < marks; ++k) { now[(size_t) k] = v (i + k * n / marks); off += std::abs (now[(size_t) k] - shape[(size_t) k]); }
                if (off <= least) { least = off; found = i; best = now; }
            }
            if (found > 0)
            {
                back = slack - found;
                for (size_t k = 0; k < marks; ++k) shape[k] += 0.4f * (best[k] - shape[k]);
            }
        }
        const float *a = l + slack - back, *b = r + slack - back;
        wave[0].assign (a, a + n + 1);
        wave[1].assign (b, b + n + 1);
        float top = 0;
        for (const auto& q : wave) for (float v : q) top = juce::jmax (top, std::abs (v));
        held = top > held ? top : juce::jmax (top, held * (float) std::exp (-passed / 1.2));
    }

    void draw (juce::Graphics& g, float W, float H, float) override
    {
        const int view = get (oscView);
        const float zoom = factor();
        const auto said = juce::String::charToString (0x00d7) + juce::String (zoom, zoom < 10 ? 1 : 0);
        if (view == 2)
        {
            const float r = juce::jmin (W, H) / 2 - 8;
            g.setColour (pen::line);
            g.drawRect (W / 2 - r, H / 2 - r, 2 * r, 2 * r, 1.0f);
            g.fillRect (W / 2 - r, H / 2, 2 * r, 1.0f);
            g.fillRect (W / 2, H / 2 - r, 1.0f, 2 * r);
            glow.draw (g, { W, H }, Skin::glass (3));
            return pen::text (g, said, W - 8, H - 11, 10.5f, pen::soft, Just::right);
        }
        g.setColour (pen::line);
        for (int i = 1; i < 10; ++i) g.fillRect (W * (float) i / 10, 0.0f, 1.0f, H);
        for (int i = 1; i < 8; ++i) { g.setColour (pen::line.withMultipliedAlpha (i % 2 ? 0.5f : 1.0f)); g.fillRect (0.0f, H * (float) i / 8, W, 1.0f); }
        for (size_t c = 2; c-- > 0;)
        {
            const auto& v = wave[c];
            if (v.size() < 2) continue;
            const float middle = view == 1 ? H * (c == 0 ? 0.25f : 0.75f) : H / 2, tall = (view == 1 ? H / 4 : H / 2) - 4;
            const auto y = [&] (float q) { return middle - juce::jlimit (-1.02f, 1.02f, q * zoom) * tall; };
            juce::Path path;
            const int n = (int) v.size() - 1, pixels = juce::jmax (2, (int) W);
            if (n <= pixels * 2)
                for (int i = 0; i <= n; ++i) { const juce::Point<float> at ((float) i / (float) n * W, y (v[(size_t) i])); i == 0 ? path.startNewSubPath (at) : path.lineTo (at); }
            else
                for (int x = 0; x < pixels; ++x)
                {
                    const auto [low, high] = std::minmax_element (v.begin() + (int) ((juce::int64) x * n / pixels), v.begin() + (int) ((juce::int64) (x + 1) * n / pixels) + 1);
                    const bool up = low < high;
                    x == 0 ? path.startNewSubPath (0, y (up ? *low : *high)) : path.lineTo ((float) x, y (up ? *low : *high));
                    path.lineTo ((float) x + 0.5f, y (up ? *high : *low));
                }
            g.setColour (Skin::glass (c == 0 ? 6 : 2).withAlpha (0.95f));
            g.strokePath (path, juce::PathStrokeType (1.5f));
        }
        pen::text (g, "Left", 8, 10, 10.5f, Skin::glass (6));
        pen::text (g, "Right", view == 1 ? 8 : 40, view == 1 ? H / 2 + 10 : 10, 10.5f, Skin::glass (2));
        pen::text (g, juce::String (get (oscTime)) + " ms   " + said + (get (oscHold) ? "   held" : ""), W - 8, H - 10, 10.5f, pen::dim, Just::right);
    }

    juce::String words() const override
    {
        if (over.x < 0 || get (oscView) == 2) return {};
        const float ms = over.x / w * (float) get (oscTime);
        return juce::String (ms, 2) + " ms";
    }

private:
    static constexpr int marks = 96;
    float factor() const { const int z = get (oscScale); return z > 0 ? (float) z : juce::jlimit (1.0f, 200.0f, 0.9f / juce::jmax (0.004f, held)); }

    void xy (double passed, const Sound& s)
    {
        glow.size ((int) (w * juce::jmin (scale, 1.5f)), (int) (h * juce::jmin (scale, 1.5f)));
        glow.fade (keep (1, passed));
        const int n = juce::jmin (s.fresh, (int) (s.rate * 0.1));
        if (n < 1) return;
        const float top = s.peak (n);
        held = top > held ? top : juce::jmax (top, held * (float) std::exp (-passed / 1.2));
        const float zoom = factor(), r = (float) juce::jmin (glow.w, glow.h) / 2 - 8, cx = (float) glow.w / 2, cy = (float) glow.h / 2, amount = 90.0f / (float) juce::jmax (60.0, s.rate / 60);
        const float *l = s.last (0, n + 3), *q = s.last (1, n + 3);
        float x = cx + l[1] * zoom * r, y = cy - q[1] * zoom * r;
        smooth (l + 1, q + 1, n, s.rate > 60000 ? 2 : 4, [&] (float a, float b) { const float u = cx + a * zoom * r, v = cy - b * zoom * r; glow.line (x, y, u, v, amount); x = u; y = v; });
    }

    std::array<std::vector<float>, 2> wave;
    std::array<float, marks> shape {};
    float held = 0.5f;
    Glow glow;
};

std::unique_ptr<Pane> stereoPane (int kind, AnalyserProcessor& p)
{
    if (kind == gonio) return std::make_unique<GonioPane> (p);
    if (kind == phase) return std::make_unique<PhasePane> (p);
    if (kind == mixCheck) return std::make_unique<CheckPane> (p);
    if (kind == correlation) return std::make_unique<CorrelationPane> (p);
    if (kind == scope) return std::make_unique<ScopePane> (p);
    return std::make_unique<BandPane> (p, kind == wheel);
}
}
