#include "Graph.h"
#include "Listen.h"

using namespace openwork::eq;
using openwork::Listen;
using juce::Colour;

Graph::Graph (EqProcessor& p) : processor (p), single ((size_t) maxBands)
{
    resolve (13);
    setWantsKeyboardFocus (true);
    setOpaque (true);
}

void Graph::resolve (int order)
{
    length = 1 << order;
    fft = std::make_unique<juce::dsp::FFT> (order);
    hann.assign ((size_t) length, 0);
    for (int i = 0; i < length; ++i) hann[(size_t) i] = (float) (1 - std::cos (2 * std::numbers::pi * i / length));
    one.assign ((size_t) length, 0);
    two = one;
    work.assign ((size_t) length, {});
    bins = work;
    for (auto* s : { &pre, &post, &rest, &side }) s->assign ((size_t) length / 2 + 1, -160.0f);
}

namespace
{
struct Curve
{
    Curve (const Band& b, double gain, double sampleRate, bool linear)
        : rate (sampleRate), analogue (linear), d (linear ? prototype (b.shape, b.order, b.frequency, gain, b.q, rate) : design (b.shape, b.order, b.frequency, gain, b.q, rate))
    {
        if (! analogue) step = std::clamp (level (digitalPower (d, std::numbers::pi * 0.9998)) - level (analoguePower (d, std::numbers::pi * 0.9998)), -3.0, 3.0);
    }
    static double level (double power) { return 10 * std::log10 (power + 1e-14); }
    double operator() (double hz) const
    {
        const double w = 2 * std::numbers::pi * hz / rate;
        if (analogue || w > std::numbers::pi * 0.9998) return level (analoguePower (d, w)) + step;
        return level (digitalPower (d, w));
    }
    double rate, step = 0;
    bool analogue;
    Design d;
};
}

// Where things are

double Graph::liftOf (int i, double hz) const
{
    const auto b = processor.band (i);
    if (! b.on) return 0;
    return Curve (b, b.gain + processor.liveGain (i), rate(), processor.linearPhase()) (hz);
}

juce::Point<float> Graph::handle (int i) const
{
    const auto b = processor.band (i);
    return { toX (b.frequency), toY (hasGain (b.shape) ? juce::jlimit (-span * 0.97, span * 0.97, b.gain) : 0) };
}

juce::Point<float> Graph::marker (int i) const
{
    const auto b = processor.band (i);
    return { toX (b.frequency), juce::jlimit (6.0f, (float) getHeight() - 6, toY (b.gain + b.range)) };
}

std::vector<std::pair<Place, float>> Graph::linesAt (float x) const
{
    double sum = 0;
    std::array<double, 5> own {};
    std::array<bool, 5> any {};
    for (int i = 0; i < maxBands; ++i)
    {
        const auto b = processor.band (i);
        if (! b.on || ! processor.shows (i)) continue;
        const double v = liftOf (i, toHz (x));
        if (b.place == Place::stereo) sum += v;
        else { own[(size_t) b.place] += v; any[(size_t) b.place] = true; }
    }
    if (const double at = processor.lowMonoAt(); at > 0)
    {
        own[(size_t) Place::side] += 20 * std::log10 (lowMonoGain (toHz (x), at) + 1e-6);
        any[(size_t) Place::side] = true;
    }
    std::vector<std::pair<Place, float>> all;
    const auto pair = [&] (Place a, Place b)
    {
        if (! any[(size_t) a] && ! any[(size_t) b]) return;
        const bool met = std::abs (own[(size_t) a] - own[(size_t) b]) < 0.15;
        for (auto p : { a, b }) all.push_back ({ met ? Place::stereo : p, toY (sum + own[(size_t) p]) });
    };
    pair (Place::left, Place::right);
    pair (Place::mid, Place::side);
    if (all.empty()) all.push_back ({ Place::stereo, toY (sum) });
    return all;
}

juce::Point<float> Graph::onLine (float x) const { return { x, linesAt (x).front().second }; }

EqProcessor::Field Graph::fieldOf (Part p) const
{
    if (p == Part::hz) return EqProcessor::frequency;
    if (p == Part::level) return EqProcessor::gain;
    const auto kind = panel >= 0 ? (Shape) (int) processor.value (panel, EqProcessor::shape) : Shape::bell;
    return kind == Shape::lowCut || kind == Shape::highCut ? EqProcessor::slope : EqProcessor::q;
}

Graph::Layout Graph::layout (int band, juce::Point<float> at) const
{
    const auto kind = (Shape) (int) processor.value (band, EqProcessor::shape);
    const bool cut = kind == Shape::lowCut || kind == Shape::highCut;
    std::vector<std::pair<Part, float>> all { { Part::power, 28.0f }, { Part::solo, 28.0f }, { Part::kind, 78.0f }, { Part::hz, 78.0f } };
    if (hasGain (kind)) all.push_back ({ Part::level, 76.0f });
    all.push_back ({ Part::width, cut ? 78.0f : 56.0f });
    all.push_back ({ Part::kill, 28.0f });
    all.push_back ({ Part::more, 26.0f });
    float wide = 10;
    for (const auto& one : all) wide += one.second;
    Layout l;
    l.box = juce::Rectangle<float> (wide, 34).withCentre ({ at.x, at.y - 38 });
    const bool under = at.y > toY (0) + 2 && at.y + 60 < (float) getHeight();
    if (under || l.box.getY() < 8) l.box.setY (at.y + 21);
    l.box.setX (juce::jlimit (8.0f, std::max (8.0f, (float) getWidth() - wide - 8), l.box.getX()));
    float x = l.box.getX() + 5;
    for (const auto& [part, w] : all)
    {
        l.parts.push_back ({ part, { x, l.box.getY(), w, l.box.getHeight() } });
        x += w;
    }
    return l;
}

// Measuring

void Graph::analyse (const Tap& tap, const Tap* wide, Spectrum& s, double passed)
{
    tap.latest (one.data(), length);
    if (wide != nullptr) wide->latest (two.data(), length);
    else std::fill (two.begin(), two.end(), 0.0f);
    for (size_t i = 0; i < (size_t) length; ++i) work[i] = { one[i] * hann[i], two[i] * hann[i] };
    fft->perform (work.data(), bins.data(), false);
    const auto over = [passed] (double each) { return (float) (1 - std::pow (1 - each, 40 * passed)); };
    const int speed = scene.speed;
    if (resting) return;
    const float rise = over (speed <= 0 ? 0.2 : speed == 1 ? 0.45 : 0.8), fall = scene.frozen ? 0 : over (speed <= 0 ? 0.035 : speed == 1 ? 0.09 : 0.25);
    for (size_t i = 0; i < s.size(); ++i)
    {
        const float power = (std::norm (bins[i]) + std::norm (bins[(size_t) length - i == (size_t) length ? 0 : (size_t) length - i])) / 2;
        const float db = juce::Decibels::gainToDecibels (std::sqrt (power) * 2.0f / (float) length, -160.0f);
        s[i] += (db - s[i]) * (db > s[i] ? rise : fall);
    }
}

double Graph::levelAt (const Spectrum& s, double hz) const
{
    const double bin = rate() / length, centre = hz / bin, reach = std::max (1.4, centre * 0.018);
    if (centre + 1 >= length / 2) return -400;
    double sum = 0, weight = 0;
    for (int i = std::max (1, (int) std::ceil (centre - reach)); i <= std::min (length / 2, (int) (centre + reach)); ++i)
    {
        const double w = 0.5 + 0.5 * std::cos (std::numbers::pi * (i - centre) / reach);
        sum += w * s[(size_t) i];
        weight += w;
    }
    return (weight > 0 ? sum / weight : -160) + scene.tilt / 10.0 * std::log2 (std::max (20.0, hz) / 1000);
}

float Graph::toLevel (double db) const
{
    const float bottom = (float) -scene.range - 6, h = (float) getHeight();
    return juce::jmap (juce::jlimit (bottom, 6.0f, (float) db), bottom, 6.0f, h + 2, h * 0.05f);
}

// Peaks that stand out

void Graph::findPeaks()
{
    constexpr int steps = 24;
    const int count = (int) (steps * std::log2 (18000.0 / 25)), near = steps / 2;
    std::vector<double> at ((size_t) count);
    const auto hz = [] (int i) { return 25 * std::exp2 ((double) i / steps); };
    for (int i = 0; i < count; ++i) at[(size_t) i] = levelAt (rest, hz (i));
    std::vector<std::pair<double, Peak>> found;
    for (int i = 1; i + 1 < count; ++i)
    {
        const double top = at[(size_t) i];
        if (top < -scene.range || top < at[(size_t) i - 1] || top <= at[(size_t) i + 1]) continue;
        double left = top, right = top;
        for (int k = i - 1; k >= std::max (0, i - near) && at[(size_t) k] <= top; --k) left = std::min (left, at[(size_t) k]);
        for (int k = i + 1; k <= std::min (count - 1, i + near) && at[(size_t) k] <= top; ++k) right = std::min (right, at[(size_t) k]);
        const double rises = top - std::max (left, right);
        if (rises < 5) continue;
        int a = i, b = i;
        while (a > 0 && at[(size_t) a] > top - rises / 2) --a;
        while (b < count - 1 && at[(size_t) b] > top - rises / 2) ++b;
        const double octaves = std::max (0.1, (double) (b - a) / steps);
        const double l = at[(size_t) i - 1], r = at[(size_t) i + 1], off = std::abs (l - 2 * top + r) > 1e-9 ? std::clamp ((l - r) / (2 * (l - 2 * top + r)), -0.5, 0.5) : 0;
        found.push_back ({ rises, { 25 * std::exp2 ((i + off) / steps), std::clamp (1 / (2 * std::sinh (std::numbers::ln2 / 2 * octaves)) * std::numbers::sqrt2 / 2, 0.5, 12.0), (float) top } });
    }
    std::sort (found.begin(), found.end(), [] (const auto& a, const auto& b) { return a.first > b.first; });
    if (found.size() > 10) found.resize (10);
    const std::lock_guard lock (guard);
    peaks.clear();
    for (const auto& f : found) peaks.push_back (f.second);
}

void Graph::rests (double passed)
{
    const auto at = scene.pointer;
    if (scene.holding && resting) return;
    bool close = false;
    if (scene.grabs && at.x >= 0 && ! scene.holding && ! scene.sketching && ! scene.frozen)
    {
        const std::lock_guard lock (guard);
        for (const auto& p : peaks) close = close || (std::abs (toX (p.hz) - at.x) < 70 && std::abs (toLevel (p.level) - at.y) < 50);
    }
    if (! close) rested = 0;
    else if (! resting) rested = at.getDistanceFrom (restAt) < 4 ? rested + passed : 0;
    if (! resting) restAt = at;
    resting = close && (resting || rested > 1.2);
}

int Graph::peakAt (juce::Point<float> at) const
{
    if (processor.view ("grab", 1) == 0) return -1;
    const std::lock_guard lock (guard);
    int best = -1;
    float nearest = 13;
    for (size_t i = 0; i < peaks.size(); ++i)
        if (const float d = at.getDistanceFrom ({ toX (peaks[i].hz), toLevel (peaks[i].level) }); d < nearest) { nearest = d; best = (int) i; }
    return best;
}

void Graph::measure()
{
    const auto columns = (size_t) getWidth() / 2 + 2;
    total.assign (columns, 0);
    std::array<bool, 4> any {};
    for (auto& p : placed) p.assign (columns, 0);
    const bool linear = processor.linearPhase();
    const double r = rate();
    for (int i = 0; i < maxBands; ++i)
    {
        const auto b = processor.band (i);
        auto& own = single[(size_t) i];
        own.clear();
        if (! b.on) continue;
        own.resize (columns);
        const double gain = b.gain + processor.liveGain (i);
        const Curve lift (b, gain, r, linear);
        auto& sum = b.place == Place::stereo ? total : placed[(size_t) b.place - 1];
        const bool counts = processor.shows (i);
        if (b.place != Place::stereo && counts) any[(size_t) b.place - 1] = true;
        for (size_t c = 0; c < columns; ++c)
        {
            own[c] = lift (toHz ((float) c * 2));
            if (counts) sum[c] += own[c];
        }
    }
    if (const double at = processor.lowMonoAt(); at > 0)
    {
        auto& sides = placed[(size_t) Place::side - 1];
        any[(size_t) Place::side - 1] = true;
        for (size_t c = 0; c < columns; ++c) sides[c] += 20 * std::log10 (lowMonoGain (toHz ((float) c * 2), at) + 1e-6);
    }
    restLine.clear();
    if (processor.Base::on ("rest"))
    {
        const auto bands = processor.seenBands();
        if (bands != restBands || restRate != r || restWeight[0].size() != columns)
        {
            restBands = bands;
            restRate = r;
            const auto shares = Rest::shares (bands, r);
            for (auto& w : restWeight) w.assign (columns, 0);
            for (size_t i = 0; i < bands.size(); ++i)
                if (shares[i] > 0)
                    for (size_t c = 0; c < columns; ++c) restWeight[(size_t) bands[i].place][c] += (float) (shares[i] * Rest::cover (bands[i], toHz ((float) c * 2), r));
        }
        const double live = processor.restGain();
        restLine.resize (columns);
        for (size_t c = 0; c < columns; ++c) total[c] += restLine[c] = live * (1 - restWeight[0][c]);
        for (size_t p = 0; p < 4; ++p)
            for (size_t c = 0; c < columns; ++c) placed[p][c] -= live * restWeight[p + 1][c];
    }
    for (size_t p = 0; p < 4; ++p) places[p] = any[p];
}

// The dot for everything else

juce::Point<float> Graph::restSpot() const
{
    const float range = processor.value ("restrange") * (processor.pick ("restkind") == 1 ? 1.0f : -1.0f);
    return { (float) getWidth() - 22, juce::jlimit (16.0f, foot() - 14, toY (range)) };
}

void Graph::chooseRest (bool yes)
{
    if (yes) choose (-1);
    restPicked = yes && processor.Base::on ("rest");
    show();
    if (changed) changed();
}

void Graph::pullRest (float y)
{
    const bool up = processor.pick ("restkind") == 1;
    processor.put ("restrange", (float) juce::jlimit (0.0, 30.0, toDb (y) * (up ? 1 : -1)));
}

juce::String Graph::restCovers() const
{
    const auto bands = processor.seenBands();
    const auto shares = Rest::shares (bands, rate());
    juce::StringArray parts;
    int from2 = -1;
    constexpr int steps = 90;
    const auto hz = [] (int i) { return 20 * std::pow (1000.0, i / (double) steps); };
    const auto word = [] (double v) { return v < 1000 ? juce::String (juce::roundToInt (v / 10) * 10) + " Hz" : juce::String (v / 1000, v < 9950 ? 1 : 0) + " kHz"; };
    for (int i = 0; i <= steps + 1; ++i)
    {
        double taken = i > steps ? 1 : 0;
        for (size_t b = 0; b < bands.size() && i <= steps; ++b) if (shares[b] > 0 && bands[b].place == Place::stereo) taken += shares[b] * Rest::cover (bands[b], hz (i), rate());
        if (taken < 0.5 && from2 < 0) from2 = i;
        if (taken < 0.5 || from2 < 0) continue;
        parts.add (from2 == 0 && i > steps ? "everything" : from2 == 0 ? "up to " + word (hz (i)) : i > steps ? "above " + word (hz (from2)) : word (hz (from2)) + " to " + word (hz (i)));
        from2 = -1;
    }
    return parts.isEmpty() ? "Nothing is left over" : "Covers " + parts.joinIntoString (", ");
}

void Graph::drawRest (juce::Graphics& g) const
{
    if (! processor.Base::on ("rest")) return;
    const auto tint = Skin::glass (3);
    const auto at = restSpot();
    const bool strong = restPicked || restOver;
    if (strong)
    {
        g.setGradientFill (juce::ColourGradient (tint.withAlpha (0.5f), at.x, at.y, tint.withAlpha (0.0f), at.x + 32, at.y, true));
        g.fillEllipse (juce::Rectangle<float> (64, 64).withCentre (at));
    }
    const float r = restPicked ? 13.0f : restOver ? 12.0f : 10.5f;
    const auto pane = Skin::lozenge (at, r);
    g.setGradientFill (juce::ColourGradient (tint.brighter (0.45f), at.x, at.y - r, tint.darker (0.12f), at.x, at.y + r, false));
    g.fillPath (pane);
    g.setColour (restPicked ? Skin::ivory : Skin::night.withAlpha (0.85f));
    g.strokePath (pane, juce::PathStrokeType (restPicked ? 2.0f : 1.5f));
    g.setColour (tint);
    g.setFont (Skin::font (13, Skin::bold));
    const bool low = at.y > (float) getHeight() / 2 && at.y + 32 < foot();
    g.drawText ("Everything else", juce::Rectangle<float> (140, 16).withPosition (at.x - 128, low ? at.y + 15 : at.y - 31), juce::Justification::right);
}

void Graph::show()
{
    {
        const std::lock_guard lock (guard);
        if (panel >= 0 && drag != Drag::value && drag != Drag::solo && entry.part == Part::none) panelAt = handle (panel);
        shared = { selected, dragged, hovered, ghost, group, lasso, processor.view ("beside", 1) != 0 ? panel : -1, panelAt, part, entry, processor.listen, frozen, processor.view ("before", 1) != 0, processor.view ("after", 1) != 0, processor.view ("speed", 1), processor.view ("range", 90), processor.view ("tilt", 45), processor.view ("span", 0), processor.view ("bins", 13), processor.view ("outside", 0) != 0, keys(), processor.view ("grab", 1) != 0, processor.view ("preview", 1) != 0, sketching, drag != Drag::none, pointer, peak, line, stroke, born, smart };
    }
    if (! ownThread()) repaint();
}

void Graph::follow()
{
    if (panel >= 0 && ! used (panel)) { panel = -1; entry = {}; }
    if (selected >= 0 && ! used (selected)) choose (-1);
    if (restPicked && ! processor.Base::on ("rest")) restPicked = false;
    show();
}

void Graph::advance (double passed)
{
    {
        const std::lock_guard lock (guard);
        scene = shared;
    }
    if (1 << scene.order != length) resolve (scene.order);
    rests (passed);
    if (scene.before) analyse (processor.before, &processor.beforeWide, pre, passed);
    analyse (processor.after, &processor.afterWide, post, passed);
    if (scene.outside) analyse (processor.outside, nullptr, side, passed);
    const float slow = (float) (1 - std::exp (-passed / 0.7));
    for (size_t i = 0; i < rest.size(); ++i) rest[i] += (post[i] - rest[i]) * slow;
    if (! resting && (sincePeaks += passed) > 0.15) { sincePeaks = 0; findPeaks(); }
    double most = 0;
    for (int i = 0; i < maxBands; ++i)
        if (const auto b = processor.band (i); b.on && hasGain (b.shape)) most = std::max ({ most, std::abs (b.gain), std::abs (b.gain + b.range) });
    if (processor.Base::on ("rest")) most = std::max (most, (double) processor.value ("restrange"));
    if (scene.span > 0) wantedSpan = scene.span * 1.2;
    else if (! scene.holding) wantedSpan = most > 13.5 ? 36 : 14.4;
    else if (most > 13.2) wantedSpan = 36;
    if (const double off = wantedSpan - span; off != 0) span = std::abs (off) < 0.05 ? wantedSpan : span + off * (1 - std::exp (-passed * 11.5));
    measure();
    flow (passed);
}

// The sketched line

void Graph::flow (double passed)
{
    const auto toward = [passed] (double time) { return (float) (1 - std::exp (-passed / time)); };
    if (scene.stroke.empty())
    {
        if (ink.empty()) return;
        melt = std::min (1.0f, melt + (float) (passed / 0.55));
        if (melt < 1) return;
        ink.clear();
        wet = 0;
        return;
    }
    if (melt > 0) { ink.clear(); wet = 0; melt = 0; }
    const auto aim = smoothed (scene.stroke);
    int first = 0, end = (int) aim.size();
    while (first < end && aim[(size_t) first] < 0) ++first;
    while (end > first && aim[(size_t) end - 1] < 0) --end;
    std::vector<float> next;
    for (int i = first; i < end; ++i)
    {
        const float to2 = (float) toDb (aim[(size_t) i]);
        const int was = i - inkStart;
        next.push_back (juce::isPositiveAndBelow (was, (int) ink.size()) ? ink[(size_t) was] + (to2 - ink[(size_t) was]) * toward (0.05) : to2);
    }
    ink = std::move (next);
    inkStart = first;
    wet += (1 - wet) * toward (0.12);
}

void Graph::drawInk (juce::Graphics& g) const
{
    const auto spark = [&g] (juce::Point<float> at, float strength)
    {
        g.setGradientFill (juce::ColourGradient (Skin::ivory.withAlpha (0.45f * strength), at.x, at.y, Skin::glass (4).withAlpha (0.0f), at.x + 30, at.y, true));
        g.fillEllipse (juce::Rectangle<float> (60, 60).withCentre (at));
        g.setColour (Skin::ivory.withAlpha (strength));
        g.fillPath (Skin::lozenge (at, 5.5f));
    };
    if (scene.sketching && scene.stroke.empty() && scene.pointer.x >= 0 && scene.pointer.y < foot()) spark (scene.pointer, 0.6f);
    if (ink.size() < 2) return;
    const float done = melted(), left = 1 - done, zero = toY (0);
    std::vector<juce::Point<float>> points;
    float top = zero, bottom = zero;
    for (size_t i = 0; i < ink.size(); ++i)
    {
        const size_t c = ((size_t) inkStart + i) * 2;
        const double target = c < total.size() ? total[c] : 0;
        const float y = toY (ink[i] + (target - ink[i]) * done);
        points.push_back ({ (float) c * 2, y });
        top = std::min (top, y);
        bottom = std::max (bottom, y);
    }
    juce::Path p;
    p.startNewSubPath (points[0]);
    for (size_t i = 1; i + 1 < points.size(); ++i) p.quadraticTo (points[i], (points[i] + points[i + 1]) / 2);
    p.lineTo (points.back());

    const float a = points.front().x, b = points.back().x, wide = b - a, reach = std::max (20.0f, std::max (zero - top, bottom - zero));
    auto under = p;
    under.lineTo (b, zero);
    under.lineTo (a, zero);
    under.closeSubPath();
    juce::ColourGradient light (Skin::glass (4).withAlpha (0.34f * left), 0, zero - reach, Skin::glass (4).withAlpha (0.34f * left), 0, zero + reach, false);
    light.addColour (0.5, Skin::glass (4).withAlpha (0.02f * left));
    g.setGradientFill (light);
    g.fillPath (under);

    const bool rightward = std::abs (scene.pointer.x - b) <= std::abs (scene.pointer.x - a);
    const float fade = juce::jlimit (0.02f, 0.45f, 70 / std::max (1.0f, wide));
    const auto along = [&] (Colour one3, Colour two3, float alpha)
    {
        juce::ColourGradient c (one3.withAlpha (rightward ? 0.0f : alpha), a, 0, two3.withAlpha (rightward ? alpha : 0.0f), b, 0, false);
        if (rightward) c.addColour (fade, one3.interpolatedWith (two3, fade).withAlpha (alpha));
        else c.addColour (1 - fade, one3.interpolatedWith (two3, 1 - fade).withAlpha (alpha));
        return c;
    };
    const float shown = 1 - done * done * done;
    for (const auto& [width, alpha] : { std::pair { 26.0f, 0.025f }, { 19.0f, 0.035f }, { 13.0f, 0.05f }, { 8.5f, 0.08f }, { 5.0f, 0.16f } })
    {
        g.setGradientFill (along (Skin::glass (1), Skin::glass (4), alpha * shown));
        g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.setGradientFill (along (Skin::ivory, Skin::ivory, shown));
    g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (left > 0.02f) spark (rightward ? points.back() : points.front(), left);
}

juce::Path Graph::trace (const Spectrum& s) const
{
    juce::Path p;
    std::vector<juce::Point<float>> points;
    for (float x = 0; x <= (float) getWidth() + 3; x += 3)
    {
        const double db = levelAt (s, toHz (x));
        if (db < -300) break;
        points.push_back ({ x, toLevel (db) });
    }
    if (points.size() < 3) return p;
    p.startNewSubPath (points[0]);
    for (size_t i = 1; i + 1 < points.size(); ++i) p.quadraticTo (points[i], (points[i] + points[i + 1]) / 2);
    p.lineTo (points.back());
    return p;
}

// Drawing

void Graph::drawBackdrop (float scale)
{
    const auto w = (float) getWidth(), h = (float) getHeight();
    backdropSpan = span;
    backdropFrom = from;
    backdropTo = to;
    backdropLook = scene.range * 2 + (scene.keys ? 1 : 0) + processor.view ("tuning", 440) * 1000;
    const double octave = w / std::log2 (backdropTo / backdropFrom);
    backdrop = juce::Image (juce::Image::RGB, juce::roundToInt (w * scale), juce::roundToInt (h * scale), false);
    juce::Graphics g (backdrop);
    g.addTransform (juce::AffineTransform::scale (scale));
    g.setGradientFill (juce::ColourGradient (Skin::dusk, w / 2, h * 0.42f, Skin::night, w / 2, h * 1.25f, true));
    g.fillAll();
    juce::Path lead;
    const float cell = 56;
    for (float x = -h; x < w; x += cell)
    {
        lead.startNewSubPath (x, 0);
        lead.lineTo (x + h, h);
        lead.startNewSubPath (x, h);
        lead.lineTo (x + h, 0);
    }
    g.setColour (juce::Colours::white.withAlpha (0.014f));
    g.strokePath (lead, juce::PathStrokeType (1));
    g.setFont (Skin::font (12));
    for (int decade = 10; decade <= 10000; decade *= 10)
        for (int m = 1; m < 10; ++m)
        {
            const int hz = decade * m;
            if (hz > 20000) break;
            const bool named = m == 1 || m == 2 || m == 5 || (octave > 260 && m % 2 == 1) || octave > 420;
            const float x = toX (hz);
            g.setColour (juce::Colours::white.withAlpha (m == 1 ? 0.085f : named ? 0.05f : 0.022f));
            g.fillRect (x, 0.0f, 1.0f, h);
            if (! named || hz < 20 || scene.keys) continue;
            g.setColour (Skin::faint);
            g.drawText (hz < 1000 ? juce::String (hz) : juce::String (hz / 1000) + "k", juce::Rectangle<float> (x - 24, h - 24, 48, 16), juce::Justification::centred);
        }
    if (scene.keys) drawKeys (g, true);
    for (int db = 0; db > -scene.range; db -= scene.range > 70 ? 20 : 10)
    {
        const float y = toLevel (db);
        g.setColour (Skin::faint.withAlpha (0.55f));
        g.fillRect (0.0f, y, 5.0f, 1.0f);
        if (y < h - 44) g.drawText (juce::String (db), juce::Rectangle<float> (9, y - 8, 36, 16), juce::Justification::left);
    }
    const int unit = span > 22 ? 10 : span > 10 ? 6 : span > 5 ? 2 : 1;
    for (int db = -30; db <= 30; db += unit)
    {
        const float y = toY (db);
        if (y < 14 || y > h - 30) continue;
        g.setColour (juce::Colours::white.withAlpha (db == 0 ? 0.17f : 0.05f));
        g.fillRect (0.0f, y, w, 1.0f);
        if (y < 60) continue;
        g.setColour (Skin::faint);
        g.drawText ((db > 0 ? "+" : "") + juce::String (db), juce::Rectangle<float> (w - 46, y - 18, 36, 16), juce::Justification::right);
    }
}

void Graph::drawKeys (juce::Graphics& g, bool base) const
{
    const float top = foot();
    if (base) return ::keys::draw (g, top, (float) getWidth(), from, to, processor.view ("tuning", 440), [this] (double hz) { return toX (hz); });
    for (int i = 0; i < maxBands; ++i)
        if (used (i))
        {
            g.setColour (Skin::glass (i));
            g.fillPath (Skin::lozenge ({ toX (processor.value (i, EqProcessor::frequency)), top + 8 }, i == scene.selected ? 6.0f : 4.5f));
        }
}

void Graph::drawPeaks (juce::Graphics& g) const
{
    if (! scene.grabs || scene.pointer.x < 0 || scene.holding || scene.sketching) return;
    std::vector<Peak> all;
    {
        const std::lock_guard lock (guard);
        all = peaks;
    }
    bool close = false;
    for (const auto& p : all) close = close || (std::abs (toX (p.hz) - scene.pointer.x) < 70 && std::abs (toLevel (p.level) - scene.pointer.y) < 50);
    if (! close) return;
    if (resting)
    {
        g.setColour (Skin::muted);
        g.setFont (Skin::font (12.5f));
        g.drawText ("Spectrum held. Drag a peak", juce::Rectangle<float> (220, 18).withPosition ((float) getWidth() / 2 - 110, 10), juce::Justification::centred);
    }
    for (size_t i = 0; i < all.size(); ++i)
    {
        const juce::Point<float> at (toX (all[i].hz), toLevel (all[i].level));
        const bool strong = (int) i == scene.peak;
        g.setColour (Skin::night);
        g.fillEllipse (juce::Rectangle<float> (12, 12).withCentre (at));
        g.setColour (Skin::ivory.withAlpha (strong ? 1.0f : 0.6f));
        g.drawEllipse (juce::Rectangle<float> (strong ? 13.0f : 9.0f, strong ? 13.0f : 9.0f).withCentre (at), 1.6f);
        if (! strong) continue;
        g.setFont (Skin::font (12.5f));
        g.drawText (processor.parameter (0, EqProcessor::frequency).getText (processor.parameter (0, EqProcessor::frequency).convertTo0to1 ((float) all[i].hz), 0) + "   " + noteName (all[i].hz), juce::Rectangle<float> (180, 18).withCentre ({ juce::jlimit (92.0f, (float) getWidth() - 92, at.x), at.y - 20 }), juce::Justification::centred);
    }
}

void Graph::drawPreview (juce::Graphics& g) const
{
    if (! scene.previews || scene.pointer.x < 0 || scene.holding || scene.sketching || scene.hovered >= 0 || scene.ghost >= 0 || scene.peak >= 0 || scene.panel >= 0 || scene.pointer.y >= foot() || vacant() < 0) return;
    const double hz = toHz (scene.pointer.x), gain = std::clamp (toDb (scene.pointer.y), -30.0, 30.0), r = rate();
    const auto shape = shapeAt (hz);
    const auto d = prototype (shape, 2, hz, hasGain (shape) ? gain : 0, std::numbers::sqrt2 / 2, r);
    juce::Path p;
    for (float x = 0; x <= (float) getWidth() + 4; x += 4)
    {
        const float y = juce::jlimit (-20.0f, (float) getHeight() + 20, toY (10 * std::log10 (analoguePower (d, 2 * std::numbers::pi * toHz (x) / r) + 1e-14)));
        if (x == 0) p.startNewSubPath (x, y);
        else p.lineTo (x, y);
    }
    juce::Path dashed;
    const float dash[] { 3, 5 };
    juce::PathStrokeType (1.1f).createDashedStroke (dashed, p, dash, 2);
    g.setColour (Skin::ivory.withAlpha (0.28f));
    g.fillPath (dashed);
}

void Graph::drawPanel (juce::Graphics& g) const
{
    const int band = scene.panel;
    if (band < 0 || ! used (band)) return;
    const auto l = layout (band, scene.panelAt);
    const auto tint = Skin::glass (band);
    g.setColour (Skin::panel.withAlpha (0.96f));
    g.fillRoundedRectangle (l.box, 9);
    g.setColour (tint.withAlpha (0.65f));
    g.drawRoundedRectangle (l.box, 9, 1);
    const bool cut = (Shape) (int) processor.value (band, EqProcessor::shape) == Shape::lowCut || (Shape) (int) processor.value (band, EqProcessor::shape) == Shape::highCut;
    for (const auto& [part, area] : l.parts)
    {
        const bool over = part == scene.part;
        if (over)
        {
            g.setColour (juce::Colours::white.withAlpha (0.07f));
            g.fillRoundedRectangle (area.reduced (1, 4), 6);
        }
        const auto icon = part == Part::power ? Skin::Icon::power : part == Part::solo ? Skin::Icon::listen : part == Part::kill ? Skin::Icon::remove : part == Part::more ? Skin::Icon::down : Skin::Icon::none;
        if (icon != Skin::Icon::none)
        {
            const bool lit = part == Part::power ? processor.value (band, EqProcessor::active) > 0.5f : part == Part::solo && scene.listen == band;
            g.setColour (lit ? tint : over ? Skin::ivory : Skin::muted);
            const float size = part == Part::more ? 10.0f : 13.0f;
            g.strokePath (Skin::icon (icon, juce::Rectangle<float> (size, size).withCentre (area.getCentre())), juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            continue;
        }
        const auto f = part == Part::kind ? EqProcessor::shape : part == Part::hz ? EqProcessor::frequency : part == Part::level ? EqProcessor::gain : cut ? EqProcessor::slope : EqProcessor::q;
        const bool typing = scene.entry.part == part;
        auto text = typing ? scene.entry.text : processor.parameter (band, f).getCurrentValueAsText();
        if (! typing && f == EqProcessor::q) text = "Q " + text;
        const auto font = Skin::font (13, part == Part::kind ? Skin::medium : Skin::bold);
        if (typing)
        {
            g.setColour (Skin::night);
            g.fillRoundedRectangle (area.reduced (2, 5), 5);
            const float wide = juce::jmin (area.getWidth() - 8, juce::GlyphArrangement::getStringWidth (font, text));
            const auto words = juce::Rectangle<float> (wide, 18).withCentre (area.getCentre());
            g.setColour (scene.entry.fresh ? tint.withAlpha (0.45f) : Skin::ivory);
            g.fillRect (scene.entry.fresh ? words.expanded (2, 0) : juce::Rectangle<float> (words.getRight() + 1, words.getY() + 1, 1.2f, 16));
        }
        g.setColour (part == Part::kind && ! over ? Skin::muted : Skin::ivory);
        g.setFont (font);
        g.drawText (text, area, juce::Justification::centred);
    }
}

void Graph::drawRange (juce::Graphics& g) const
{
    if (scene.selected < 0 || ! used (scene.selected) || processor.value (scene.selected, EqProcessor::ranged) < 0.5f) return;
    const auto tint = Skin::glass (scene.selected);
    const float y = (float) getHeight() - 42, a = std::max (8.0f, toX (processor.value (scene.selected, EqProcessor::low))), b = std::min ((float) getWidth() - 8, toX (processor.value (scene.selected, EqProcessor::high)));
    g.setColour (tint.withAlpha (0.10f));
    g.fillRect (juce::Rectangle<float> (a, y - 13, b - a, 26));
    g.setColour (tint.withAlpha (0.8f));
    g.fillRect (juce::Rectangle<float> (a, y - 1, b - a, 2));
    for (float x : { a, b })
    {
        g.setColour (Skin::night);
        g.fillPath (Skin::lozenge ({ x, y }, 8));
        g.setColour (tint);
        g.strokePath (Skin::lozenge ({ x, y }, 8), juce::PathStrokeType (2));
    }
    if (b - a < 190) return;
    g.setFont (Skin::font (12));
    const auto label = processor.parameter (scene.selected, EqProcessor::low).getCurrentValueAsText() + "  to  " + processor.parameter (scene.selected, EqProcessor::high).getCurrentValueAsText();
    const float wide = juce::GlyphArrangement::getStringWidth (Skin::font (12), label) + 20;
    const auto box = juce::Rectangle<float> (wide, 20).withCentre ({ (a + b) / 2, y });
    g.setColour (Skin::night);
    g.fillRoundedRectangle (box, 6);
    g.setColour (Skin::ivory);
    g.drawText (label, box, juce::Justification::centred);
}

// The smart panel's curves

void Graph::drawSmart (juce::Graphics& g, bool behind) const
{
    const auto& s = scene.smart;
    const auto w = (float) getWidth(), h = foot();
    const auto trace2 = [&] (auto&& at, bool back, juce::Path& p)
    {
        for (int k = 0; k < Listen::points; ++k)
        {
            const int i = back ? Listen::points - 1 - k : k;
            const juce::Point<float> spot (toX (Listen::hertz (i)), toHeard (at ((size_t) i)));
            if (k == 0 && ! back) p.startNewSubPath (spot);
            else p.lineTo (spot);
        }
    };
    if (behind)
    {
        if (s.band)
        {
            juce::Path wide, middle, dashed;
            trace2 ([&] (size_t i) { return s.level[i] + s.spread[i]; }, false, wide);
            trace2 ([&] (size_t i) { return s.level[i] - s.spread[i]; }, true, wide);
            wide.closeSubPath();
            trace2 ([&] (size_t i) { return s.level[i]; }, false, middle);
            g.setColour (Skin::glass (4).withAlpha (0.15f));
            g.fillPath (wide);
            const float dash[] { 5, 5 };
            juce::PathStrokeType (1.3f).createDashedStroke (dashed, middle, dash, 2);
            g.setColour (Skin::glass (4).withAlpha (0.8f));
            g.fillPath (dashed);
        }
        if (s.heardAny)
        {
            juce::Path p;
            trace2 ([&] (size_t i) { return s.heard[i]; }, false, p);
            g.setColour (Skin::glass (6).withAlpha (0.95f));
            g.strokePath (p, juce::PathStrokeType (1.7f, juce::PathStrokeType::curved));
        }
        return;
    }
    if (s.low > 0)
        for (bool low : { true, false })
        {
            const float x = toX (low ? s.low : s.high);
            g.setColour (Skin::night.withAlpha (0.55f));
            g.fillRect (low ? juce::Rectangle<float> (0, 0, x, h) : juce::Rectangle<float> (x, 0, w - x, h));
            g.setColour (Skin::ivory.withAlpha (0.35f));
            g.fillRect (x - 0.5f, 0.0f, 1.0f, h);
            g.setColour (Skin::ivory);
            g.fillRoundedRectangle (juce::Rectangle<float> (6, 24).withCentre ({ x, (float) getHeight() * 0.86f }), 3);
        }
    const auto gem = [&] (juce::Point<float> at, Colour c, bool full, const juce::String& text)
    {
        const auto shape = Skin::lozenge (at, 10);
        g.setColour (full ? c : Skin::night);
        g.fillPath (shape);
        g.setColour (full ? Skin::night : c);
        g.strokePath (shape, juce::PathStrokeType (1.6f));
        g.setColour (full ? Skin::night : c);
        g.setFont (Skin::font (11, Skin::bold));
        g.drawText (text, juce::Rectangle<float> (24, 14).withCentre (at), juce::Justification::centred);
    };
    for (int i = 0; i < (int) s.marks.size(); ++i)
    {
        const auto& m = s.marks[(size_t) i];
        const juce::Point<float> at (toX (m.hz), toHeard (m.level) - 18);
        if (i == s.pick)
        {
            g.setColour (Skin::glass (0).withAlpha (0.1f));
            g.fillRect (at.x - 14, 0.0f, 28.0f, h);
            g.setColour (Skin::ivory);
            g.setFont (Skin::font (12, Skin::bold));
            g.drawText (juce::String (juce::roundToInt (m.hz)) + " Hz", juce::Rectangle<float> (80, 16).withCentre (at.translated (0, -19)), juce::Justification::centred);
        }
        gem (at, m.state == 1 ? Skin::glass (3) : m.state == 2 || m.note ? Skin::muted : Skin::glass (0), m.state == 1, juce::String (i + 1));
    }
    for (bool low : { true, false })
        if (const double hz = low ? s.lowCut : s.highCut; hz > 0)
        {
            const bool lit = low ? s.lowOn : s.highOn;
            const auto c = lit ? Skin::glass (5) : Skin::muted;
            const float x = toX (hz), dash[] { 4, 4 };
            g.setColour (c);
            g.drawDashedLine ({ x, 0, x, h }, dash, 2, 1);
            gem ({ x, toY (0) }, c, lit, low ? "L" : "H");
        }
    float x = 60;
    g.setFont (Skin::font (12));
    const auto legend = [&] (Colour c, const juce::String& text)
    {
        g.setColour (c);
        g.fillRect (x, 19.0f, 16.0f, 2.5f);
        g.setColour (Skin::muted);
        const float wide = juce::GlyphArrangement::getStringWidth (Skin::font (12), text);
        g.drawText (text, juce::Rectangle<float> (x + 22, 11, wide + 6, 18), juce::Justification::centredLeft);
        x += wide + 46;
    };
    if (s.heardAny) legend (Skin::glass (6), "Your sound");
    if (s.band) legend (Skin::glass (4), "Target and its usual range");
    legend (Skin::ivory, "What the EQ does");
}

void Graph::draw (juce::Graphics& g, juce::Rectangle<float> area, float scale)
{
    const auto w = (float) getWidth(), h = (float) getHeight();
    const int tuned = processor.view ("tuning", 440) * 1000;
    if (backdrop.isNull() || std::abs (backdropSpan - span) > 0 || std::abs (backdropFrom - from) > 0 || std::abs (backdropTo - to) > 0 || backdropLook != scene.range * 2 + (scene.keys ? 1 : 0) + tuned || backdrop.getWidth() != juce::roundToInt (w * scale) || backdrop.getHeight() != juce::roundToInt (h * scale)) drawBackdrop (scale);
    g.drawImage (backdrop, area);
    if (total.empty()) return;

    // Spectrum

    if (auto fill = trace (pre); ! fill.isEmpty() && scene.before)
    {
        fill.lineTo (fill.getCurrentPosition().x, h + 4);
        fill.lineTo (0, h + 4);
        fill.closeSubPath();
        g.setGradientFill (juce::ColourGradient (Colour (0xff8088c8).withAlpha (0.24f), 0, h * 0.25f, Colour (0xff8088c8).withAlpha (0.03f), 0, h, false));
        g.fillPath (fill);
    }
    if (scene.after)
    {
        g.setColour (Colour (0xffb9c0f5).withAlpha (0.5f));
        g.strokePath (trace (post), juce::PathStrokeType (1.2f, juce::PathStrokeType::curved));
    }

    if (scene.outside)
    {
        g.setColour (Skin::glass (0).withAlpha (0.55f));
        g.strokePath (trace (side), juce::PathStrokeType (1.2f, juce::PathStrokeType::curved));
    }

    if (scene.smart.on) drawSmart (g, true);

    // Glass

    const auto curve = [&] (auto&& value)
    {
        juce::Path p;
        for (size_t c = 0; c < total.size(); ++c)
        {
            const float y = juce::jlimit (-20.0f, h + 20, toY (value (c)));
            if (c == 0) p.startNewSubPath (0, y);
            else p.lineTo ((float) c * 2, y);
        }
        return p;
    };
    const float zero = toY (0);
    if (scene.listen >= 0 && used (scene.listen))
    {
        const auto b = processor.band (scene.listen);
        const bool low = b.shape == Shape::lowShelf || b.shape == Shape::lowCut, high = b.shape == Shape::highShelf || b.shape == Shape::highCut;
        const double q = low || high ? 0.7071 : std::max (0.5, b.q);
        juce::Path heard;
        heard.startNewSubPath (0, h);
        for (float x = 0; x <= w + 4; x += 4)
        {
            const double t = toHz (x) / b.frequency, whole = std::hypot (1 - t * t, t / q);
            heard.lineTo (x, h - 0.5f * h * (float) ((low ? 1 : high ? t * t : t / q) / whole));
        }
        heard.lineTo (w + 4, h);
        heard.closeSubPath();
        g.setGradientFill (juce::ColourGradient (Skin::glass (scene.listen).withAlpha (0.34f), 0, h / 2, Skin::glass (scene.listen).withAlpha (0.08f), 0, h, false));
        g.fillPath (heard);
        if (scene.holding && hasGain (b.shape))
        {
            g.setColour (Skin::ivory);
            g.setFont (Skin::font (14, Skin::bold));
            const double loud = 20 * std::log10 (std::max (1e-3f, processor.loudness.load (std::memory_order_relaxed)));
            g.drawText ("Listening level " + juce::String (loud > 0.05 ? "+" : "") + juce::String (std::abs (loud) < 0.05 ? 0.0 : loud, 1) + " dB", juce::Rectangle<float> (w / 2 - 120, h / 2 - 30, 240, 20), juce::Justification::centred);
        }
    }
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < maxBands; ++i)
        {
            const auto& own = single[(size_t) i];
            const bool strong = i == scene.selected || i == scene.hovered;
            if (own.empty() || strong != (pass == 1)) continue;
            const auto tint = Skin::glass (i).withMultipliedAlpha ((scene.listen >= 0 && scene.listen != i ? 0.3f : 1.0f) * (scene.born[(size_t) i] && ! ink.empty() ? melted() : 1.0f));
            auto p = curve ([&] (size_t c) { return own[c]; });
            const auto line = p;
            p.lineTo (w + 4, zero);
            p.lineTo (0, zero);
            p.closeSubPath();
            const auto b = processor.band (i);
            const double tall = hasGain (b.shape) ? std::max (3.0, std::abs (b.gain + processor.liveGain (i))) : span.load();
            const float reach = (float) (tall / (2 * span)) * h;
            juce::ColourGradient light (tint.withAlpha (strong ? 0.62f : 0.36f), 0, zero - reach, tint.withAlpha (strong ? 0.62f : 0.36f), 0, zero + reach, false);
            light.addColour (0.5, tint.withAlpha (strong ? 0.10f : 0.04f));
            g.setGradientFill (light);
            g.fillPath (p);
            const auto strength = [&] (size_t c)
            {
                const float away = juce::jlimit (0.0f, 1.0f, std::abs (toY (own[c]) - zero) / 14);
                return tint.withAlpha ((strong ? 0.95f : 0.5f) * std::sqrt (away) * (1.5f - 0.5f * away));
            };
            juce::ColourGradient along (strength (0), 0, 0, strength (own.size() - 1), w, 0, false);
            for (int k = 1; k < 64; ++k) along.addColour (k / 64.0, strength ((own.size() - 1) * (size_t) k / 64));
            g.setGradientFill (along);
            g.strokePath (line, juce::PathStrokeType (strong ? 1.5f : 1.0f));
            if (std::abs (b.range) > 0.01 && hasGain (b.shape))
            {
                const auto end = marker (i);
                const float x = end.x, a = toY (b.gain), y = end.y;
                g.setColour (tint.withAlpha (strong ? 0.9f : 0.5f));
                const float dash[] { 2, 4 };
                g.drawDashedLine ({ x, a, x, y }, dash, 2, 1.5f);
                g.strokePath (Skin::lozenge ({ x, y }, 5), juce::PathStrokeType (1.5f));
            }
        }

    if (restLine.size() == total.size())
    {
        auto p = curve ([&] (size_t c) { return restLine[c]; });
        const auto line2 = p;
        p.lineTo (w + 4, zero);
        p.lineTo (0, zero);
        p.closeSubPath();
        g.setColour (Skin::glass (3).withAlpha (0.2f));
        g.fillPath (p);
        g.setColour (Skin::glass (3).withAlpha (0.75f));
        g.strokePath (line2, juce::PathStrokeType (1.3f));
    }

    // Curve

    bool spectral = false;
    for (int i = 0; i < maxBands; ++i) spectral = spectral || (processor.value (i, EqProcessor::on) > 0.5f && processor.value (i, EqProcessor::spectral) > 0.5f);
    if (spectral)
    {
        g.setColour (Skin::ivory.withAlpha (0.55f));
        g.strokePath (curve ([&] (size_t c) { return total[c] + processor.spectralGain (toHz ((float) c * 2)); }), juce::PathStrokeType (1.1f));
    }
    struct Line { juce::Path path; Colour tint; const char* name; float end; };
    std::vector<Line> drawn;
    const auto pair = [&] (size_t a, size_t b)
    {
        static const char* const names[] { "Left", "Right", "Mid", "Side" };
        static const Colour tints[] { Colour (0xff8ec5ff), Colour (0xffffa98a), Colour (0xfff4f1e6), Colour (0xffc79bff) };
        if (! places[a] && ! places[b]) return;
        for (auto p : { a, b })
            if (placed[p].size() == total.size()) drawn.push_back ({ curve ([&] (size_t c) { return total[c] + placed[p][c]; }), tints[p], names[p], 0 });
    };
    pair (0, 1);
    pair (2, 3);
    if (drawn.empty()) drawn.push_back ({ curve ([&] (size_t c) { return total[c]; }), Skin::ivory, nullptr, 0 });
    const float quiet = ink.empty() ? 1.0f : 1 - 0.7f * wet * (1 - melted());
    for (const auto& one2 : drawn)
        for (const auto& [width, alpha] : { std::pair { 12.0f, 0.045f }, { 7.0f, 0.08f }, { drawn.size() > 1 ? 1.9f : 2.4f, 1.0f } })
        {
            g.setColour (one2.tint.withAlpha (alpha * quiet));
            g.strokePath (one2.path, juce::PathStrokeType (width, juce::PathStrokeType::curved));
        }
    if (drawn.size() > 1)
    {
        float x = w - 60 - 52 * (float) drawn.size();
        g.setFont (Skin::font (12.5f, Skin::bold));
        for (const auto& one2 : drawn)
        {
            g.setColour (one2.tint);
            g.fillEllipse (x, 17, 7, 7);
            g.drawText (one2.name, juce::Rectangle<float> (x + 11, 12, 40, 17), juce::Justification::left);
            x += 52;
        }
    }
    drawPreview (g);
    drawPeaks (g);
    drawRest (g);

    // Handles

    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < maxBands; ++i)
        {
            if (processor.value (i, EqProcessor::on) < 0.5f || (i == scene.selected) != (pass == 1)) continue;
            const auto at = handle (i);
            const bool chosenOne = i == scene.selected, over = i == scene.hovered, lit = processor.band (i).on, joined = scene.group[(size_t) i];
            const auto tint = lit ? Skin::glass (i) : Colour (0xff5b5f7c);
            const float grown = scene.born[(size_t) i] && ! ink.empty() ? melted() : 1.0f, r = (chosenOne ? 13.0f : over ? 12.0f : 10.5f) * grown;
            if (grown < 0.05f) continue;
            if (chosenOne || over)
            {
                g.setGradientFill (juce::ColourGradient (tint.withAlpha (0.5f * grown), at.x, at.y, tint.withAlpha (0.0f), at.x + 32, at.y, true));
                g.fillEllipse (juce::Rectangle<float> (64, 64).withCentre (at));
            }
            const auto pane = Skin::lozenge (at, r);
            g.setGradientFill (juce::ColourGradient (tint.brighter (0.45f), at.x, at.y - r, tint.darker (0.12f), at.x, at.y + r, false));
            g.fillPath (pane);
            g.setColour (joined ? Skin::ivory : Skin::night.withAlpha (0.85f));
            g.strokePath (pane, juce::PathStrokeType (joined ? 2.0f : 1.5f));
            if (grown < 0.75f) continue;
            g.setColour (Skin::night);
            g.setFont (Skin::font (11.5f, Skin::bold));
            g.drawText (juce::String (i + 1), juce::Rectangle<float> (26, 16).withCentre (at), juce::Justification::centred);
            if (const int where = (int) processor.value (i, EqProcessor::place); where > 0 && ! processor.mono())
            {
                static const char* const letters[] { "", "L", "R", "M", "S" };
                g.setColour (Skin::ivory);
                g.setFont (Skin::font (11, Skin::bold));
                g.drawText (letters[where], juce::Rectangle<float> (14, 12).withCentre ({ at.x + r + 5, at.y + r - 1 }), juce::Justification::centred);
            }
            if (const int where = processor.group (i); where > 0)
            {
                g.setColour (Skin::ivory);
                g.setFont (Skin::font (10.5f, Skin::bold));
                g.drawText (Speakers::groupName (where), juce::Rectangle<float> (70, 12).withCentre ({ at.x, at.y + r + 8 }), juce::Justification::centred);
            }
        }
    if (scene.smart.on) drawSmart (g, false);
    drawRange (g);
    if (scene.keys) drawKeys (g, false);
    drawInk (g);
    if (scene.pointer.x >= 0)
    {
        const double hz = toHz (scene.pointer.x);
        const auto& f = processor.parameter (0, EqProcessor::frequency);
        const auto text = f.getText (f.convertTo0to1 ((float) juce::jlimit (10.0, 30000.0, hz)), 0) + "   " + noteName (hz);
        const float wide = juce::GlyphArrangement::getStringWidth (Skin::font (12), text) + 18;
        const auto box = juce::Rectangle<float> (wide, 20).withCentre ({ juce::jlimit (wide / 2 + 4, w - wide / 2 - 4, scene.pointer.x), scene.keys ? foot() - 12 : h - 15 });
        g.setColour (Skin::panel.withAlpha (0.96f));
        g.fillRoundedRectangle (box, 6);
        g.setColour (Skin::ivory);
        g.setFont (Skin::font (12));
        g.drawText (text, box, juce::Justification::centred);
    }
    if (! scene.lasso.isEmpty())
    {
        g.setColour (Skin::ivory.withAlpha (0.06f));
        g.fillRect (scene.lasso);
        g.setColour (Skin::ivory.withAlpha (0.4f));
        g.drawRect (scene.lasso, 1);
    }
    if (scene.ghost >= 0 && scene.dragged < 0 && scene.lasso.isEmpty())
    {
        const auto near = linesAt (scene.ghost);
        auto at = juce::Point<float> (scene.ghost, near.front().second);
        for (const auto& [where, y] : near)
            if (where == scene.line) at.y = y;
        g.setGradientFill (juce::ColourGradient (Skin::ivory.withAlpha (0.35f), at.x, at.y, Skin::ivory.withAlpha (0.0f), at.x + 26, at.y, true));
        g.fillEllipse (juce::Rectangle<float> (52, 52).withCentre (at));
        g.setColour (Skin::night);
        g.fillPath (Skin::lozenge (at, 9));
        g.setColour (Skin::ivory);
        g.strokePath (Skin::lozenge (at, 9), juce::PathStrokeType (1.8f));
        g.fillRect (juce::Rectangle<float> (7, 1.4f).withCentre (at));
        g.fillRect (juce::Rectangle<float> (1.4f, 7).withCentre (at));
    }
    drawPanel (g);
}
