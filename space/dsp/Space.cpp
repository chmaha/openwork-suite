#include "Space.h"

namespace openwork::space
{
Kind kind (const Place& p)
{
    switch (p.row)
    {
        case front: return fronts;
        case centre: return centres;
        case wide: return wides;
        case sides: return side;
        case rear: return rears;
        case lfe: return bass;
        case tops: break;
    }
    const double a = std::abs (p.azimuth);
    return a < 65 ? topFront : a < 115 ? topSide : topRear;
}

const char* kindName (int k)
{
    static const char* const all[] { "Front", "Centre", "Wides", "Sides", "Rears", "Top front", "Top middle", "Top rear", "LFE" };
    return all[k];
}

Pose home (int k)
{
    static constexpr double open[] { 30, 0, 60, 110, 145, 40, 90, 140, 0 }, high[] { 0, 0, 0, 0, 0, 45, 50, 45, 0 };
    return { 0, open[k], high[k] };
}

static double level (double db) { return db < -100 ? 0 : std::pow (10, db / 20); }

int Space::outputs (const Settings& s)
{
    switch (s.hear)
    {
        case aloud: return (int) layout (s.target).size();
        case asMono: return 1;
        case asFive: return 6;
        default: return 2;
    }
}

static bool paired (int input) { return input != mono; }

static bool grows (const Settings& s)
{
    const auto &a = layout (s.input), &b = layout (s.target);
    for (Row r : { wide, sides, rear, tops }) if (holds (b, r) && ! holds (a, r)) return true;
    return holds (b, centre) && ! holds (a, centre);
}

bool Space::splits (const Settings& s)
{
    return paired (s.input) && grows (s);
}

void Space::prepare (double r, const void* heads, size_t size)
{
    rate = r;
    splitter.prepare (rate);
    ears.prepare (rate, heads, size);
    size_t room = 64;
    while (room < (size_t) (0.15 * rate) + 8) room *= 2;
    for (auto& a : airs) a.assign (room, 0);
    for (auto& v : voices) v.line.assign (room, 0);
    size_t past = 64;
    while (past < (size_t) splitter.latency() + 8) past *= 2;
    for (auto& w : waits) w.assign (past, 0);
    extras.reserve (2 * most);
    glide = 1 - std::exp (-1 / (0.02 * rate));
    slow = std::exp (-1 / (0.4 * rate));
    bassPole = 1 - std::exp (-2 * std::numbers::pi * 100 / rate);
    cutLow = 1 - std::exp (-2 * std::numbers::pi * 90 / rate);
    cutHigh = 1 - std::exp (-2 * std::numbers::pi * std::min (1500.0, 0.2 * rate) / rate);
    fresh = true;
    clear();
}

void Space::clear()
{
    splitter.clear();
    ears.clear();
    for (auto& a : airs) std::fill (a.begin(), a.end(), 0.0);
    for (auto& v : voices) { std::fill (v.line.begin(), v.line.end(), 0.0); v.state = 0; }
    for (auto& w : waits) std::fill (w.begin(), w.end(), 0.0);
    for (auto& e : extras) e.low = e.lower = e.high = 0;
    bassState = {};
    weighIn = weighOut = {};
    before = after = 0;
    evenGain = 1;
    spot = 0;
    veil = 1;
    hold = 0;
}

void Space::set (const Settings& s)
{
    if (! fresh && s == wanted) return;
    wanted = s;
    if (fresh) { change(); fresh = false; for (auto& v : voices) { v.now = v.goal; v.delay = v.wants; } centreNow = current.centre; roomNow = current.room; bassNow = bassGoal; outNow = outGoal; return; }
    if (s.input == current.input && s.target == current.target && s.hear == current.hear) { current = s; aim(); }
}

// Another layout: everything that depends on the loudspeakers starts afresh, behind a short fade

void Space::change()
{
    const bool moved = wanted.input != current.input || wanted.target != current.target || fresh;
    current = wanted;
    if (moved)
    {
        hold = fresh ? 0 : latencyOf (current);
        extras.clear();
        const auto &from = layout (current.input), &to = layout (current.target);
        const bool growing = grows (current) && ! (from.size() == 1 && to.size() <= 3);
        if (growing)
            for (size_t i = 0; i < to.size(); ++i)
            {
                const Row r = to[i].row;
                if (r == front || r == centre || r == lfe || holds (from, r)) continue;
                Extra e;
                e.to = (int) i;
                e.right = to[i].azimuth < 0;
                extras.push_back (e);
            }
        splitter.clear();
        for (auto& a : airs) std::fill (a.begin(), a.end(), 0.0);
        for (auto& w : waits) std::fill (w.begin(), w.end(), 0.0);
        for (auto& v : voices) { std::fill (v.line.begin(), v.line.end(), 0.0); v.state = 0; }
    }
    ears.want (layout (current.target));
    ears.clear();
    for (auto& f : folds) f = {};
    if (current.hear == asStereo || current.hear == asMono || current.hear == asFive)
    {
        const auto& to = layout (current.hear == asStereo ? stereo : current.hear == asMono ? mono : fiveOne);
        const auto& all = layout (current.target);
        for (size_t i = 0; i < all.size(); ++i) folds[i] = folded (to, all[i], current.fold);
    }
    aim();
    for (auto& v : voices) { v.now = v.goal; v.delay = v.wants; }
    centreNow = current.centre;
}

void Space::aim()
{
    const auto &from = layout (current.input), &to = layout (current.target);
    if (current.hear >= asStereo)
    {
        const auto& last = layout (current.hear == asStereo ? stereo : current.hear == asMono ? mono : fiveOne);
        for (size_t i = 0; i < to.size(); ++i) folds[i] = folded (last, to[i], current.fold);
    }
    const Place inside { 0, 0, centre };
    for (size_t i = 0; i <= from.size(); ++i)
    {
        const bool taken = i == from.size();
        const Place& at = taken ? inside : from[i];
        auto& v = voices[taken ? (size_t) most : i];
        const int k = taken ? (int) fronts : (int) kind (at);
        const auto& p = current.poses[(size_t) k];
        const auto own = folded (to, at, current.fold);
        const auto h = home (k);
        const double open = std::abs (at.azimuth) + p.open - h.open;
        const bool still = p.turn == 0 && std::abs (p.open - h.open) < 1e-3 && std::abs (p.height - h.height) < 1e-3 && p.size == 0;
        v.goal = own;
        if (! still && at.row != lfe)
        {
            double share = 0;
            for (double g : own) share += g * g;
            const double sign = at.azimuth < 0 ? -1 : 1, single = at.azimuth == 0 ? 0 : 1;
            v.goal = towards (to, p.turn + sign * single * open, p.height, p.size);
            for (double& g : v.goal) g *= std::sqrt (share);
        }
        const double far = std::clamp (p.distance, 0.25, 8.0);
        v.level = level (p.level) / far;
        for (double& g : v.goal) g *= v.level;
        const double top = far <= 1 ? 0.45 * rate : std::min (0.45 * rate, 20000 / far);
        v.dull = far <= 1 ? 1 : 1 - std::exp (-2 * std::numbers::pi * top / rate);
        v.wants = std::clamp (p.delay * 0.001 * rate, 0.0, 0.1 * rate);
    }
    for (size_t i = 0; i < from.size(); ++i) plainIn[i] = folded (layout (stereo), from[i], current.fold);
    for (size_t i = 0; i < to.size(); ++i) plainOut[i] = folded (layout (stereo), to[i], current.fold);
    outGoal = level (current.output);
    double sum = 0;
    for (auto& e : extras)
    {
        const auto& p = to[(size_t) e.to];
        double g = 0;
        double top = 20000;
        double deep = 90;
        switch (p.row)
        {
            case sides: g = 1; top = 14000 - 8000 * current.soft; break;
            case rear: g = 0.8; top = 11000 - 7500 * current.soft; break;
            case wide: g = 0.7 * current.wideness; break;
            case tops: g = 0.9 * current.above * (kind (p) == topSide ? 0.8 : 1); top = 16000 - 6000 * current.soft; deep = 250; break;
            default: break;
        }
        e.gain = g;
        e.thin = 1 - std::exp (-2 * std::numbers::pi * deep / rate);
        e.dull = 1 - std::exp (-2 * std::numbers::pi * std::min (0.45 * rate, top) / rate);
        const double later = current.late * (p.row == sides ? 1 : p.row == rear ? 1.5 : p.row == wide ? 0.4 : 1.2) * 0.001;
        e.scatter.prepare (rate, (unsigned) (kind (p) * 2 + e.right), later);
        if (! e.right) sum += g * g;
    }
    const double away = extras.empty() ? 0 : current.around;
    for (auto& e : extras) e.gain *= sum > 0 ? 1.4 * away / std::sqrt (sum) : 0;
    bassGoal = holds (to, lfe) ? level (current.lowest) : 0;
}

double Space::loud (double x, Weigh& w)
{
    w.a += cutLow * (x - w.a);
    const double y = x - w.a;
    w.b += cutHigh * (y - w.b);
    const double z = y + 0.58 * (y - w.b);
    return z * z;
}

void Space::process (const double* const* channels, int count, double* const* results, int places, int samples, double* const* check)
{
    const auto &from = layout (current.input), &to = layout (current.target);
    const auto *f = &from, *t = &to;
    const bool jump = wanted.input != current.input || wanted.target != current.target || wanted.hear != current.hear;
    const double step = 1 / (0.012 * rate);
    std::array<double, most> peak {};
    for (int s = 0; s < samples; ++s)
    {
        if (jump && (wanted.input != current.input || wanted.target != current.target || wanted.hear != current.hear))
        {
            veil -= step;
            if (veil <= 0) { veil = 0; change(); f = &layout (current.input); t = &layout (current.target); }
        }
        else if (hold > 0) --hold;
        else if (veil < 1) veil = std::min (1.0, veil + step);
        const size_t ins = std::min (f->size(), (size_t) count), outs = t->size();
        std::array<double, most> x {}, y {};
        for (size_t c = 0; c < ins; ++c) x[c] = channels[c][s];
        const double first = count > 0 ? channels[0][s] : 0, second = count > 1 ? channels[1][s] : 0;
        if (check != nullptr)
            for (size_t e = 0; e < 2; ++e)
            {
                check[e][s] = 0;
                for (size_t c = 0; c < ins; ++c) check[e][s] += plainIn[c][e] * x[c];
            }
        const bool cut = splits (current);
        spot = (spot + 1) & (airs[0].size() - 1);
        double air[2] {}, middle = 0;
        if (cut)
        {
            centreNow += glide * (current.centre - centreNow);
            const size_t mask = waits[0].size() - 1, late = (size_t) splitter.latency();
            for (size_t c = 0; c < ins; ++c) { waits[c][spot & mask] = x[c]; x[c] = waits[c][(spot - late) & mask]; }
            const bool asks = holds (*t, centre) && ! holds (*f, centre);
            const auto p = splitter.next (first, ins > 1 ? second : 0, asks ? centreNow : 0);
            x[0] = p.left;
            x[1] = p.right;
            middle = p.centre;
            air[0] = p.roomLeft;
            air[1] = p.roomRight;
            for (size_t c = 2; c < ins; ++c)
                if (const Row r = (*f)[c].row; r == sides || r == rear) air[(*f)[c].azimuth < 0] += 0.5 * x[c];
        }
        else if (! extras.empty()) air[0] = air[1] = 0.5 * x[0];
        for (size_t q = 0; q < ins + (cut ? 1 : 0); ++q)
        {
            const size_t c = q < ins ? q : (size_t) most;
            const double in = q < ins ? x[q] : middle;
            auto& v = voices[c];
            v.line[spot] = in;
            v.delay += glide * 0.2 * (v.wants - v.delay);
            double z = in;
            if (v.delay > 0.001)
            {
                const auto whole = (size_t) v.delay;
                const double part = v.delay - (double) whole;
                const size_t m = v.line.size() - 1;
                z = v.line[(spot - whole) & m] * (1 - part) + v.line[(spot - whole - 1) & m] * part;
            }
            v.state += v.dull * (z - v.state);
            for (size_t i = 0; i < outs; ++i)
            {
                v.now[i] += glide * (v.goal[i] - v.now[i]);
                y[i] += v.now[i] * v.state;
            }
        }
        if (! extras.empty())
        {
            airs[0][spot] = air[0];
            airs[1][spot] = air[1];
            for (auto& e : extras)
            {
                double z = e.scatter.read (airs[e.right], spot);
                e.high += e.dull * (z - e.high);
                z = e.high;
                e.low += e.thin * (z - e.low);
                z -= e.low;
                e.lower += e.thin * (z - e.lower);
                y[(size_t) e.to] += e.gain * (z - e.lower);
            }
        }
        if (bassGoal > 0 || bassNow > 1e-6)
        {
            bassNow += glide * (bassGoal - bassNow);
            double sum = 0;
            for (size_t i = 0; i < outs; ++i) if ((*t)[i].row != lfe) sum += y[i];
            for (double& b : bassState) { b += bassPole * (sum - b); sum = b; }
            for (size_t i = 0; i < outs; ++i) if ((*t)[i].row == lfe) y[i] += bassNow * sum;
        }
        if (check != nullptr)
            for (size_t e = 0; e < 2; ++e)
            {
                check[2 + e][s] = 0;
                for (size_t i = 0; i < outs; ++i) check[2 + e][s] += plainOut[i][e] * y[i];
            }
        std::array<double, most> z {};
        int heardBy = (int) outs;
        double loudBefore = 0;
        for (size_t i = 0; i < outs; ++i)
        {
            peak[i] = std::max (peak[i], std::abs (y[i]));
            if (current.even && (*t)[i].row != lfe) loudBefore += loud (y[i], weighIn[i]) * ((*t)[i].row == sides || (*t)[i].row == rear ? 1.41 : 1);
        }
        if (current.hear == aloud) z = y;
        else if (current.hear == phones)
        {
            roomNow += glide * (current.room - roomNow);
            const auto e = ears.next (y.data(), roomNow, 0.7);
            z[0] = e[0];
            z[1] = e[1];
            heardBy = 2;
        }
        else
        {
            heardBy = outputs (current);
            for (size_t i = 0; i < outs; ++i) for (size_t o = 0; o < (size_t) heardBy; ++o) z[o] += folds[i][o] * y[i];
        }
        double gain = veil;
        if (current.even)
        {
            double loudAfter = 0;
            for (size_t o = 0; o < (size_t) heardBy; ++o) loudAfter += loud (z[o], weighOut[o]);
            if (loudBefore > 1e-9)
            {
                before = slow * before + (1 - slow) * loudBefore;
                after = slow * after + (1 - slow) * loudAfter;
            }
            const double goal = after > 1e-10 ? std::clamp (std::sqrt (before / after), 0.25, 4.0) : 1;
            evenGain += glide * 0.1 * (goal - evenGain);
        }
        else evenGain += glide * (1 - evenGain);
        outNow += glide * (outGoal - outNow);
        gain *= evenGain * outNow;
        for (int c = 0; c < places; ++c) results[c][s] = c < heardBy ? gain * z[(size_t) c] : 0;
    }
    for (size_t i = 0; i < most; ++i) shown[i] = (float) peak[i];
}
}
