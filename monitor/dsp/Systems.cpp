#include "Systems.h"

namespace openwork::monitor
{

// Typical examples of their kind, drawn by hand. They are not copies of a product

const Kit& Kit::of (int system)
{
    using enum Shape;
    static const std::array<Kit, systems> all = []
    {
        std::array<Kit, systems> k;
        for (int r : { studio, lab, classroom, hall }) k[(size_t) r].group = Group::room;
        k[crossfeed].group = Group::head;
        for (int s = cube; s <= club; ++s) k[(size_t) s].group = Group::speaker;
        for (int s = mono; s < systems; ++s) k[(size_t) s].group = Group::check;

        auto& a = k[cube];
        a.spots = { { lowCut, 105, 0, 0.9 }, { bell, 170, 1.5, 1.2 }, { bell, 420, -1.5, 1 }, { bell, 1300, 3, 0.9 }, { bell, 3200, -2, 1.4 }, { bell, 5200, 2.5, 2 }, { highCut, 11000, 0, 0.75 } };
        a.faulty = { { bell, 780, 2.5, 7 }, { bell, 2350, -3, 6 }, { bell, 7400, 4, 5 } };
        a.clips = -1; a.feed = 5;

        auto& b = k[phone];
        b.spots = { { lowCut, 480, 0, 1.1 }, { lowCut, 330, 0, 0.7 }, { bell, 900, 4, 1.4 }, { bell, 1900, -3, 1.6 }, { bell, 3600, 5, 1.3 }, { bell, 8200, -5, 1.6 }, { highCut, 14000, 0, 0.8 } };
        b.faulty = { { bell, 1250, 5, 9 }, { bell, 2800, -6, 7 }, { bell, 5600, 5, 8 } };
        b.one = true; b.clips = -9;

        auto& c = k[laptop];
        c.spots = { { lowCut, 230, 0, 1 }, { lowCut, 180, 0, 0.7 }, { bell, 520, 3, 1.2 }, { bell, 1200, -3.5, 1.2 }, { bell, 2700, 3, 1.5 }, { bell, 6200, -4, 1.4 }, { highShelf, 9500, -2, 0.7 }, { highCut, 17000, 0, 0.7 } };
        c.faulty = { { bell, 640, 4, 8 }, { bell, 1700, -6, 6 }, { bell, 4300, 5, 7 } };
        c.clips = -7; c.feed = 9; c.hz = 900; c.width = 0.7;

        auto& d = k[television];
        d.spots = { { lowCut, 120, 0, 0.8 }, { lowCut, 85, 0, 0.7 }, { bell, 240, 3.5, 1.2 }, { bell, 1000, -2, 1 }, { bell, 2600, 2, 1.2 }, { highShelf, 5500, -5, 0.7 } };
        d.faulty = { { bell, 310, 4, 7 }, { bell, 1500, -5, 5 }, { bell, 3700, 3.5, 7 } };
        d.clips = -5; d.feed = 7; d.width = 0.85;

        auto& e = k[kitchen];
        e.spots = { { lowCut, 62, 0, 1.1 }, { bell, 105, 5.5, 1 }, { bell, 420, -2.5, 0.9 }, { bell, 1700, 1, 1 }, { bell, 3800, -2.5, 1.2 }, { highShelf, 8500, -2.5, 0.7 }, { highCut, 17000, 0, 0.7 } };
        e.faulty = { { bell, 190, 4, 6 }, { bell, 900, -4, 6 }, { bell, 2600, 3, 7 } };
        e.one = true; e.clips = -5;

        auto& f = k[car];
        f.spots = { { lowCut, 38, 0, 0.8 }, { lowShelf, 85, 8, 0.8 }, { bell, 165, -4, 1.5 }, { bell, 480, 2, 1.2 }, { bell, 1100, -2.5, 1.2 }, { bell, 2500, 2.5, 1.3 }, { highShelf, 7000, -4, 0.7 } };
        f.faulty = { { bell, 125, 5, 7 }, { bell, 340, -5, 5 }, { bell, 1800, 3, 7 } };
        f.clips = -2; f.feed = 3.5; f.hz = 800;

        auto& g = k[club];
        g.spots = { { lowCut, 33, 0, 1 }, { lowShelf, 95, 9, 0.8 }, { bell, 260, -2.5, 1 }, { bell, 2800, 2.5, 0.9 }, { highShelf, 10000, -5, 0.7 } };
        g.faulty = { { bell, 74, 3, 5 }, { bell, 1500, 3, 4 }, { bell, 3300, 2.5, 5 } };
        g.monoBelow = 110; g.clips = -2; g.echo = 0.4; g.feed = 3;

        k[mono].one = true;
        for (double q : { 0.5412, 1.3066 })
        {
            k[bass].spots.push_back ({ highCut, 120, 0, q });
            k[fast].spots.push_back ({ lowCut, 6000, 0, q });
        }
        k[quiet].spots = { { lowShelf, 95, -16, 0.39 }, { highShelf, 9040, -4.9, 0.7 } };

        static constexpr double heard[systems] { 0.7, 0.2, 2.0, 0.2, -2.3, -1.7, 0.2, -2.0, -1.8, -0.6, -2.7, 0, -0.5, 0, 0, 0, -1.2 };
        for (size_t i = 0; i < k.size(); ++i) k[i].change = heard[i];
        return k;
    }();
    return all[(size_t) std::clamp (system, 0, systems - 1)];
}

// Crossfeed

void Cross::prepare (double r)
{
    rate = r;
    line.assign ((size_t) std::ceil (0.001 * rate) + 4, {});
    clear();
}

void Cross::set (double hz, double feed, double milliseconds)
{
    const double pi = std::numbers::pi, dbLow = -feed * 5 / 6 - 3, dbHigh = feed / 6 - 3, g = std::pow (10, dbLow / 20), h = 1 - std::pow (10, dbHigh / 20), above = hz * std::pow (2, (dbLow - 20 * std::log10 (h)) / 12);
    lowKeep = std::exp (-2 * pi * hz / rate);
    low = g * (1 - lowKeep);
    highKeep = std::exp (-2 * pi * above / rate);
    highNow = 1 - h * (1 - highKeep);
    highPast = -highKeep;
    gain = 1 / (1 - h + g);
    wait = milliseconds * rate / 1000;
}

void Cross::clear()
{
    slow = kept = past = {};
    std::fill (line.begin(), line.end(), std::array<double, 2> {});
}

void Cross::next (double& left, double& right)
{
    const double x[] { left, right };
    for (size_t c = 0; c < 2; ++c)
    {
        slow[c] = low * x[c] + lowKeep * slow[c];
        kept[c] = highNow * x[c] + highPast * past[c] + highKeep * kept[c];
        past[c] = x[c];
    }
    at = at + 1 == line.size() ? 0 : at + 1;
    line[at] = slow;
    const auto whole = (size_t) wait;
    const double part = wait - (double) whole;
    const auto &a = line[(at + line.size() - whole) % line.size()], &b = line[(at + line.size() - whole - 1) % line.size()];
    left = gain * (kept[0] + a[1] + part * (b[1] - a[1]));
    right = gain * (kept[1] + a[0] + part * (b[0] - a[0]));
}

double Cross::decibels (double hz) const
{
    const Complex z = std::polar (1.0, -2 * std::numbers::pi * hz / rate);
    const auto own = (highNow + highPast * z) / (1.0 - highKeep * z), other = low / (1.0 - lowKeep * z);
    return 10 * std::log10 (gain * gain * (std::norm (own) + std::norm (other)) + 1e-30);
}

// Voice

void Voice::prepare (double r, std::shared_ptr<const Rooms> all)
{
    rate = r;
    rooms = std::move (all);
    for (const auto& s : rooms->seats) { direct.fit (*s.direct); rest.fit (*s.rest); }
    cross.prepare (rate);
    cabin.assign ((size_t) std::ceil (0.02 * rate) + 2, {});
    row.reserve (12);
    faults.reserve (12);
    now = {};
    kit = nullptr;
    seat = nullptr;
}

void Voice::start (Key k)
{
    now = k;
    kit = k.system < 0 ? nullptr : &Kit::of (k.system);
    seat = kit != nullptr && k.phones && (Kit::isRoom (k.system) || kit->echo > 0) ? rooms->find (Kit::isRoom (k.system) ? k.system : hall, k.place) : nullptr;
    direct.clear();
    rest.clear();
    cross.clear();
    last = lastSum = behind = {};
    std::fill (cabin.begin(), cabin.end(), std::array<double, 2> {});
    shaped = {};
    shape();
    row.clear();
    faults.clear();
    for (auto& s : split) s.clear();
}

int Voice::warm() const { return (int) (rate * (seat != nullptr ? 0.12 : 0.03)); }

void Voice::set (const Dials& d)
{
    dials = d;
    const auto near = [] (double a, double b) { return std::abs (a - b) < 1e-6; };
    if (kit != nullptr && ! (near (d.cut, shaped.cut) && near (d.feed, shaped.feed) && near (d.delay, shaped.delay) && near (d.loud, shaped.loud) && near (d.faults, shaped.faults))) shape();
    amount = d.room;
}

void Voice::shape()
{
    if (kit == nullptr) return;
    shaped = dials;
    amount = dials.room;
    dirt = std::max (0.0, dials.faults);
    drive = std::pow (10, (0.45 * (dials.loud - 80) - kit->clips) / 20);
    row.set (kit->spots, rate);
    faults.set (kit->faulty, rate, 2 * dirt);
    for (size_t i = 0; i < 2; ++i) split[i].set ({ Shape::lowCut, std::max (20.0, kit->monoBelow), 0, i == 0 ? 0.5412 : 1.3066 }, rate);
    if (kit->group == Kit::Group::head) cross.set (dials.cut, dials.feed, dials.delay);
    else if (kit->feed > 0) cross.set (kit->hz, kit->feed, 0.25);
}

// A small driver that gives up: a soft bend, worked out from its integral so that it stays clean at the top

double Voice::bend (double x, int channel)
{
    const auto c = (size_t) channel;
    const auto integral = [] (double v) { const double m = std::abs (v); return m + std::log1p (std::exp (-2 * m)) - std::numbers::ln2; };
    const double v = drive * x, sum = integral (v), apart = v - last[c], y = std::abs (apart) < 1e-4 ? std::tanh ((v + last[c]) / 2) : (sum - lastSum[c]) / apart, extra = (y - (v + last[c]) / 2) / drive;
    last[c] = v;
    lastSum[c] = sum;
    return x + 2 * dirt * extra;
}

void Voice::next (double& left, double& right)
{
    if (kit == nullptr) return;
    if (kit->group == Kit::Group::room)
    {
        if (seat == nullptr) return;
        const auto a = direct.next (left, right, *seat->direct), b = rest.next (left, right, *seat->rest);
        left = a[0] + amount * b[0];
        right = a[1] + amount * b[1];
        return;
    }
    if (kit->group == Kit::Group::head)
    {
        if (now.phones) cross.next (left, right);
        return;
    }
    if (kit->one) left = right = (left + right) / 2;
    if (now.system == sides) { left = (left - right) / 2; right = left; }
    if (kit->width < 1)
    {
        const double m = (left + right) / 2, s = kit->width * (left - right) / 2;
        left = m + s;
        right = m - s;
    }
    if (kit->monoBelow > 0)
    {
        const double m = (left + right) / 2, s = (left - right) / 2, high = split[1].next (split[0].next (s, 0), 0);
        left = m + high;
        right = m - high;
    }
    left = row.next (left, 0);
    right = row.next (right, 1);
    if (kit->group == Kit::Group::check) return;
    left = bend (faults.next (left, 0), 0);
    right = bend (faults.next (right, 1), 1);
    if (now.system == car)
    {
        spot = spot + 1 == cabin.size() ? 0 : spot + 1;
        cabin[spot] = { left, right };
        const auto at = [&] (double ms, size_t c) { return cabin[(spot + cabin.size() - (size_t) (ms * rate / 1000)) % cabin.size()][c]; };
        left = 0.98 * at (0, 0) + 0.22 * at (2.3, 0) - 0.15 * at (4.9, 0) + 0.12 * at (3.7, 1) + 0.08 * at (7.6, 0);
        right = 0.8 * at (1.4, 1) + 0.24 * at (2.9, 1) - 0.14 * at (5.6, 1) + 0.13 * at (3.2, 0) + 0.08 * at (8.3, 1);
    }
    if (! now.phones) return;
    if (seat != nullptr)
    {
        const auto b = rest.next (left, right, *seat->rest);
        cross.next (left, right);
        left += kit->echo * amount * b[0];
        right += kit->echo * amount * b[1];
    }
    else if (kit->feed > 0) cross.next (left, right);
}

double Voice::decibels (double hz) const
{
    if (kit == nullptr) return 0;
    if (kit->group == Kit::Group::head) return now.phones ? cross.decibels (hz) : 0;
    if (kit->group == Kit::Group::room)
    {
        if (seat == nullptr) return 0;
        const double at = std::clamp (std::log (hz / 20) / std::log (1000.0) * (Rooms::points - 1), 0.0, Rooms::points - 1.001);
        const auto i = (size_t) at;
        return seat->level[i] + (at - (double) i) * (seat->level[i + 1] - seat->level[i]);
    }
    return row.decibels (hz) + faults.decibels (hz);
}
}
