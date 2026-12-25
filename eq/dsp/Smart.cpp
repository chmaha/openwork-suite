#include "Smart.h"
#include "Fit.h"

namespace openwork::eq
{
// Targets

Target line (double slope)
{
    Target t;
    for (int i = 0; i < Listen::points; ++i)
    {
        t.level[(size_t) i] = (float) (slope * std::log2 (Listen::hertz (i) / 1000));
        t.spread[(size_t) i] = 1.5f;
    }
    return t;
}

Target like (const Style& s)
{
    Target t;
    for (int i = 0; i < Listen::points; ++i)
    {
        const double at = std::log2 (Listen::hertz (i));
        size_t k = 1;
        while (k < styleHertz.size() - 1 && std::log2 (styleHertz[k]) < at) ++k;
        const double a = std::log2 (styleHertz[k - 1]), b = std::log2 (styleHertz[k]), x = (at - a) / (b - a);
        const auto before = k > 1 ? k - 2 : 0, after = std::min (k + 1, styleHertz.size() - 1);
        const double p = s.level[k - 1], q = s.level[k], in = (q - s.level[before]) / 2, out = (s.level[after] - p) / 2;
        const double inside = p + x * (in + x * (3 * (q - p) - 2 * in - out + x * (2 * (p - q) + in + out)));
        t.level[(size_t) i] = (float) (x < 0 || x > 1 ? p + (q - p) * x : inside);
        t.spread[(size_t) i] = (float) std::max (1.5, s.spread[k - 1] + (s.spread[k] - s.spread[k - 1]) * std::clamp (x, 0.0, 1.0));
    }
    return t;
}

Target average (const std::vector<Listen::Curve>& all)
{
    Target t;
    if (all.empty()) return t;
    std::vector<double> means;
    for (const auto& c : all)
    {
        double sum = 0;
        for (int i = 34; i < 112; ++i) sum += c[(size_t) i] / 78.0;
        means.push_back (sum);
    }
    for (size_t i = 0; i < (size_t) Listen::points; ++i)
    {
        double sum = 0, square = 0;
        for (size_t k = 0; k < all.size(); ++k)
        {
            const double x = all[k][i] - means[k];
            sum += x;
            square += x * x;
        }
        const double n = (double) all.size(), mean = sum / n;
        t.level[i] = (float) mean;
        t.spread[i] = (float) std::max (1.5, all.size() < 2 ? 1.5 : std::sqrt (std::max (0.0, square - n * mean * mean) / (n - 1)));
    }
    return t;
}

double offset (const Listen::Curve& heard, const Target& t, double low, double high)
{
    std::vector<std::pair<double, double>> apart;
    double weight = 0, passed = 0;
    for (int i = 0; i < Listen::points; ++i)
    {
        if (Listen::hertz (i) < low || Listen::hertz (i) > high) continue;
        apart.push_back ({ heard[(size_t) i] - t.level[(size_t) i], 1 / (double) t.spread[(size_t) i] });
        weight += apart.back().second;
    }
    std::sort (apart.begin(), apart.end());
    for (const auto& [by, w] : apart)
        if ((passed += w) >= weight / 2) return by;
    return 0;
}

// Match

static Listen::Curve broad (const Listen::Curve& c)
{
    Listen::Curve calm, out;
    for (int i = 0; i < Listen::points; ++i)
    {
        std::array<float, 9> near;
        const int reach = std::min ({ 4, i, Listen::points - 1 - i });
        std::copy (c.begin() + i - reach, c.begin() + i + reach + 1, near.begin());
        std::nth_element (near.begin(), near.begin() + reach, near.begin() + 2 * reach + 1);
        calm[(size_t) i] = near[(size_t) reach];
    }
    for (int i = 0; i < Listen::points; ++i)
    {
        const int reach = std::min ({ 2, i, Listen::points - 1 - i });
        float sum = 0;
        for (int k = i - reach; k <= i + reach; ++k) sum += calm[(size_t) k] / (float) (2 * reach + 1);
        out[(size_t) i] = sum;
    }
    return out;
}

std::vector<Band> match (const Listen::Curve& heard, const Target& t, const Wish& w, const std::vector<Band>& present, double rate)
{
    Goal g;
    g.rate = std::max (44100.0, rate);
    g.most = w.most;
    g.close = w.gentle ? 0.9 : 0.4;
    for (int i = 0; i < Listen::points; ++i) g.hz.push_back (Listen::hertz (i));
    const auto own = levels (present, g.hz, g.rate);
    auto now = broad (heard);
    for (size_t i = 0; i < now.size(); ++i) now[i] += (float) own[i];
    const double shift = offset (now, t, w.low, w.high);
    for (size_t i = 0; i < now.size(); ++i)
    {
        const double d = t.level[i] + shift - now[i], room = w.gentle ? t.spread[i] : 0;
        const bool inside = g.hz[i] >= w.low && g.hz[i] <= w.high && g.hz[i] < rate * 0.45;
        const double away = g.hz[i] < w.low ? std::log2 (w.low / g.hz[i]) : std::log2 (g.hz[i] / w.high);
        g.db.push_back (inside ? std::clamp (std::copysign (std::max (0.0, std::abs (d) - room), d) * w.amount, -15.0, 15.0) : 0);
        g.weight.push_back (inside ? 1 : away < 1.2 ? 0 : 0.2);
    }
    const auto hold = [&] (bool low)
    {
        const int step = low ? -1 : 1;
        int i = low ? 0 : Listen::points - 1;
        while (i >= 0 && i < Listen::points && g.weight[(size_t) i] < 1) i -= step;
        if (i < 0 || i >= Listen::points) return;
        for (int k = i + step; k >= 0 && k < Listen::points; k += step) { g.db[(size_t) k] = g.db[(size_t) i]; g.weight[(size_t) k] = 0.5; }
    };
    if (w.low <= 60) hold (true);
    if (w.high >= 12000) hold (false);
    g.cuts = false;
    g.tallest = 15;
    for (auto* line : { &g.hz, &g.db, &g.weight })
    {
        for (size_t i = 0; 2 * i < line->size(); ++i) (*line)[i] = (*line)[2 * i];
        line->resize ((line->size() + 1) / 2);
    }
    auto bands = fit (g);
    std::erase_if (bands, [] (const Band& b) { return std::abs (b.gain) < 0.2; });
    if (w.moving)
        for (auto& b : bands)
        {
            b.range = b.gain < 0 ? b.gain : -b.gain;
            b.gain = std::max (0.0, b.gain);
            b.automatic = true;
        }
    return bands;
}

// Width

bool hasSides (const Listen::Curve& width) { return *std::max_element (width.begin() + 34, width.begin() + 130) > -45; }

std::vector<Band> widen (const Listen::Curve& width, const Listen::Curve& heard, const Target& t, double amount, const std::vector<Band>& present, double rate)
{
    if (! t.wide || ! hasSides (width)) return {};
    Goal g;
    g.rate = std::max (44100.0, rate);
    g.most = 4;
    g.close = 0.6;
    g.cuts = false;
    g.tallest = 9;
    for (int i = 0; i < Listen::points; i += 2) g.hz.push_back (Listen::hertz (i));
    std::array<std::vector<Band>, 2> own;
    for (const auto& b : present)
        if (b.on && (b.place == Place::mid || b.place == Place::side)) own[b.place == Place::side].push_back (b);
    const auto middle = levels (own[0], g.hz, g.rate), sides = levels (own[1], g.hz, g.rate);
    const auto mine = broad (width), goal = broad (t.width);
    const float top = *std::max_element (heard.begin(), heard.end());
    std::vector<double> wanted (g.hz.size()), sure (g.hz.size());
    for (size_t k = 0; k < g.hz.size(); ++k)
    {
        const size_t i = 2 * k;
        const double now = mine[i] + sides[k] - middle[k], d = goal[i] - now;
        wanted[k] = std::clamp (now < -35 ? std::min (0.0, d) : d, -9.0, 9.0);
        sure[k] = heard[i] > top - 50 && g.hz[k] > 40 && g.hz[k] < std::min (16000.0, rate * 0.45) ? 1 : 0;
    }
    for (size_t k = 0; k < g.hz.size(); ++k)
    {
        double sum = 0, weight = 1e-9;
        for (size_t j = 0; j < g.hz.size(); ++j)
        {
            const double away = std::log2 (g.hz[j] / g.hz[k]), w = sure[j] * std::exp (-0.5 * std::pow (away / 0.4, 2)) + 1e-6 * sure[j] / (1 + away * away);
            sum += w * wanted[j];
            weight += w;
        }
        g.db.push_back (sum / weight * std::clamp (amount, 0.0, 1.0));
        g.weight.push_back (sure[k] > 0 ? 1 : 0.3);
    }
    auto bands = fit (g);
    std::erase_if (bands, [] (const Band& b) { return std::abs (b.gain) < 0.3; });
    for (auto& b : bands) b.place = Place::side;
    return bands;
}

// Resonances

std::vector<Ring> rings (const Listen& l, int most)
{
    std::vector<Ring> found;
    if (! l.ready()) return found;
    const int n = l.bins(), last = std::min (n - 2, (int) (14000 / l.spacing()));
    std::vector<double> level ((size_t) n), fine ((size_t) n);
    for (int i = 0; i < n; ++i) level[(size_t) i] = std::pow (10, l.levelAt (i) / 10);
    std::vector<double> sums ((size_t) n + 1, 0);
    for (int i = 0; i < n; ++i) sums[(size_t) i + 1] = sums[(size_t) i] + level[(size_t) i];
    const auto mean = [&] (int a, int b) { a = std::clamp (a, 1, n - 1); b = std::clamp (b, a + 1, n); return (sums[(size_t) b] - sums[(size_t) a]) / (b - a); };
    double top = 0;
    for (int i = 1; i < last; ++i)
    {
        const int r = std::max (0, i / 240);
        fine[(size_t) i] = mean (i - r, i + r + 1);
        top = std::max (top, fine[(size_t) i] * i);
    }
    struct Peak { int at; double over, wide, steady; };
    std::vector<Peak> peaks;
    for (int i = (int) (60 / l.spacing()); i < last; ++i)
    {
        const int near = std::max (2, i / 40), far = std::max (8, i / 5), gap = std::max (4, i / 14);
        if (*std::max_element (fine.begin() + std::max (1, i - near), fine.begin() + std::min (last, i + near + 1)) > fine[(size_t) i]) continue;
        const double around = std::sqrt (mean (i - far, i - gap) * mean (i + gap, i + far)), over = 10 * std::log10 (fine[(size_t) i] / (around + 1e-20));
        if (over < 4.5 || fine[(size_t) i] * i < top * 1e-5) continue;
        const double half = around + (fine[(size_t) i] - around) / 2;
        const auto holds = [&] (int k) { return k > 1 && k < last && fine[(size_t) k] > half; };
        int a = i, b = i;
        while (holds (a) || holds (a - 1) || holds (a - 2)) --a;
        while (holds (b) || holds (b + 1) || holds (b + 2)) ++b;
        const double wide = std::max (1, b - a - 1);
        if (wide > i / 4.0) continue;
        double steady = 0;
        for (int k = std::max (1, i - (int) wide / 2); k <= i + (int) wide / 2; ++k) steady = std::max (steady, l.steadiness (k));
        if (steady < 0.45) continue;
        peaks.push_back ({ i, over, wide, steady });
    }
    const auto thin = [] (const Peak& p) { return p.wide <= 4 || p.wide < p.at * 0.016; };
    const auto overtone = [&] (const Peak& p)
    {
        return std::any_of (peaks.begin(), peaks.end(), [&] (const Peak& o)
        {
            const double r = std::max (o.at, p.at) / (double) std::min (o.at, p.at);
            return std::abs (r / 2 - 1) < 0.008 || std::abs (r / 3 - 1) < 0.008;
        });
    };
    for (const auto& p : peaks) found.push_back ({ p.at * l.spacing(), std::clamp (p.at / p.wide, 4.0, 30.0), p.over, thin (p) || overtone (p) });
    std::sort (found.begin(), found.end(), [] (const Ring& a, const Ring& b) { return a.note != b.note ? b.note : a.over > b.over; });
    if ((int) found.size() > most) found.resize ((size_t) most);
    std::sort (found.begin(), found.end(), [] (const Ring& a, const Ring& b) { return a.hz < b.hz; });
    return found;
}

Band still (const Ring& r, bool onlyWhileRinging)
{
    Band b;
    b.on = true;
    b.frequency = r.hz;
    b.q = r.q;
    const double by = -std::clamp (r.over * 0.7, 2.0, 12.0);
    (onlyWhileRinging ? b.range : b.gain) = by;
    b.automatic = onlyWhileRinging;
    return b;
}

// Low and high cut

Ends ends (const Listen::Curve& c)
{
    Ends e;
    std::vector<float> middle (c.begin() + 34, c.begin() + 112);
    std::nth_element (middle.begin(), middle.begin() + 39, middle.end());
    const double usual = middle[39];
    int low = 0, high = 134;
    while (low < 60 && c[(size_t) low] < usual - 30) ++low;
    const auto over = [&] (int i) { return c[(size_t) i] - *std::max_element (c.begin() + i + 8, c.end()) > 18 && c[(size_t) i + 8] < usual - 40; };
    while (high < Listen::points - 8 && ! over (high)) ++high;
    if (low > 5 && low < 60) e.low = std::max (20.0, Listen::hertz (low) * 0.8);
    if (high < Listen::points - 8) e.high = std::min (20000.0, Listen::hertz (high) * 1.12);
    return e;
}

Band edge (bool low, double hz)
{
    Band b;
    b.on = true;
    b.shape = low ? Shape::lowCut : Shape::highCut;
    b.order = 3;
    b.frequency = hz;
    return b;
}
}
