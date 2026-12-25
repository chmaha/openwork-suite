#include "Suggest.h"
#include <memory>

namespace openwork::compressor
{
namespace
{
struct Moment { double before, after, down; };

std::vector<Moment> run (const std::vector<float>& sound, double rate, Settings s, const std::atomic<int>& turn, int mine)
{
    constexpr int block = 256;
    s.makeup = s.output = s.outputBalance = s.wetBalance = 0;
    s.autoGain = s.removed = s.listen = false;
    s.colour = s.oversample = 0;
    s.places = 0;
    s.mix = 1;
    s.dry = -100;
    const auto c = std::make_unique<Compressor>();
    c->set (s);
    c->prepare (rate);
    const int span = std::max (1, (int) (rate / 100)), late = c->latency();
    const size_t frames = sound.size() / 2;
    std::vector<Moment> all (frames / (size_t) span + 1, { 0, 0, 0 });
    std::array<std::array<double, block>, 2> part, key;
    double* const audio[] { part[0].data(), part[1].data() };
    const double* const side[] { key[0].data(), key[1].data() };
    const double drive = std::pow (10, s.input / 20);
    for (size_t at = 0; at < frames && turn == mine; at += block)
    {
        const int n = (int) std::min<size_t> (block, frames - at);
        for (size_t i = 0; i < (size_t) n; ++i)
            for (size_t k = 0; k < 2; ++k) part[k][i] = key[k][i] = sound[2 * (at + i) + k];
        c->process (audio, side, 2, n, [&] (int i, const Compressor::Seen& seen)
        {
            auto& m = all[(at + (size_t) i) / (size_t) span];
            const double g = drive * seen.lift;
            m.before += g * g * (key[0][(size_t) i] * key[0][(size_t) i] + key[1][(size_t) i] * key[1][(size_t) i]) / 2;
            m.down += seen.down;
        });
        for (int i = 0; i < n; ++i)
            if (const auto when = (long long) at + i - late; when >= 0)
                all[(size_t) when / (size_t) span].after += (part[0][(size_t) i] * part[0][(size_t) i] + part[1][(size_t) i] * part[1][(size_t) i]) / 2;
    }
    all.resize (frames / (size_t) span);
    const auto db = [&] (double sum) { return sum > 0 ? 10 * std::log10 (sum / span) + 3.01 : -150; };
    for (auto& m : all) m = { db (m.before), db (m.after), m.down / span };
    std::erase_if (all, [] (const Moment& m) { return m.before < -70; });
    return all;
}

double topLevel (const std::vector<Moment>& all, size_t count)
{
    std::vector<double> v (count);
    for (size_t i = 0; i < count; ++i) v[i] = all[i].before;
    if (v.empty()) return -100;
    const auto at = v.begin() + (std::ptrdiff_t) (0.95 * (double) (count - 1));
    std::nth_element (v.begin(), at, v.end());
    return *at;
}

double loudest (const std::vector<Moment>& all, double from)
{
    double sum = 0;
    int count = 0;
    for (const auto& m : all)
        if (m.before >= from) { sum += m.down; ++count; }
    return count > 0 ? sum / count : 0;
}
}

double crest (const std::vector<float>& sound, double rate)
{
    const size_t span = (size_t) (rate / 5), frames = sound.size() / 2;
    std::vector<double> all;
    for (size_t at = 0; at + span <= frames; at += span)
    {
        double top = 0, sum = 0;
        for (size_t i = 2 * at; i < 2 * (at + span); ++i)
        {
            const double p = (double) sound[i] * sound[i];
            top = std::max (top, p);
            sum += p;
        }
        if (const double mean = sum / (double) (2 * span); mean > 1e-7) all.push_back (10 * std::log10 (top / mean));
    }
    if (all.empty()) return 12;
    std::nth_element (all.begin(), all.begin() + (std::ptrdiff_t) all.size() / 2, all.end());
    return all[all.size() / 2];
}

void shape (Proposal& p, const Wish& w)
{
    const double spiky = std::clamp (std::exp2 ((12 - p.crest) / 6), 0.4, 2.5);
    p.ratio = 1.5 * std::pow (4, w.way);
    p.knee = 18 - 14 * w.way;
    p.attack = 30 * std::pow (0.12, w.way) * spiky;
    p.release = 220 * std::pow (0.4, w.way) * std::sqrt (spiky);
}

double guess (const Proposal& heard, const Proposal& wanted, double amount)
{
    double lo = -60, hi = 0;
    for (int i = 0; i < 30; ++i)
    {
        const double at = (lo + hi) / 2;
        (knee (heard.loud + 1 - at, wanted.knee) * (1 - 1 / wanted.ratio) > amount ? lo : hi) = at;
    }
    return lo;
}

Proposal suggest (const std::vector<float>& sound, double rate, Settings s, const Wish& w, double crest, bool find, const std::atomic<int>& turn, int mine)
{
    Proposal p;
    p.crest = crest;
    const auto put = [&]
    {
        s.threshold = p.threshold;
        s.ratio = p.ratio;
        s.knee = p.knee;
        s.attack = p.attack;
        s.release = p.release;
    };
    if (find)
    {
        shape (p, w);
        s.ride = w.ride;
        s.rideMost = w.most;
        p.threshold = 0;
        put();
    }
    else
    {
        p.threshold = s.threshold;
        p.ratio = s.ratio;
        p.knee = s.knee;
        p.attack = s.attack;
        p.release = s.release;
    }
    auto all = run (sound, rate, s, turn, mine);
    if (all.size() < 20) return p;
    p.loud = topLevel (all, all.size());
    if (find)
    {
        double low = -60, high = 0;
        p.threshold = guess (p, p, w.amount);
        for (int i = 0; i < 7 && turn == mine; ++i)
        {
            put();
            all = run (sound, rate, s, turn, mine);
            const double miss = loudest (all, p.loud) - w.amount;
            if (std::abs (miss) < 0.05 || i == 6) break;
            (miss > 0 ? low : high) = p.threshold;
            const double next = p.threshold + miss / (1 - 1 / p.ratio);
            p.threshold = next > low && next < high ? next : (low + high) / 2;
        }
    }
    p.reached = loudest (all, p.loud);
    p.settled = (double) sound.size() / 2 > 10 * rate && std::abs (topLevel (all, all.size() * 3 / 4) - p.loud) < 1;
    for (const auto& m : all)
    {
        const auto add = [&] (auto& bins, double level) { bins[(size_t) std::clamp ((int) ((level + 60) * 2), 0, Proposal::bins - 1)] += 1.0f / (float) all.size(); };
        add (p.before, m.before);
        add (p.after, m.after);
        p.busy += knee (m.before - p.threshold, p.knee) * (1 - 1 / p.ratio) > 0.5 ? 1.0 / (double) all.size() : 0;
    }
    p.ready = turn == mine;
    return p;
}
}
