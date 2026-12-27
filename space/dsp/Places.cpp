#include "Places.h"

namespace openwork::space
{
static constexpr double degree = std::numbers::pi / 180;

const char* name (int f)
{
    static const char* const all[] { "Mono", "Stereo", "3.0", "4.0", "5.0", "5.1", "7.0", "7.1", "5.1.2", "5.1.4", "7.1.2", "7.1.4", "7.1.6", "9.1.4", "9.1.6",
        "LRS", "LCRS", "5.0", "6.0", "6.1", "6.0", "6.1", "7.0", "7.1", "5.0.2", "5.0.4", "7.0.2", "7.0.4", "7.0.6", "9.0.4", "9.0.6" };
    return all[f];
}

const Layout& layout (int f)
{
    static const auto all = []
    {
        const auto two = [] (double a, double h, Row r) { return Layout { { a, h, r }, { -a, h, r } }; };
        const auto join = [] (std::initializer_list<Layout> parts) { Layout l; for (const auto& p : parts) l.insert (l.end(), p.begin(), p.end()); return l; };
        const Layout f2 = two (30, 0, front), c { { 0, 0, centre } }, sub { { 0, 0, lfe } }, s110 = two (110, 0, sides), s90 = two (90, 0, sides), back = two (145, 0, rear), behind { { 180, 0, rear } }, inner = two (15, 0, front), w = two (60, 0, wide);
        const Layout t1 = two (40, 45, tops), t2 = two (90, 50, tops), t3 = two (140, 45, tops);
        return std::array<Layout, known> { Layout { { 0, 0, front } }, f2, join ({ f2, c }), join ({ f2, s110 }), join ({ f2, c, s110 }), join ({ f2, c, sub, s110 }), join ({ f2, c, s90, back }), join ({ f2, c, sub, s90, back }),
            join ({ f2, c, sub, s110, t2 }), join ({ f2, c, sub, s110, t1, t3 }), join ({ f2, c, sub, s90, back, t2 }), join ({ f2, c, sub, s90, back, t1, t3 }), join ({ f2, c, sub, s90, back, t1, t2, t3 }),
            join ({ f2, c, sub, s90, back, w, t1, t3 }), join ({ f2, c, sub, s90, back, w, t1, t2, t3 }),
            join ({ f2, behind }), join ({ f2, c, behind }), join ({ f2, c, back }), join ({ f2, c, s110, behind }), join ({ f2, c, sub, s110, behind }), join ({ f2, s110, s90 }), join ({ f2, sub, s110, s90 }), join ({ f2, c, s110, inner }), join ({ f2, c, sub, s110, inner }),
            join ({ f2, c, s110, t2 }), join ({ f2, c, s110, t1, t3 }), join ({ f2, c, s90, back, t2 }), join ({ f2, c, s90, back, t1, t3 }), join ({ f2, c, s90, back, t1, t2, t3 }), join ({ f2, c, s90, back, w, t1, t3 }), join ({ f2, c, s90, back, w, t1, t2, t3 }) };
    }();
    return all[(size_t) f];
}

bool holds (const Layout& l, Row r) { return std::any_of (l.begin(), l.end(), [r] (const Place& p) { return p.row == r; }); }

static double turned (double a) { a = std::fmod (a, 360); return a < 0 ? a + 360 : a; }

static bool ring (const Layout& l, bool above, double azimuth, double share, Gains& out)
{
    struct Stand { double at; size_t index; };
    std::array<Stand, most> all {};
    size_t count = 0;
    for (size_t i = 0; i < l.size(); ++i)
        if (l[i].row != lfe && (l[i].height > 20) == above && l[i].height < 80) all[count++] = { turned (l[i].azimuth), i };
    if (count == 0) return false;
    if (count == 1) { out[all[0].index] += share * share; return true; }
    std::sort (all.begin(), all.begin() + (std::ptrdiff_t) count, [] (const Stand& a, const Stand& b) { return a.at < b.at; });
    const double here = turned (azimuth);
    for (size_t i = 0; i < count; ++i)
    {
        const auto &a = all[i], &b = all[(i + 1) % count];
        const double gap = turned (b.at - a.at) == 0 ? 360 : turned (b.at - a.at), in = turned (here - a.at);
        if (in > gap) continue;
        double t = in / gap;
        if (gap > 100) t = std::clamp ((in - gap / 2) / 60 + 0.5, 0.0, 1.0);
        const double angle = t * std::numbers::pi / 2, x = std::cos (angle) * share, y = std::sin (angle) * share;
        out[a.index] += x * x;
        out[b.index] += y * y;
        return true;
    }
    return true;
}

static void add (const Layout& l, double azimuth, double height, double power, Gains& out)
{
    const double share = std::sqrt (power), up = std::clamp (height / 45, 0.0, 1.0);
    const bool high = holds (l, tops);
    if (! high || up <= 0) { ring (l, false, azimuth, share, out); return; }
    if (height > 46)
    {
        const double over = std::clamp ((height - 45) / 45, 0.0, 1.0);
        size_t count = 0;
        for (const auto& p : l) count += p.row == tops;
        for (size_t i = 0; i < l.size(); ++i) if (l[i].row == tops) out[i] += power * over / (double) count;
        ring (l, true, azimuth, share * std::sqrt (1 - over), out);
        return;
    }
    ring (l, true, azimuth, share * std::sin (up * std::numbers::pi / 2), out);
    if (up < 1) ring (l, false, azimuth, share * std::cos (up * std::numbers::pi / 2), out);
}

// A wide sound: every loudspeaker gets more the nearer it is, by one formula

Gains towards (const Layout& l, double azimuth, double height, double size)
{
    Gains g {};
    add (l, azimuth, height, 1, g);
    if (size > 0)
    {
        const double wide = (10 + 170 * size) * degree, a = azimuth * degree, h = height * degree;
        double sum = 0;
        Gains near {};
        for (size_t i = 0; i < l.size(); ++i)
        {
            if (l[i].row == lfe) continue;
            const double b = l[i].azimuth * degree, k = l[i].height * degree;
            const double far = std::acos (std::clamp (std::sin (h) * std::sin (k) + std::cos (h) * std::cos (k) * std::cos (a - b), -1.0, 1.0));
            near[i] = std::exp (-2 * far * far / (wide * wide));
            sum += near[i];
        }
        const double blur = std::min (1.0, 4 * size);
        for (size_t i = 0; i < l.size(); ++i) g[i] = (1 - blur) * g[i] + (sum > 0 ? blur * near[i] / sum : 0);
    }
    double sum = 0;
    for (double v : g) sum += v;
    for (double& v : g) v = sum > 0 ? std::sqrt (v / sum) : 0;
    return g;
}

Gains folded (const Layout& to, const Place& from, const Fold& fold)
{
    Gains g {};
    const auto level = [] (double db) { return db < -100 ? 0 : std::pow (10, db / 20); };
    if (from.row == lfe)
    {
        for (size_t i = 0; i < to.size(); ++i) if (to[i].row == lfe) { g[i] = 1; return g; }
        for (size_t i = 0; i < to.size(); ++i) if (to[i].row == front || (to.size() == 1)) g[i] = level (fold.bass);
        return g;
    }
    for (size_t i = 0; i < to.size(); ++i)
        if (to[i].row == from.row && std::abs (to[i].azimuth - from.azimuth) < 1 && std::abs (to[i].height - from.height) < 12) { g[i] = 1; return g; }
    if (to.size() == 1)
    {
        const auto two = folded (layout (stereo), from, fold);
        g[0] = (two[0] + two[1]) / 2;
        return g;
    }
    double azimuth = from.azimuth, height = from.height, gain = 1;
    const bool around = holds (to, sides) || holds (to, rear);
    if (from.row == tops && ! holds (to, tops)) { gain *= level (fold.above); height = 0; }
    if (! around && (from.row == sides || from.row == rear || (from.row == tops && std::abs (azimuth) > 60))) gain *= level (fold.around);
    if (from.row == centre && ! holds (to, centre)) { g = towards (to, 0, 0); for (double& v : g) v *= level (fold.centre) * std::numbers::sqrt2; return g; }
    if ((from.row == sides || from.row == rear || (from.row == tops && height == 0)) && around && std::abs (azimuth) > 60 && std::abs (azimuth) < 179)
    {
        double near = 1e9;
        size_t best = 0;
        for (size_t i = 0; i < to.size(); ++i)
            if ((to[i].row == sides || to[i].row == rear) && to[i].azimuth * azimuth > 0)
                if (const double far = std::abs (to[i].azimuth - azimuth); far < near) { near = far; best = i; }
        if (near < 1e8) { g[best] = gain; return g; }
    }
    if (from.row == tops && height == 0 && std::abs (azimuth) < 60) azimuth = std::clamp (azimuth, -30.0, 30.0);
    g = towards (to, azimuth, height);
    for (double& v : g) v *= gain;
    return g;
}
}
