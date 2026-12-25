#include "Bands.h"

namespace openwork::limiter
{
void Bands::prepare (double r)
{
    rate = r;
    half = (int) std::ceil (4 * 0.18739 * rate / 1000);
    glide = 1 - std::exp (-1 / (0.02 * rate));
    for (auto& b : bass) for (auto& e : b) e.prepare (rate);
    for (auto& e : edges) e.now.assign ((size_t) (2 * half + 1), 0);
    for (auto& e : edges) e.target = e.now;
    for (auto& l : limits) l.prepare (rate);
    const int room = Peaks::delay + limits[0].longest() + 1;
    for (size_t c = 0; c < channels; ++c)
    {
        for (auto* l : { &line[c], &beside[c] }) l->assign ((size_t) (split() + half + Peaks::delay + 1), 0);
        for (auto& p : parts[c]) p.assign ((size_t) room, 0);
    }
    hertz.fill (0);
    set ({});
    reset();
}

void Bands::reset()
{
    for (auto& b : bass) for (auto& e : b) e.reset();
    for (auto& e : edges) { e.now = e.target; e.moving = false; }
    for (auto& l : limits) l.reset();
    for (auto& p : peaks) p.reset();
    for (size_t c = 0; c < channels; ++c)
    {
        for (auto* l : { &line[c], &beside[c] }) std::fill (l->begin(), l->end(), 0);
        for (auto& p : parts[c]) std::fill (p.begin(), p.end(), 0);
    }
    lowest.fill (1);
    sides.fill (1);
    share = wanted;
    head = spot = 0;
}

void Bands::set (const Settings& s)
{
    wanted = std::clamp (s.share, 0.0, 1.0);
    ceiling = std::pow (10, s.ceiling / 20);
    apart = s.apart;
    cap = 1.25 + 0.75 * std::min (1.0, std::abs (s.focus));
    for (size_t k = 0; k < count; ++k) weights[k] = std::pow (8, std::clamp (s.focus, -1.0, 1.0) * (k == 2 || k == 3 ? -0.5 : 0.5));
    auto inner = s;
    if (apart) inner.linkFast = inner.linkSlow = 0;
    inner.gain = inner.ceiling = 0;
    inner.truePeak = inner.removed = inner.unity = false;
    for (auto& l : limits) l.set (inner);
    double least = 80;
    for (size_t i = 0; i < hertz.size(); ++i)
    {
        const double to = std::clamp (s.edges[i], least, 0.4 * rate);
        least = to * 1.2;
        if (std::exchange (hertz[i], to) == to) continue;
        if (i < slow) { for (auto& b : bass) b[i].set (to); continue; }
        auto& e = edges[i - slow];
        const double wide = 0.18739 * rate / to;
        double sum = 0;
        for (int k = -half; k <= half; ++k) sum += e.target[(size_t) (k + half)] = std::exp (-0.5 * k * k / (wide * wide));
        for (auto& t : e.target) t /= sum;
        e.moving = true;
    }
}

// Shares out what a peak needs: the ranges that make the peak give the most, with the smallest sum of squares

Bands::Parts Bands::spread (Parts part, const Parts& weight, double all, double need, double cap)
{
    const double most = std::min (0.999, 1 - std::pow (1 - need, cap)), sign = all < 0 ? -1 : 1;
    Parts taken {};
    double sum = 0, left = std::abs (all) * need;
    for (size_t k = 0; k < part.size(); ++k) { part[k] = std::max (0.0, part[k] * sign); sum += weight[k] * part[k] * part[k]; }
    if (sum <= 1e-18) { taken.fill (need); return taken; }
    for (size_t turn = 0; turn < part.size() && sum > 1e-18; ++turn)
    {
        size_t full = part.size();
        for (size_t k = 0; k < part.size(); ++k)
            if (part[k] > 0)
            {
                taken[k] = left * weight[k] * part[k] / sum;
                if (taken[k] > most && (full == part.size() || taken[k] > taken[full])) full = k;
            }
        if (full == part.size()) break;
        taken[full] = most;
        left = std::max (0.0, left - most * part[full]);
        sum -= weight[full] * part[full] * part[full];
        part[full] = 0;
    }
    return taken;
}

void Bands::tick (Bands* const* all, const Crew& crew, Pair* const* x, const Pair* const* key, double* down)
{
    for (size_t g = 0; g < crew.size; ++g) all[g]->measure (*x[g], key[g], crew.channels[g]);
    for (size_t i = 0; i < count; ++i)
    {
        double* sound[Crew::most][channels];
        for (size_t c = 0; all[0]->apart && crew.ties() && c < channels; ++c)
        {
            auto some = crew;
            for (size_t g = 0; g < crew.size; ++g) some.joins[g] = crew.joins[g] && c < (size_t) crew.channels[g];
            if (c > 0) some.centre = -1;
            some.share ([&] (size_t g) -> double& { return all[g]->levels[i][c]; });
        }
        for (size_t g = 0; g < crew.size; ++g)
        {
            for (size_t c = 0; c < channels; ++c) sound[g][c] = &all[g]->levels[i][c];
            all[g]->limits[i].measure (sound[g], nullptr, crew.channels[g], 0);
        }
        Limiter::share (crew, [&] (size_t g) -> Limiter& { return all[g]->limits[i]; });
        for (size_t g = 0; g < crew.size; ++g) all[g]->limits[i].act (sound[g], crew.channels[g], 0, crew.pairs, crew.calmPairs);
    }
    for (size_t g = 0; g < crew.size; ++g) down[g] = all[g]->act (*x[g], crew.channels[g]);
}

void Bands::measure (const Pair& x, const Pair* key, int used)
{
    const int size = (int) line[0].size(), room = (int) parts[0][0].size(), delay = split();
    const auto at = [&] (int late) { return (size_t) (((head - late) % size + size) % size); };
    const auto then = (size_t) ((spot - Peaks::delay + room) % room);
    share += (wanted - share) * glide;
    for (auto& e : edges)
        if (e.moving)
        {
            double far = 0;
            for (size_t i = 0; i < e.now.size(); ++i) { e.now[i] += (e.target[i] - e.now[i]) * glide; far = std::max (far, std::abs (e.target[i] - e.now[i])); }
            if (far < 1e-9) { e.now = e.target; e.moving = false; }
        }
    levels = {};
    std::array<double, channels> peak {};
    double other = 0;
    for (int c = 0; c < used; ++c)
    {
        const auto k = (size_t) c;
        line[k][(size_t) head] = x[k];
        beside[k][(size_t) head] = key != nullptr ? std::abs ((*key)[k]) : 0;
        const double whole = line[k][at (delay)];
        double before = 0;
        for (size_t i = 0; i + 1 < count; ++i)
        {
            double low = 0;
            if (i < slow) low = bass[k][i].next (x[k]);
            else
            {
                const auto& now = edges[i - slow].now;
                size_t from = at (delay + half);
                for (double v : now) { low += v * line[k][from]; if (++from == (size_t) size) from = 0; }
            }
            parts[k][i][(size_t) spot] = low - before;
            before = low;
        }
        parts[k][count - 1][(size_t) spot] = whole - before;
        const double exact = std::abs (line[k][at (delay + Peaks::delay)]);
        peak[k] = std::max (exact, peaks[k].next (whole)) / ceiling;
        other = std::max (other, beside[k][at (delay + Peaks::delay)] / ceiling);
        if (! apart) levels[0][k] = beside[k][at (delay + Peaks::delay)] / ceiling;
    }
    turned = apart && used == 2;
    if (turned)
        for (size_t i = 0; i < count; ++i)
        {
            double &l = parts[0][i][(size_t) spot], &r = parts[1][i][(size_t) spot];
            const double m = (l + r) / 2;
            r = (l - r) / 2;
            l = m;
        }
    const std::array<double, channels> beyond { turned ? other : levels[0][0], turned ? other : levels[0][1] };
    for (auto& l : levels) l = beyond;
    for (int c = 0; c < used; ++c)
    {
        const double p = peak[(size_t) c], need = p > 1 ? 1 - 1 / p : 0;
        Parts part {}, weight {}, taken {}, plain {};
        const size_t first = turned ? 0 : (size_t) c, sides = turned ? 2 : 1;
        if (p > 1)
        {
            double all = 0;
            std::array<double, 2> sums {};
            for (size_t j = 0; j < sides; ++j)
                for (size_t i = 0; i < count; ++i)
                {
                    const double v = parts[first + j][i][then] * (j == 1 && c == 1 ? -1 : 1);
                    part[j * count + i] = v;
                    weight[j * count + i] = weights[i];
                    sums[j] += v;
                    all += v;
                }
            taken = spread (part, weight, all, need, cap);
            plain.fill (need);
            if (turned)
            {
                const auto two = spread ({ sums[0], sums[1] }, { 1, 1 }, all, need, 1.25);
                for (size_t i = 0; i < count; ++i) { plain[i] = two[0]; plain[count + i] = two[1]; }
            }
        }
        for (size_t j = 0; j < sides; ++j)
            for (size_t i = 0; i < count; ++i)
            {
                const double off = plain[j * count + i] + (taken[j * count + i] - plain[j * count + i]) * share;
                auto& to = levels[i][first + j];
                to = std::max (to, p > 1 ? 1 / (1 - std::min (0.999, off)) : p);
            }
    }
}

double Bands::act (Pair& x, int used)
{
    const int size = (int) line[0].size(), room = (int) parts[0][0].size();
    const auto last = (size_t) (((spot - Peaks::delay - limits[0].latency()) % room + room) % room);
    x.fill (0);
    double least = 1;
    for (size_t i = 0; i < count; ++i)
    {
        for (int c = 0; c < used; ++c)
        {
            const double gain = limits[i].gain (c);
            x[(size_t) c] += parts[(size_t) c][i][last] * gain;
            lowest[i] = std::min (lowest[i], gain);
            sides[(size_t) c] = std::min (sides[(size_t) c], gain);
            least = std::min (least, gain);
        }
    }
    if (turned) x = { x[0] + x[1], x[0] - x[1] };
    head = (head + 1) % size;
    spot = (spot + 1) % room;
    return least < 1 ? -20 * std::log10 (std::max (1e-6, least)) : 0;
}
}
