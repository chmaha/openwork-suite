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
    between = s.truePeak;
    auto inner = s;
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

void Bands::spread (std::array<double, count>& taken, double need, int c, size_t then) const
{
    const double most = std::min (0.999, 1 - std::pow (1 - need, cap));
    std::array<double, count> part {};
    double all = 0, sum = 0;
    for (size_t k = 0; k < count; ++k) all += part[k] = parts[(size_t) c][k][then];
    const double sign = all < 0 ? -1 : 1;
    for (auto& p : part) { p = std::max (0.0, p * sign); sum += p * p; }
    double left = std::abs (all) * need;
    if (sum <= 1e-18) { taken.fill (need); return; }
    for (int turn = 0; turn < count && sum > 1e-18; ++turn)
    {
        size_t full = count;
        for (size_t k = 0; k < count; ++k)
            if (part[k] > 0)
            {
                taken[k] = left * part[k] / sum;
                if (taken[k] > most && (full == count || taken[k] > taken[full])) full = k;
            }
        if (full == count) break;
        taken[full] = most;
        left = std::max (0.0, left - most * part[full]);
        sum -= part[full] * part[full];
        part[full] = 0;
    }
    for (auto& t : taken) t = need + (t - need) * share;
}

double Bands::tick (std::array<double, channels>& x, const std::array<double, channels>* key, int used)
{
    const int size = (int) line[0].size(), room = (int) parts[0][0].size(), delay = split();
    const auto at = [&] (int late) { return (size_t) (((head - late) % size + size) % size); };
    const auto then = (size_t) ((spot - Peaks::delay + room) % room), last = (size_t) (((spot - Peaks::delay - limits[0].latency()) % room + room) % room);
    share += (wanted - share) * glide;
    for (auto& e : edges)
        if (e.moving)
        {
            double far = 0;
            for (size_t i = 0; i < e.now.size(); ++i) { e.now[i] += (e.target[i] - e.now[i]) * glide; far = std::max (far, std::abs (e.target[i] - e.now[i])); }
            if (far < 1e-9) { e.now = e.target; e.moving = false; }
        }
    std::array<std::array<double, channels>, count> levels {};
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
        const double exact = std::abs (line[k][at (delay + Peaks::delay)]), peak = std::max (exact, between ? peaks[k].next (whole) : 0) / ceiling;
        std::array<double, count> taken {};
        if (peak > 1) spread (taken, 1 - 1 / peak, c, then);
        const double other = beside[k][at (delay + Peaks::delay)] / ceiling;
        for (size_t i = 0; i < count; ++i) levels[i][k] = std::max (other, peak > 1 ? 1 / (1 - std::min (0.999, taken[i])) : peak);
    }
    x.fill (0);
    double least = 1;
    for (size_t i = 0; i < count; ++i)
    {
        double* sound[channels];
        for (int c = 0; c < used; ++c) sound[c] = &levels[i][(size_t) c];
        limits[i].process (sound, used, 1);
        for (int c = 0; c < used; ++c)
        {
            const double gain = limits[i].gain (c);
            x[(size_t) c] += parts[(size_t) c][i][last] * gain;
            lowest[i] = std::min (lowest[i], gain);
            sides[(size_t) c] = std::min (sides[(size_t) c], gain);
            least = std::min (least, gain);
        }
    }
    head = (head + 1) % size;
    spot = (spot + 1) % room;
    return least < 1 ? -20 * std::log10 (std::max (1e-6, least)) : 0;
}
}
