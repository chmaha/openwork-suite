#include "Monitor.h"

namespace openwork::monitor
{
const std::vector<Choice>& Monitor::codecs()
{
    static const std::vector<Choice> all { { Kind::mp3, 128 }, { Kind::mp3, 192 }, { Kind::mp3, 256 }, { Kind::mp3, 320 }, { Kind::aac, 96 }, { Kind::aac, 128 }, { Kind::aac, 192 }, { Kind::aac, 256 },
                                           { Kind::opus, 48 }, { Kind::opus, 96 }, { Kind::opus, 128 }, { Kind::opus, 160 }, { Kind::opus, 192 } };
    return all;
}

int Monitor::longest (double rate) { return std::max ({ Round::latency (rate, Kind::mp3), Round::latency (rate, Kind::aac), Round::latency (rate, Kind::opus) }); }

void Monitor::prepare (double r, const void* data, size_t size)
{
    rate = r;
    rooms = Rooms::at (rate, data, size);
    rounds.resize (codecs().size());
    for (size_t i = 0; i < rounds.size(); ++i) rounds[i].prepare (rate, codecs()[i]);
    for (auto& slot : slots)
    {
        slot.voice.prepare (rate, rooms);
        for (auto* pair : { &slot.before, &slot.after })
        {
            (*pair)[0].set ({ Shape::highShelf, 1682, 4, 0.7071 }, rate);
            (*pair)[1].set ({ Shape::lowCut, 38.1, 0, 0.5 }, rate);
        }
    }
    for (int k = 0; k < systems; ++k)
    {
        learned[(size_t) k].fill (std::pow (10, -Kit::of (k).change / 20));
        if (k <= crossfeed) learned[(size_t) k][2] = learned[(size_t) k][3] = 1;
    }
    line.assign ((size_t) longest (rate) + 16, {});
    correction.reserve (Profile::most);
    scaled.reserve (Profile::most);
    shapedAmount = -1;
    spot = 0;
    codec = -1;
    active = warming = quiet = 0;
    blend = 0;
    sound = guard = lowest = 1;
    for (auto& p : peaks) p.reset();
    for (auto& t : tops) t = 0;
    fresh = true;
}

void Monitor::correct (const Profile& p)
{
    profile.before = p.before;
    profile.spots.assign (p.spots.begin(), p.spots.begin() + (long) std::min (p.spots.size(), Profile::most));
    shapedAmount = -1;
}

double Monitor::usual (const Voice::Key& k) const { return k.system < 0 ? 1 : learned[(size_t) k.system][(size_t) (std::clamp (k.place, 0, 1) + (k.phones ? 0 : 2))]; }

void Monitor::start (int slot, Voice::Key k)
{
    auto& to = slots[(size_t) slot];
    to.voice.set (smooth);
    to.voice.start (k);
    for (auto* pair : { &to.before, &to.after }) for (auto& f : *pair) f.clear();
    to.in = to.out = 0;
    to.heard = 0;
    to.gain = s.even && evens (k.system) ? usual (k) : 1;
}

void Monitor::want (const Settings& next)
{
    s = next;
    asked = -1;
    if (s.codec.kind != Kind::none)
        for (size_t i = 0; i < codecs().size(); ++i) if (codecs()[i] == s.codec && rounds[i].works()) asked = (int) i;
    if (fresh)
    {
        codec = asked;
        smooth = s.dials;
        level = std::pow (10, s.level / 20);
        open = s.passes ? 0 : 1;
        lostShare = s.lost && codec >= 0 ? 1 : 0;
        correctedShare = s.corrects && s.phones ? 1 : 0;
        start (0, { s.system, s.place, s.phones });
        fresh = false;
    }
    if (asked != codec && (sound <= 0 || open <= 0))
    {
        codec = asked;
        quiet = latency() + (int) (0.02 * rate);
        again = true;
        for (auto& p : peaks) p.reset();
        sound = 0;
    }
    const double amount = std::clamp (s.amount, 0.0, 1.0);
    if (std::abs (amount - shapedAmount) > 1e-6)
    {
        shapedAmount = amount;
        scaled.assign (profile.spots.begin(), profile.spots.end());
        for (auto& f : scaled) f.gain *= amount;
        correction.set (scaled, rate);
        double sum = 0, all = 0;
        for (int i = 0; i < 60; ++i)
        {
            const double hz = 40 * std::pow (400, i / 59.0), w = std::pow (10, 0.4 * hz * hz / (hz * hz + 1682.0 * 1682.0));
            sum += w * std::pow (10, correction.decibels (hz) / 10);
            all += w;
        }
        corrected = std::sqrt (all / sum);
    }
}

void Monitor::measure (Slot& slot, double inLeft, double inRight, double outLeft, double outRight)
{
    const auto weigh = [] (std::array<Section, 2>& f, double l, double r)
    {
        l = f[1].next (f[0].next (l, 0), 0);
        r = f[1].next (f[0].next (r, 1), 1);
        return l * l + r * r;
    };
    const auto& k = slot.voice.key();
    if (k.system < 0) { slot.gain = 1; return; }
    const double a = weigh (slot.before, inLeft, inRight), b = weigh (slot.after, outLeft, outRight);
    if (a > 1e-7 || (slot.heard > 0 && a > 1e-6 * slot.in))
    {
        const auto first = (long long) (0.5 * rate), most = (long long) (8 * rate);
        slot.heard = std::min (slot.heard + 1, most);
        const double step = 1.0 / (double) slot.heard;
        slot.in += step * (a - slot.in);
        slot.out += step * (b - slot.out);
        const double known = usual (k), trust = std::min (1.0, (double) slot.heard / (double) first);
        if (slot.heard >= (long long) (0.1 * rate) && slot.out > 1e-14 && (slot.heard & 63) == 0)
        {
            const double heard = std::clamp (std::sqrt (slot.in / slot.out), 0.06, 16.0), aim = std::pow (known, 1 - trust) * std::pow (heard, trust);
            if (trust >= 1) learned[(size_t) k.system][(size_t) (std::clamp (k.place, 0, 1) + (k.phones ? 0 : 2))] = heard;
            const double to = s.even && evens (k.system) ? aim : 1;
            slot.gain += (to - slot.gain) * std::min (1.0, 64 / (0.25 * rate));
        }
    }
    if (! s.even || ! evens (k.system)) slot.gain += (1 - slot.gain) * std::min (1.0, 1 / (0.05 * rate));
}

void Monitor::process (double* left, double* right, const double* dryLeft, const double* dryRight, int count)
{
    const double quick = 1 / (0.01 * rate), slow = 1 - std::exp (-1 / (0.02 * rate)), back = 1 - std::exp (-1 / (0.15 * rate));
    const double aim = std::pow (10, s.level / 20), pass = s.passes ? 0 : 1;
    if (s.instant) open = pass;
    lowest = 1;
    if (open <= 0 && s.passes)
    {
        std::copy_n (dryLeft, count, left);
        std::copy_n (dryRight, count, right);
        return;
    }
    const Voice::Key key { s.system, s.place, s.phones };
    if (again.exchange (false)) for (auto& t : tops) t = 0;
    std::array<double, 2> high { tops[0], tops[1] };
    for (int i = 0; i < count; ++i)
    {
        if ((i & 31) == 0)
        {
            const double k = 1 - std::pow (1 - slow, 32);
            for (auto d : { &Dials::room, &Dials::cut, &Dials::feed, &Dials::delay, &Dials::loud, &Dials::faults })
            {
                const double apart = s.dials.*d - smooth.*d;
                smooth.*d = std::abs (apart) < 1e-4 * std::max (1.0, std::abs (s.dials.*d)) ? s.dials.*d : smooth.*d + k * apart;
            }
            for (auto& slot : slots) slot.voice.set (smooth);
            if (warming == 0 && blend <= 0 && ! (slots[(size_t) active].voice.key() == key))
            {
                start (1 - active, key);
                warming = slots[(size_t) (1 - active)].voice.warm();
                blend = 1e-9;
            }
        }
        double l = left[i], r = right[i];
        if (codec >= 0)
        {
            const double inLeft = l, inRight = r;
            const auto late = (size_t) latency();
            line[spot] = { inLeft, inRight };
            const auto& past = line[(spot + line.size() - late) % line.size()];
            spot = spot + 1 == line.size() ? 0 : spot + 1;
            rounds[(size_t) codec].next (l, r);
            const double before = std::max (peaks[0].next (inLeft), peaks[1].next (inRight)), after = std::max (peaks[2].next (l), peaks[3].next (r));
            if (quiet <= 0 && asked == codec)
            {
                high[0] = std::max (high[0], before);
                high[1] = std::max (high[1], after);
            }
            lostShare += slow * ((s.lost ? 1 : 0) - lostShare);
            l -= lostShare * past[0];
            r -= lostShare * past[1];
        }
        if (quiet > 0) --quiet;
        sound = std::clamp (sound + (asked != codec || quiet > 0 ? -quick : quick), 0.0, 1.0);

        auto &one = slots[(size_t) active], &two = slots[(size_t) (1 - active)];
        double a = l, b = r;
        one.voice.next (a, b);
        measure (one, l, r, a, b);
        const bool plain = s.lost && codec >= 0;
        const double g = plain ? 1 : one.gain;
        a *= g;
        b *= g;
        if (blend > 0)
        {
            double c = l, d = r;
            two.voice.next (c, d);
            measure (two, l, r, c, d);
            const double h = plain ? 1 : two.gain;
            if (warming > 0) --warming;
            else blend = std::min (1.0, blend + 1 / (0.03 * rate));
            const double w = warming > 0 ? 0 : 0.5 - 0.5 * std::cos (std::numbers::pi * blend);
            a += w * (h * c - a);
            b += w * (h * d - b);
            if (blend >= 1) { active = 1 - active; blend = 0; }
        }
        correctedShare += slow * ((s.corrects && s.phones && profile.any() ? 1 : 0) - correctedShare);
        if (correctedShare > 1e-5)
        {
            const double k = s.even ? corrected : std::pow (10, profile.before * std::max (0.0, shapedAmount) / 20), c = k * correction.next (a, 0), d = k * correction.next (b, 1);
            a += correctedShare * (c - a);
            b += correctedShare * (d - b);
        }
        level += slow * (aim - level);
        a *= level * sound;
        b *= level * sound;
        const double top = std::max (std::abs (a), std::abs (b)), own = std::max (std::abs (dryLeft[i]), std::abs (dryRight[i])), limit = std::max (1.0, own);
        guard += back * (1 - guard);
        if (top * guard > limit) guard = limit / top;
        lowest = std::min (lowest, guard);
        a *= guard;
        b *= guard;
        if (open != pass) open = std::clamp (open + (pass > open ? quick : -quick), 0.0, 1.0);
        left[i] = open >= 1 ? a : dryLeft[i] + open * (a - dryLeft[i]);
        right[i] = open >= 1 ? b : dryRight[i] + open * (b - dryRight[i]);
    }
    for (size_t k = 0; k < 2; ++k) tops[k] = (float) high[k];
}

double Monitor::decibels (double hz) const
{
    const double w = blend > 0 ? blend : 0;
    return slots[(size_t) active].voice.decibels (hz) * (1 - w) + slots[(size_t) (1 - active)].voice.decibels (hz) * w;
}
}
