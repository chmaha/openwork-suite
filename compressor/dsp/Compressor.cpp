#include "Compressor.h"
#include <numbers>

namespace openwork::compressor
{
namespace
{
constexpr double toLog = 8.685889638065037, toLinear = 1 / toLog;
double level (double x) { return x > 1e-7 ? toLog * std::log (x) : -140; }
double gain (double db) { return std::exp (db * toLinear); }
double pole (double ms, double rate, double decades = std::numbers::ln10) { return ms * rate < 1 ? 0 : std::exp (-decades * 1000 / (ms * rate)); }
}

// Curve

double knee (double over, double width)
{
    if (over <= -width / 2) return 0;
    if (over >= width / 2) return over;
    const double x = over + width / 2;
    return x * x / (2 * width);
}

namespace
{
constexpr double endless = 99.9;
double cap (double v, double limit, double width) { return v - knee (v - limit, std::min (width, limit)); }

double around (const Settings& s, double level, double threshold)
{
    const double width = std::max (s.knee, s.style.knee), v = (std::min (s.ratio, endless) - 1) * knee (level - threshold, width);
    const double held = s.style.most > 0 ? s.style.most * std::tanh (v / s.style.most) : v;
    return cap (held, s.range, width);
}

double settle (const Settings& s, double level, double threshold, double kept, double pace)
{
    const auto miss = [&] (double r) { return r - pace * kept - (1 - pace) * around (s, level - r, threshold); };
    double a = kept, fa = miss (a);
    if (std::abs (fa) < 1e-9) return a;
    double b = std::max (0.0, a - fa), fb = miss (b);
    for (int i = 0; i < 40 && std::abs (fb) > 1e-7 && a != b; ++i)
    {
        const double c = fa * fb < 0 ? (a * fb - b * fa) / (fb - fa) : std::max (0.0, b - fb), fc = miss (c);
        if (fc * fb < 0) { a = b; fa = fb; }
        else if (fa * fb < 0) fa *= 0.5;
        else { a = b; fa = fb; }
        b = c;
        fb = fc;
    }
    return b;
}
}

double target (const Settings& s, double level, double threshold)
{
    if (s.style.loop) return settle (s, level, threshold, 0, 0);
    const double slope = s.ratio > endless ? 1 : 1 - 1 / s.ratio, width = std::max (s.knee, s.style.knee);
    double sum = 0;
    if (s.style.press > 0) sum += cap (s.style.press * slope * knee (level - threshold - s.style.rise * width / 2, width), s.range, width);
    if (s.style.lift > 0) sum -= cap (s.style.lift * slope * knee (threshold - level, width), s.range, width) * std::clamp ((level + 80) / 20, 0.0, 1.0);
    return sum;
}

double automaticGain (const Settings& s) { return std::max (0.0, target (s, 0, s.threshold)) * s.depth / 3; }

double total (const Settings& s, double down)
{
    const double wet = gain (s.makeup + (s.autoGain ? automaticGain (s) : 0) - down), dry = s.dry > -36 ? gain (s.dry) : 0;
    return s.input + s.output + level (std::max (0.0, 1 + s.mix * (wet - 1) + dry));
}

// Timing

static double push (Envelope::Speeds& s, double reduction)
{
    if (s.inertia == 0) return 1;
    const double pace = std::exp2 (std::clamp (s.inertia * (std::abs (reduction) - 6) / 4, -3.0, 3.0));
    for (double* p : { &s.attack, &s.release, &s.slow })
        if (*p > 0) *p = std::pow (*p, pace);
    s.fall *= pace;
    return pace;
}

double Envelope::keep (double v, int hold)
{
    if (hold <= 0) return v;
    newest = std::max (newest, v);
    const double highest = std::max (older, newest);
    if (++passed > hold / slots)
    {
        passed = 0;
        recent[(size_t) slot] = newest;
        slot = (slot + 1) % slots;
        newest = nothing;
        older = *std::max_element (recent.begin(), recent.end());
    }
    return highest;
}

// Laws of the single styles

namespace
{
constexpr double natural = std::numbers::ln10;
double bend (double q, double x) { return (1 - std::exp (-q * x)) / q; }
double straighten (double q, double u) { return -std::log (std::max (1e-9, 1 - q * u)) / q; }
}

double Envelope::follow (double v, const Speeds& s, double pace)
{
    const double step = pace / s.ms, a = s.a, r = s.r;
    const auto k = [&] (double ms) { return ms <= 1e-6 ? 1 : 1 - std::exp (-step / ms); };
    const auto tail = [&] (double base, double left) { return (base + std::max (0.0, 50 - base / 5) * std::exp (-left)) / natural; };
    switch (s.law)
    {
        case Law::punch:
            first += k ((v >= first ? a : r + 40) / natural) * (v - first);
            break;
        case Law::clean:
        {
            const double quick = std::max (2.5, 0.793 * r + 17.4 - 81.35 * std::sqrt (a / 250)) / natural;
            slow += k (v > slow ? (2000 + 100 * (a + 0.1)) / natural : quick + 200 / natural) * (v - slow);
            if (v >= first) first += k (tail (a + 0.1, v - first)) * (v - first);
            else first += k (quick) * (std::max (v, std::min (slow, first)) - first);
            break;
        }
        case Law::opto:
            if (v >= first)
            {
                first += k (tail (a + 1, v - first)) * (v - first);
                turn = 0;
            }
            else
            {
                turn += k (4 / natural) * (1 - turn);
                first += turn * k (std::max (0.3, 0.2078 * r + 0.1 - 0.49 * std::sqrt (a)) * std::sqrt (std::max (1.0, first - v))) * (v - first);
            }
            break;
        case Law::bus:
        {
            constexpr double q = -0.0508, p = -0.0336;
            const double aim = bend (p, v), kept = straighten (p, slow += k (aim > slow ? 135.6 : 351.6) * (aim - slow));
            if (v >= middle) middle = v;
            else middle = straighten (q, bend (q, middle) + k (std::hypot (14.11, 0.2987 * r)) * (bend (q, std::max (v, std::min (middle, kept))) - bend (q, middle)));
            peak = middle >= peak ? middle : peak + k (2.939) * (middle - peak);
            const double goal = std::max (peak, kept), left = goal - first;
            first = left > 0 ? first + k ((a + 0.2) / (2 * natural) * (1 + left / 10)) * left : goal;
            break;
        }
        case Law::master:
        {
            constexpr double q = 0.1504, p = 0.02274;
            if (v >= peak) { peak = v; age = 0; }
            else if ((age += step) > 6.9) peak = std::max (v, peak - s.slope * toLog * step / 0.9137);
            const double held = bend (q, peak);
            middle += k (held > middle ? std::max (24.0, 0.3844 * a) : std::max (100.0, 347.3 - 0.0358 * r)) * (held - middle);
            slow += k (15.71) * (middle - slow);
            const double calm = straighten (q, slow);
            if (v >= turn)
            {
                const double goal = gain (-v), now = gain (-turn);
                turn = -level (now + k ((a + 0.05) / (0.974 * natural)) * (goal - now));
            }
            else turn = straighten (p, bend (p, turn) + k (28 + 0.3574 * r) * (bend (p, std::max (v, calm)) - bend (p, turn)));
            first = std::max (turn, calm);
            break;
        }
        case Law::pump:
        case Law::plain: break;
    }
    return first;
}

double Envelope::heard (double db, const Speeds& given, bool frozen)
{
    Speeds s = given;
    const double x = gain (keep (db, s.hold));
    if (frozen && x < turn) return level (turn);
    const double step = push (s, first) / s.ms;
    const auto k = [&] (double ms) { return ms <= 1e-6 ? 1 : 1 - std::exp (-step / ms); };
    peak = x > peak ? x : peak + k (5.256 + 0.2659 * s.r) * (x - peak);
    middle = peak > middle ? peak : middle + k (11.35 + 0.2342 * s.r) * (peak - middle);
    turn = middle > turn ? turn + k ((s.a + 0.045) / natural) * (middle - turn) : middle;
    return level (turn);
}

double Envelope::next (double wanted, Speeds s, bool frozen)
{
    if (frozen && wanted < fast) return s.poles < 2 ? first : second;
    const double pace = push (s, first);
    wanted = keep (wanted, s.hold);
    if (s.law != Law::plain)
    {
        fast = follow (wanted, s, pace);
        return second = s.poles < 2 || fast < second ? fast : fast + (second - fast) * s.attack;
    }
    if (s.present) return fast = first = wanted + (first - wanted) * (wanted >= first ? s.attack : s.release);
    if (wanted >= fast) fast = wanted;
    else fast = s.line ? std::max (wanted, fast - s.fall) : wanted + (fast - wanted) * s.release;
    double top = fast;
    if (s.share > 0)
    {
        slow = fast > slow ? fast + (slow - fast) * s.charge : fast + (slow - fast) * s.slow;
        top += s.share * std::max (0.0, slow - fast);
    }
    first = top + (first - top) * s.attack;
    if (s.poles < 2) return first;
    return second = first + (second - first) * s.attack;
}

double Envelope::loop (const Settings& settings, double level, double threshold, Speeds s, bool frozen)
{
    push (s, first);
    const bool falls = around (settings, level - first, threshold) <= first;
    if (frozen && falls) return first;
    level = keep (level, s.hold);
    const bool rises = around (settings, level - first, threshold) > first;
    slow = first > slow ? first + (slow - first) * s.charge : first + (slow - first) * s.slow;
    const double lasting = s.share > 0 && first > 0.01 ? std::clamp (slow / first, 0.0, 1.0) : 0;
    return first = settle (settings, level, threshold, first, rises ? s.attack : s.release + lasting * (s.slow - s.release));
}

double Envelope::recovery (Speeds s, bool loops, double goal) const
{
    if (std::abs (first) <= goal) return 0;
    const double pace = push (s, first);
    if (s.law != Law::plain)
    {
        Envelope copy = *this;
        double passed = 0;
        for (int i = 0; i < 4000 && copy.first > goal; ++i)
        {
            const double part = s.ms * std::max (0.5, 0.01 * passed / s.ms);
            if (s.law == Law::pump)
            {
                Speeds wide = s;
                wide.hold = 0;
                wide.inertia = 0;
                wide.ms = s.ms / (part * pace);
                copy.clear();
                copy.first = std::max (0.0, s.slope * (copy.heard (-140, wide, false) - s.start));
            }
            else copy.follow (0, s, pace * part);
            passed += part;
        }
        return s.hold + passed;
    }
    const auto still = [&] (double keep) { return keep > 0 ? std::log (goal / std::abs (first)) / std::log (keep) : 0.0; };
    if (loops) return s.hold + still (s.release + (s.share > 0 ? std::clamp (slow / first, 0.0, 1.0) : 0) * (s.slow - s.release));
    if (s.line) return s.hold + (std::abs (first) - goal) / s.fall;
    if (s.present || s.share <= 0 || slow <= 0) return s.hold + still (s.release);
    const double a1 = -std::log (std::max (1e-9, s.release)), b1 = -std::log (std::max (1e-9, s.slow)), follows = std::abs (b1 - a1) > 1e-15 ? b1 * fast / (b1 - a1) : 0;
    const auto left = [&] (double n) { const double quick = fast * std::exp (-a1 * n), rest = (slow - follows) * std::exp (-b1 * n) + follows * std::exp (-a1 * n); return quick + s.share * std::max (0.0, rest - quick); };
    double a = 0, b = still (s.slow) * 4;
    for (int i = 0; i < 40; ++i) (left ((a + b) / 2) > goal ? a : b) = (a + b) / 2;
    return s.hold + b;
}

// Compressor

void Compressor::prepare (double sampleRate)
{
    rate = sampleRate;
    int size = 1;
    while (size < 16 * ((int) std::ceil (rooms.back() * rate / 1000) + 1)) size *= 2;
    for (size_t c = 0; c < 2; ++c)
    {
        line[c].assign ((size_t) size, 0);
        for (size_t k : { c, c + 2, c + 4 }) keys[k].assign ((size_t) size, 0);
    }
    bands.prepare (rate);
    turn = Quadrature::factors (30 / rate);
    arrange (now.oversample);
}

void Compressor::arrange (int oversample)
{
    stages = std::clamp (oversample, 0, 4);
    factor = 1 << stages;
    inner = rate * factor;
    int size = 1;
    for (size_t i = 0; i < rooms.size(); ++i) delays[i] = (int) std::ceil (rooms[i] * rate / 1000) * factor;
    while (size < delays[3] + 2) size *= 2;
    mask = size - 1;
    for (auto& t : tones) t.prepare (inner);
    blend = 1 - std::exp (-1 / (0.01 * inner));
    update();
    reset();
}

double Compressor::recovery() const
{
    std::array<std::pair<const Envelope*, const Envelope::Speeds*>, 10> all;
    size_t n = 0;
    for (const auto& e : envelopes) all[n++] = { &e, &speeds };
    for (const auto& e : steadies) all[n++] = { &e, &steady };
    for (const auto& part : partly)
        for (const auto& e : part) all[n++] = { &e, &speeds };
    double most = 0, longest = 0;
    for (const auto& [e, s] : all) most = std::max (most, std::abs (e->reduction()));
    if (most < 0.05) return 0;
    for (const auto& [e, s] : all) longest = std::max (longest, e->recovery (*s, now.style.loop, 0.1 * most));
    return longest * 1000 / inner + 2.5 * now.style.average;
}

void Compressor::set (const Settings& s)
{
    now = s;
    if (s.style.split) now.target = Target::stereo;
    if (s.attackShape > 0) now.style.poles = s.attackShape;
    if (line[0].empty()) return;
    if (now.oversample != stages) arrange (now.oversample);
    else update();
}

void Compressor::update()
{
    const auto& s = now;
    const auto& y = s.style;
    const double whole = s.autoRelease ? s.release * 0.5 : s.release, held = std::max (y.least, std::min (y.still, 0.6 * whole)), release = std::max (0.4 * whole, whole - held);
    const double calm = s.pauses ? 25 : 0;
    const double share = s.autoRelease ? std::max (0.6, y.share) : y.share, slow = s.autoRelease ? std::max (8.0, y.slow) : y.slow, charge = s.autoRelease ? std::max (2.0, y.charge) : y.charge;
    speeds = { pole (s.attack, inner, y.poles > 1 ? 3.88972 : std::numbers::ln10), pole (release, inner), pole (release * slow, inner), pole (release * charge, inner), share, 20 / (std::max (1.0, release) * inner / 1000), (int) ((s.hold + held + calm) * inner / 1000), y.poles, y.line && ! s.autoRelease, s.inertia, false, s.autoRelease ? Law::plain : y.law, inner / 1000, s.attack, s.release, s.ratio > endless ? 1 : 1 - 1 / s.ratio };
    steady = { pole (150 + 3 * s.attack, inner), pole (s.steady, inner), 0, 0, 0, 0, (int) ((s.hold + y.still + calm) * inner / 1000), 1, false, s.inertia, true };
    average = y.average > 0 ? 1 - pole (y.average, rate, 1) : 0;
    crestPace = 1 - pole (200, rate, 1);
    pausePace = 1 - pole (3, rate, 1);
    if (const int wanted = room (s.look); wanted != spot)
    {
        before = spot;
        spot = wanted;
        fade = 0;
    }
    ahead = std::max (0, delays[(size_t) spot] - (int) std::round (s.look * inner / 1000));
    for (int i = 0; i < sideBands; ++i) bands.setBand (i, s.bands[(size_t) i]);
    lows = s.target == Target::stereo && ! y.split && s.link < 1 && s.linkBelow > 0;
    below = Cook::highCut (std::max (s.linkBelow, 1.0), 0.70710678, rate);
    widthPace = 1 - std::exp (-1000 / (20 * inner));
    drift = 1 - std::exp (-1 / (3.0 * rate));
    constexpr double cuts[] { 150, 2500 };
    for (size_t i = 0; i < 2; ++i)
    {
        edges[2 * i] = Cook::highCut (cuts[i], 0.70710678, inner);
        edges[2 * i + 1] = Cook::lowCut (cuts[i], 0.70710678, inner);
    }
    reliefWarp = std::tan (std::numbers::pi * std::min (0.45, s.reliefHz / inner));
    const auto lean = [] (double balance, double* pair, double level)
    {
        pair[0] = level * (1 - std::max (0.0, balance));
        pair[1] = level * (1 + std::min (0.0, balance));
    };
    lean (s.inputBalance, aim.input, gain (s.input));
    lean (s.outputBalance, aim.output, gain (s.output));
    double wet[2];
    lean (s.wetBalance, wet, gain (s.makeup + (s.autoGain ? automaticGain (s) : 0)));
    aim.middle = wet[0];
    aim.sides = wet[1];
    aim.dry = s.dry > -36 ? gain (s.dry) : 0;
    aim.mix = s.mix;
    aim.depth = s.depth;
}

void Compressor::reset()
{
    for (auto& v : line) std::fill_n (v.begin(), (size_t) mask + 1, 0.0);
    for (auto& v : keys) std::fill_n (v.begin(), (size_t) mask + 1, 0.0);
    bands.reset();
    for (auto* all : { &envelopes, &steadies, &partly[0], &partly[1], &partly[2] })
        for (auto& e : *all) e.reset();
    for (auto& t : tones) t.reset();
    lowSections = {};
    audioParts = keyParts = {};
    reliefState = {};
    quadrature = {};
    audioSteps = {};
    keySteps = {};
    square = {};
    spread = {};
    lifted = near = far = known = 0;
    heard = warm = recent = tallest = usual = 0;
    frozen = false;
    head = 0;
    fade = 1;
    glide = aim;
}

std::array<double, 3> Compressor::Parts::next (double x, const std::array<Cook, 4>& e, bool level)
{
    const auto twice = [&] (double v, size_t at, size_t filter) { return state[at + 1].next (state[at].next (v, e[filter]), e[filter]); };
    const double low = twice (x, 0, 0), rest = twice (x, 2, 1);
    const double middle = twice (rest, 4, 2), high = twice (rest, 6, 3);
    return { level ? low : twice (low, 8, 2) + twice (low, 10, 3), middle, high };
}

void Compressor::relieve (double* pair, double reduction)
{
    const double a = std::exp (std::max (0.0, reduction) * now.reliefShare * toLinear / 2), g = now.relief == 1 ? reliefWarp / std::sqrt (a) : now.relief == 3 ? reliefWarp * std::sqrt (a) : reliefWarp;
    const double k = now.relief == 2 ? 1 / (0.9 * a) : 1.41421356, z = 1 / (1 + g * (g + k));
    for (size_t c = 0; c < 2; ++c)
    {
        auto& s = reliefState[c];
        const double x = pair[c], v3 = x - s[1], v1 = z * (s[0] + g * v3), v2 = s[1] + g * v1;
        s = { 2 * v1 - s[0], 2 * v2 - s[1] };
        if (now.relief == 1) pair[c] = x + k * (a - 1) * v1 + (a * a - 1) * v2;
        else if (now.relief == 2) pair[c] = x + k * (a * a - 1) * v1;
        else pair[c] = a * a * x + k * (1 - a) * a * v1 + (1 - a * a) * v2;
    }
}

void Compressor::tick (double* io, const double* sense, int channels, Seen& seen)
{
    const auto k = (size_t) (head & mask), at = (size_t) ((head - ahead) & mask);
    const bool two = channels == 2, linkLows = lows && two, coded = two && now.target != Target::stereo, apart = coded && now.target == Target::apart;
    const auto& style = now.style;
    for (size_t c = 0; c < (size_t) channels; ++c)
    {
        line[c][k] = io[c];
        keys[c][k] = sense[c];
        if (linkLows) keys[c + 2][k] = sense[c + 2];
        if (style.dual) keys[c + 4][k] = sense[c + 4];
    }
    double delayed[2] {}, pair[2] {}, reduced[2] {};
    fade = std::min (1.0, fade + blend * 0.5);
    for (size_t c = 0; c < (size_t) channels; ++c)
    {
        delayed[c] = line[c][(size_t) ((head - delays[(size_t) spot]) & mask)];
        if (fade < 1) delayed[c] = line[c][(size_t) ((head - delays[(size_t) before]) & mask)] * (1 - fade) + delayed[c] * fade;
    }
    ++head;

    const double threshold = effectiveThreshold();
    speeds.start = threshold;
    const auto linked = [&] (double* v)
    {
        if (! two || apart) return;
        const double most = std::max (v[0], v[1]), share = coded ? 1 : now.link;
        for (int c = 0; c < 2; ++c) v[c] += share * (most - v[c]);
    };
    const auto loud = [&] (size_t i) { return level (std::abs (keys[i][at])); };
    if (style.split)
    {
        std::array<std::array<double, 3>, 2> parts {};
        double wanted[3][2] {};
        for (size_t c = 0; c < (size_t) channels; ++c)
        {
            const auto heardParts = keyParts[c].next (keys[c][at], edges, true);
            parts[c] = audioParts[c].next (delayed[c], edges, false);
            for (size_t b = 0; b < 3; ++b)
            {
                const double db = level (std::abs (heardParts[b]));
                seen.level = std::max (seen.level, db);
                wanted[b][c] = openwork::compressor::target (now, db, threshold);
            }
            delayed[c] = parts[c][0] + parts[c][1] + parts[c][2];
        }
        for (size_t b = 0; b < 3; ++b)
        {
            linked (wanted[b]);
            for (size_t c = 0; c < (size_t) channels; ++c)
            {
                const double r = std::clamp (partly[b][c].next (wanted[b][c], speeds, frozen) * glide.depth, -60.0, 120.0);
                pair[c] += parts[c][b] * gain (-r);
                if (std::abs (r) > std::abs (reduced[c])) reduced[c] = r;
            }
        }
    }
    else
    {
        double db[2] { -140, -140 }, floor[2] { threshold, threshold }, soften = 1;
        for (size_t c = 0; c < (size_t) channels; ++c)
        {
            db[c] = loud (c);
            if (style.dual) seen.level = std::max (seen.level, loud (c + 4));
            else if (! apart || c == 0) seen.level = std::max (seen.level, db[c]);
        }
        if (apart)
        {
            for (size_t c = 0; c < 2; ++c) spread[c] += widthPace * (keys[c][at] * keys[c][at] - spread[c]);
            const double side = level (std::sqrt (spread[1])), width = std::clamp (side - level (std::sqrt (spread[0])), -100.0, 24.0);
            seen.width = std::max (seen.width, width);
            if (now.filtered)
            {
                db[1] = width;
                floor[1] = now.widthThreshold;
                soften = std::clamp ((side + 80) / 20, 0.0, 1.0);
            }
        }
        if (style.loop)
        {
            if (linkLows)
            {
                const double other[2] { std::max (db[0], loud (3)), std::max (db[1], loud (2)) };
                for (int c = 0; c < 2; ++c) db[c] = other[c];
            }
            linked (db);
            for (size_t c = 0; c < (size_t) channels; ++c) reduced[c] = envelopes[c].loop (now, c == 1 && soften < 1 ? floor[c] + (db[c] - floor[c]) * soften : db[c], floor[c], speeds, frozen);
        }
        else
        {
            const auto path = [&] (const double* levels, double extra, std::array<Envelope, 2>& all, const Envelope::Speeds& pace)
            {
                double wanted[2] {};
                const bool fades = pace.law == Law::pump;
                for (int c = 0; c < channels; ++c) wanted[c] = openwork::compressor::target (now, fades ? all[(size_t) c].heard (levels[c], pace, frozen) : levels[c], floor[c] + extra);
                wanted[1] *= soften;
                if (linkLows && extra == 0)
                {
                    const double other[2] { openwork::compressor::target (now, loud (3), threshold), openwork::compressor::target (now, loud (2), threshold) };
                    for (int c = 0; c < 2; ++c) wanted[c] = std::max (wanted[c], other[c]);
                }
                linked (wanted);
                for (size_t c = 0; c < (size_t) channels; ++c)
                    if (const double r = fades ? all[c].take (wanted[c], pace) : all[c].next (wanted[c], pace, frozen); &all == &envelopes || r > reduced[c]) reduced[c] = r;
            };
            path (db, style.dual ? now.margin : 0, envelopes, speeds);
            if (style.dual)
            {
                double calm[2] { loud (4), two ? loud (5) : -140 };
                if (apart && now.filtered) calm[1] = db[1];
                path (calm, 0, steadies, steady);
            }
        }
        for (double& r : reduced) r = std::clamp (r * glide.depth, -60.0, 120.0);
        for (int c = 0; c < 2; ++c) pair[c] = delayed[c];
    }
    for (int c = 0; c < channels; ++c)
        if (auto& shown = apart && c == 1 ? seen.side : seen.down; std::abs (reduced[c]) > std::abs (shown)) shown = reduced[c];

    const auto colour = [&]
    {
        if (now.colour == Tone::none) return;
        for (size_t c = 0; c < (size_t) channels; ++c) pair[c] = tones[c].next (pair[c], now.colour, gain (now.drive - 6 + (now.colourGrows ? std::clamp (reduced[c], 0.0, 24.0) : 0)));
    };
    if (now.colourFirst) colour();
    if (coded)
    {
        const double m = (pair[0] + pair[1]) / 2, s = (pair[0] - pair[1]) / 2;
        const double a = movesMid (now.target) ? m * gain (-reduced[0]) : m, b = movesSide (now.target) ? s * gain (-reduced[1]) : s;
        pair[0] = a + b;
        pair[1] = a - b;
    }
    else
    {
        if (! style.split)
            for (int c = 0; c < channels; ++c) pair[c] *= gain (-reduced[c]);
        if (now.relief > 0) relieve (pair, std::max (reduced[0], reduced[1]));
    }
    if (! now.colourFirst) colour();
    double raised[2] { pair[0] * glide.middle, pair[1] * glide.middle };
    if (two && (coded || glide.middle != glide.sides))
    {
        const double m = (pair[0] + pair[1]) / 2, s = (pair[0] - pair[1]) / 2, a = ! coded || movesMid (now.target) ? m * glide.middle : m, b = ! coded || movesSide (now.target) ? s * glide.sides : s;
        raised[0] = a + b;
        raised[1] = a - b;
    }
    for (int c = 0; c < channels; ++c)
        io[c] = (now.removed ? delayed[c] - pair[c] : delayed[c] + glide.mix * (raised[c] - delayed[c]) + glide.dry * delayed[c]) * glide.output[c];
}

void Compressor::carry (const double* const* audio, int channels, int at, int count)
{
    const double start = gain (lifted);
    if (now.ride)
    {
        double power = 0;
        for (int c = 0; c < channels; ++c)
            for (int i = at; i < at + count; ++i) power += audio[c][i] * audio[c][i];
        power /= channels * count;
        const auto pace = [&] (double seconds) { return 1 - std::exp (-count / (seconds * rate)); };
        if (power > 1e-9)
        {
            known += count / rate;
            near += std::max (pace (0.4), std::min (1.0, count / (rate * known))) * (power - near);
        }
        if (power > 1e-9 && near > far * 0.01)
        {
            far += std::max (pace (12), std::min (1.0, count / (rate * known))) * (near - far);
            const double apart = 10 * std::log10 (far / near), goal = std::clamp (apart - std::clamp (apart, -rest, rest), -now.rideMost, now.rideMost);
            lifted += pace (0.5) * (goal - lifted);
        }
    }
    else if (lifted != 0) lifted = std::abs (lifted) < 1e-4 ? 0 : lifted * std::exp (-count / (0.05 * rate));
    const double step = (gain (lifted) - start) / count;
    for (int i = 0; i < count; ++i) lift[(size_t) i] = start + step * (i + 1);
}

void Compressor::hear (const double* const* side, int channels, int count)
{
    const double drive = gain (now.side);
    const bool carried = now.rideKey;
    const bool wide = channels == 2, difference = wide && (now.target == Target::side || now.target == Target::sideToMid);
    auto &l = heardKey[0], &r = heardKey[1];
    for (int n = 0; n < count; ++n)
    {
        const auto i = (size_t) n;
        const double d = carried ? drive * lift[i] : drive;
        l[i] = side[0][n] * d;
        r[i] = wide ? side[1][n] * d : 0;
        raw[i] = ! wide ? l[i] : (difference ? l[i] - r[i] : l[i] + r[i]) / 2;
    }
    if (! now.filtered) return;
    bands.process (l.data(), r.data(), count);
    if (! wide || (now.target == Target::stereo && now.difference == 1)) return;
    for (size_t i = 0; i < (size_t) count; ++i)
    {
        const double m = (l[i] + r[i]) / 2, s = (l[i] - r[i]) / 2;
        if (now.target == Target::stereo) { l[i] = m + s * now.difference; r[i] = m - s * now.difference; }
        else if (now.target == Target::apart) { l[i] = m; r[i] = s; }
        else l[i] = r[i] = hearsMid (now.target) ? m : s;
    }
}

void Compressor::sample (double* in, const double* key, int channels, Seen& seen)
{
    auto* moving = reinterpret_cast<double*> (&glide);
    const auto* goal = reinterpret_cast<const double*> (&aim);
    for (int i = 0; i < glides; ++i) moving[i] = std::abs (goal[i] - moving[i]) < 1e-9 ? goal[i] : moving[i] + blend * factor * (goal[i] - moving[i]);
    const bool two = channels == 2, apart = two && now.target == Target::apart && now.filtered, linkLows = lows && two, dual = now.style.dual;
    seen.key = ! two || apart ? key[0] : (key[0] + key[1]) / 2;
    double power = 0, sense[6] {};
    const auto smooth = [&] (size_t i, double x)
    {
        square[i] += average * (quadrature[i].power (x, turn) - square[i]);
        return std::sqrt (std::max (0.0, square[i]));
    };
    for (size_t c = 0; c < (size_t) channels; ++c)
    {
        in[c] *= glide.input[c];
        seen.in = std::max (seen.in, std::abs (in[c]));
        const double x = key[c], low = linkLows ? lowSections[c].next (x, below) : 0;
        const bool averaged = average > 0;
        sense[c] = averaged && ! dual ? smooth (c, x) : x;
        if (linkLows) sense[c + 2] = averaged ? smooth (c + 2, low) : low;
        if (dual) sense[c + 4] = smooth (c, x);
        if (! apart || c == 0) power += x * x / (apart ? 1 : channels);
    }
    if (power > 1e-10)
    {
        const double weight = power > heard * 0.01 ? 1 : 0.1;
        warm += weight;
        heard += weight * std::max (drift, 1 / std::max (1.0, warm)) * (power - heard);
    }
    if (now.pauses)
    {
        double whole = quadrature[4].power (key[0], turn);
        if (two && ! apart) whole = (whole + quadrature[5].power (key[1], turn)) / 2;
        recent += pausePace * (whole / 2 - recent);
    }
    frozen = now.pauses && recent < heard * 0.0005;
    if (now.autoAttack)
    {
        usual += crestPace * (power - usual);
        tallest = std::max (power, tallest + (power - tallest) * crestPace);
        const double crest = usual > 1e-20 ? std::clamp (tallest / usual, 2.0, 24.0) : usualCrest;
        speeds.a = now.attack * usualCrest / crest;
        speeds.attack = pole (speeds.a, inner, now.style.poles > 1 ? 3.88972 : std::numbers::ln10);
    }
    double a[2][16] {}, b[6][16] {};
    for (size_t c = 0; c < (size_t) channels; ++c)
    {
        audioSteps[c].up (in[c], stages, a[c]);
        for (size_t i : { c, c + 2, c + 4 })
            if (i < 2 || (i < 4 ? linkLows : dual)) keySteps[i].up (sense[i], stages, b[i]);
    }
    for (int i = 0; i < factor; ++i)
    {
        double x[2] { a[0][i], a[1][i] };
        const double y[6] { b[0][i], b[1][i], b[2][i], b[3][i], b[4][i], b[5][i] };
        tick (x, y, channels, seen);
        for (int c = 0; c < channels; ++c) a[c][i] = x[c];
    }
    for (size_t c = 0; c < (size_t) channels; ++c) in[c] = audioSteps[c].down (a[c], stages);
    if (now.listen)
        for (int c = 0; c < channels; ++c) in[c] = (apart ? (c == 0 ? key[0] + key[1] : key[0] - key[1]) : key[c]) * glide.output[c];
}
}
