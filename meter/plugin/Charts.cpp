#include "Report.h"

using openwork::Listen;

namespace
{
double stepFor (double seconds)
{
    for (double s : { 1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 1200, 1800, 3600 }) if (seconds / s <= 9) return s;
    return 7200;
}

double lane (const Piece& p) { return p.labels.size() > 2 ? 24 : 52; }
double under (const Piece& p) { return 8 + lane (p) * juce::jmax (1, p.labels.size()) + 20; }

double height (double v, double from, double to) { return from + (to - from) * (charts::top - juce::jlimit (charts::bottom, charts::top, v)) / (charts::top - charts::bottom); }
}

double charts::courseFoot (const Piece& p) { return under (p) + 264; }
double charts::courseHeight (const Piece& p) { return courseFoot (p) + 26; }

Key charts::course (Sheet& s, const Piece& p, const Paperwork& r)
{
    const auto& t = p.trip;
    const double length = juce::jmax (0.1, p.seconds), from = under (p), to = courseFoot (p), each = lane (p), side = right + 12, edge = 952;
    const auto x = [&] (double seconds) { return left + (right - left) * juce::jlimit (0.0, 1.0, seconds / length); };
    const auto y = [&] (double v) { return height (v, from, to); };
    const auto& z = r.zone;

    for (double at = 0, step = stepFor (length); at <= length; at += step)
    {
        s.line (x (at), 8, x (at), from - 20, Ink::line);
        s.line (x (at), from, x (at), to, Ink::line);
        if (at == 0 || x (at) < right - 26) s.words (x (at), to + 20, clockTime (at), Ink::soft, at == 0 ? Sheet::left : Sheet::middle);
    }
    for (int c = 0; c < p.labels.size(); ++c)
    {
        const double middle = 8 + each * (c + 0.5), half = each * 0.46;
        s.words (left - 12, middle + 4.5, p.labels[c], Ink::soft, Sheet::right, each < 40 ? 11 : 13);
        Sheet::Points shape;
        for (size_t i = 0; i < t.columns.size(); ++i) shape.emplace_back (x (((double) i + 0.5) * t.each), middle - half * juce::jlimit (0.0, 1.0, (double) t.columns[i].reach[(size_t) c].second) - 0.3);
        for (size_t i = t.columns.size(); i-- > 0;) shape.emplace_back (x (((double) i + 0.5) * t.each), middle + half * juce::jlimit (0.0, 1.0, (double) -t.columns[i].reach[(size_t) c].first) + 0.3);
        if (shape.size() > 3) s.shape (shape, Ink::wave);
    }
    for (int v = -12; v >= (int) bottom; v -= 6)
    {
        s.line (left, y (v), right, y (v), Ink::line);
        s.line (side, y (v), edge, y (v), Ink::line);
        s.words (left - 12, y (v) + 4.5, decimal (v, 0), Ink::soft, Sheet::right);
    }
    s.words (left - 12, from + 4, "LUFS", Ink::soft, Sheet::right, 11);

    const bool shades = z.any && (z.chosen() || r.compares);
    if (shades)
    {
        s.view (! z.chosen());
        for (const auto& [a, b] : { std::pair { left, right }, { side, edge } }) s.box (a, y (z.high), b - a, y (z.low) - y (z.high), Ink::goal, 0.14);
        s.view (false);
    }
    Sheet::Points quick, slow;
    for (size_t i = 0; i < t.columns.size(); ++i)
    {
        const double at = ((double) i + 1) * t.each;
        if (at >= 0.4) quick.emplace_back (x (at), y (t.columns[i].momentary));
        if (at >= 3) slow.emplace_back (x (at), y (t.columns[i].recent));
    }
    if (quick.size() > 1) s.path (quick, Ink::momentary, 1.3);
    if (slow.size() > 1) s.path (slow, Ink::recent, 2.4);
    if (p.whole > -70) for (const auto& [a, b] : { std::pair { left, right }, { side, edge } }) s.line (a, y (p.whole), b, y (p.whole), Ink::ink, 1.5, true);

    std::array<int, 24> often {};
    int most = 1;
    for (int i = 0; i < openwork::Dynamics::levels; ++i)
        if (const int k = (int) std::floor ((openwork::Dynamics::loudnessOf (i) - bottom) / 2); k >= 0 && k < (int) often.size()) most = juce::jmax (most, often[(size_t) k] += p.often[(size_t) i]);
    for (size_t k = 0; k < often.size(); ++k)
        if (often[k] > 0) s.box (side, y (bottom + 2 * (double) k + 2) + 1, juce::jmax (2.0, (edge - side) * often[k] / most), y (bottom) - y (bottom + 2) - 2, Ink::recent, 0.8, 2);
    s.words (side, to + 20, "How often");
    if (p.range > 0)
    {
        const double at = edge + 24;
        s.line (at, y (p.high), at, y (p.low), Ink::soft, 2);
        for (float v : { p.high, p.low }) s.line (at - 5, y (v), at + 5, y (v), Ink::soft, 2);
        s.words (at, to + 20, "LRA", Ink::soft, Sheet::middle);
    }
    Key key { { Mark::stroke, Ink::recent, "Short-term" }, { Mark::thin, Ink::momentary, "Momentary" }, { Mark::dash, Ink::ink, "Integrated" } };
    if (shades) key.push_back ({ Mark::area, Ink::goal, z.chosen() ? "Goal" : r.usual(), ! z.chosen() });
    if (p.peak > -70 && ! t.columns.empty())
    {
        const int c = juce::jmax (0, p.labels.indexOf (p.loudest));
        const auto k = (size_t) juce::jlimit (0, (int) t.columns.size() - 1, (int) (t.peakAt / t.each));
        int where = c;
        double top = 0;
        if (p.loudest.isEmpty())
            for (int i = 0; i < p.labels.size(); ++i)
                if (const double v = juce::jmax (-t.columns[k].reach[(size_t) i].first, t.columns[k].reach[(size_t) i].second); v > top) { top = v; where = i; }
        s.dot (x (((double) k + 0.5) * t.each), 8 + each * where + 4, 4.5, Ink::ink);
        key.push_back ({ Mark::spot, Ink::ink, "Highest peak" });
    }
    return key;
}

double charts::overviewHeight (int pieces) { return 30.0 * pieces + 40; }

Key charts::overview (Sheet& s, const Paperwork& r, size_t from, size_t to)
{
    double low = 0, high = -70;
    for (const auto& p : r.pieces)
    {
        if (p.whole <= -70) continue;
        low = juce::jmin (low, (double) (p.low > -70 ? p.low : p.whole), (double) p.whole);
        high = juce::jmax (high, (double) p.recent, (double) p.whole);
    }
    const auto& z = r.zone;
    const bool shades = z.any && (z.chosen() || r.compares);
    if (shades) { low = juce::jmin (low, (double) z.low); high = juce::jmax (high, (double) z.high); }
    low = 3 * std::floor (juce::jmax (-60.0, low - 0.5) / 3);
    high = juce::jmax (low + 6, 3 * std::ceil ((high + 0.5) / 3));
    const double step = high - low > 30 ? 6 : 3, foot = 30.0 * (double) (to - from) + 8;
    const auto x = [&] (double v) { return 330 + 590 * (juce::jlimit (low, high, v) - low) / (high - low); };
    if (shades)
    {
        s.view (! z.chosen());
        s.box (x (z.low), 0, x (z.high) - x (z.low), foot, Ink::goal, 0.14);
        s.view (false);
    }
    for (double v = low; v <= high + 0.1; v += step)
    {
        s.line (x (v), 0, x (v), foot, Ink::line);
        s.words (x (v), foot + 20, decimal (v, 0), Ink::soft, Sheet::middle);
    }
    const float all = r.together();
    if (all > -70) s.line (x (all), 0, x (all), foot, Ink::soft, 1.5, true);
    for (size_t i = from; i < to; ++i)
    {
        const auto& p = r.pieces[i];
        const double y = 30.0 * (double) (i - from) + 20;
        s.words (0, y + 5, p.name.length() > 38 ? p.name.substring (0, 36).trimEnd() + "..." : p.name, Ink::ink, Sheet::left, 14);
        if (p.whole <= -70) continue;
        if (p.low > -70 && p.recent > -70) s.box (x (p.low), y - 2, juce::jmax (4.0, x (p.recent) - x (p.low)), 4, Ink::recent, 0.4, 2);
        s.dot (x (p.whole), y, 7, Ink::recent);
        s.words (1000, y + 5, decimal (p.whole), Ink::ink, Sheet::right, 14);
    }
    Key key { { Mark::spot, Ink::recent, "Integrated" }, { Mark::pale, Ink::recent, "From the quiet end of the range to the loudest short-term moment" }, { Mark::dash, Ink::soft, "All together" } };
    if (shades) key.push_back ({ Mark::area, Ink::goal, z.chosen() ? "Goal" : r.usual(), ! z.chosen() });
    return key;
}

Key charts::balance (Sheet& s, const Piece& p, const Paperwork& r)
{
    const auto& curve = p.picture.average;
    const double top = *std::max_element (curve.begin(), curve.end()), shift = openwork::eq::offset (curve, r.target, 100, 8000) - top;
    const auto x = [] (double hz) { return left + (1000 - left) * std::log (hz / 20) / std::log (1000.0); };
    const auto y = [] (double v) { return 10 + 250 * (6 - juce::jlimit (-60.0, 6.0, v)) / 66; };
    for (int v = 0; v >= -60; v -= 12)
    {
        s.line (left, y (v), 1000, y (v), Ink::line);
        s.words (left - 12, y (v) + 4.5, decimal (v, 0), Ink::soft, Sheet::right);
    }
    for (int hz : { 50, 100, 200, 500, 1000, 2000, 5000, 10000 })
    {
        s.line (x (hz), 10, x (hz), 260, Ink::line);
        s.words (x (hz), 280, hz < 1000 ? juce::String (hz) : juce::String (hz / 1000) + " k", Ink::soft, Sheet::middle);
    }
    Key key { { Mark::stroke, Ink::recent, "Average level, dB under the loudest frequency" } };
    if (r.compares)
    {
        s.view (true);
        Sheet::Points shape;
        for (size_t i = 0; i < curve.size(); ++i) shape.emplace_back (x (Listen::hertz ((int) i)), y (r.target.level[i] + r.target.spread[i] + shift));
        for (size_t i = curve.size(); i-- > 0;) shape.emplace_back (x (Listen::hertz ((int) i)), y (r.target.level[i] - r.target.spread[i] + shift));
        s.shape (shape, Ink::goal, 0.16);
        s.view (false);
        key.push_back ({ Mark::area, Ink::goal, r.zone.alike ? "Like your recordings" : "Usual for " + r.tone, true });
    }
    Sheet::Points line;
    for (size_t i = 0; i < curve.size(); ++i) line.emplace_back (x (Listen::hertz ((int) i)), y (curve[i] - top));
    s.path (line, Ink::recent, 2.4);
    return key;
}
