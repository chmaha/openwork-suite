#include "Compressor.h"
#include <numbers>
#include <utility>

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

// Curves of the styles with a law of their own

namespace
{
constexpr double quietest = -72;
double steep (double ratio) { return ratio > endless ? 1 : 1 - 1 / ratio; }

double leaning (double attack)
{
    constexpr std::array<double, 13> at { 0.027, 0.07, 0.1426, 0.2, 0.28, 0.345, 0.45, 0.54, 0.62, 0.7, 0.8, 0.9, 1 }, by { 0, 0.703, 1, 1.186, 1.402, 1.557, 1.78, 1.95, 2.09, 2.22, 2.374, 2.517, 2.63 };
    const double x = std::cbrt (attack / 250);
    if (x <= at.front()) return by.front();
    for (size_t i = 1; i < at.size(); ++i)
        if (x < at[i]) return by[i - 1] + (by[i] - by[i - 1]) * (x - at[i - 1]) / (at[i] - at[i - 1]);
    return by.back();
}

double bow (const Settings& s, double over, double threshold)
{
    struct Row { double log, jump, line, curve; };
    static constexpr std::array<Row, 14> rows { { { 0, 0, 0, 0 }, { 0.0953, 0.018, 0.0853, 0 }, { 0.2231, 0.098, 0.1709, 0.00009 }, { 0.3185, 0.204, 0.217, 0.00025 }, { 0.4055, 0.325, 0.2504, 0.00043 }, { 0.6931, 0.937, 0.3098, 0.00157 }, { 1.0116, 1.396, 0.3252, 0.00337 }, { 1.2528, 1.727, 0.32, 0.00485 }, { 1.3863, 1.928, 0.3157, 0.0056 }, { 1.7918, 2.724, 0.2966, 0.00768 }, { 2.0794, 3.049, 0.2841, 0.00885 }, { 2.3026, 3.378, 0.2744, 0.00963 }, { 3.1946, 3.6, 0.2751, 0.01078 }, { 4.6052, 3.6, 0.2768, 0.01155 } } };
    const double x = std::log (std::clamp (s.ratio, 1.0, 100.0));
    size_t i = 1;
    while (i + 1 < rows.size() && x > rows[i].log) ++i;
    const auto &a = rows[i - 1], &b = rows[i];
    const double t = std::clamp ((x - a.log) / (b.log - a.log), 0.0, 1.0), jump = (a.jump + t * (b.jump - a.jump)) * std::max (0.0, -threshold) / 24, line = a.line + t * (b.line - a.line), curve = a.curve + t * (b.curve - a.curve);
    const auto open = [&] (double v) { return jump + v * (line + curve * v); };
    const double half = s.knee / 2;
    if (over <= -half) return 0;
    return over >= half ? open (over) : open (half) * std::pow ((over + half) / s.knee, 1 + 0.015 * s.knee);
}

double foot (double over)
{
    if (over <= -13) return 0;
    return 0.742 * (over < 0 ? std::pow (1 + over / 13, 1.7) : std::exp (-over / 1.9));
}

std::array<double, 4> valve (const Settings& s)
{
    const double r = std::log (std::clamp (s.ratio, 1.01, 100.0) - 1), k = s.knee / 18;
    return { std::exp (4.5459 + 2.0152 * r + 0.048973 * r * r + k * (0.16645 + 0.36472 * r)), 1.7274 + 0.037931 * r + 0.048583 * r * r + k * 1.0715 / (1 + 0.37572 * k),
             std::exp (4.6997 - 0.25392 * r - 0.45046 * k), std::exp (-k * (0.85012 - 0.036 * r) / (1 + 0.37068 * k)) };
}

double valveWish (const std::array<double, 4>& v, double output, double threshold)
{
    const double over = output - threshold * v[3];
    if (over <= 0) return 0;
    const double f = v[0] * std::pow (over, v[1]);
    return f / (1 + f / v[2]);
}

double classicWish (double ratio, double over)
{
    if (over <= 0) return 0;
    const double room = std::min (ratio, 100.0) - 1, z = room * over, late = room / 1.3;
    return 2 * (z - 0.95 / (1 + late * late * late) * (1 - std::exp (-z / 0.95)));
}

template <typename Wish>
double balance (Wish&& wish)
{
    double low = 0, high = 120;
    for (int i = 0; i < 44; ++i)
    {
        const double middle = (low + high) / 2;
        (wish (middle) > middle ? low : high) = middle;
    }
    return (low + high) / 2;
}
}

double bandTarget (const Settings& s, double level, double threshold, int band)
{
    static constexpr std::array<double, 3> starts { 0.5, 2.5, -2 };
    const double hard = band == 2 ? s.ratio : std::max (1.0, s.ratio / 1.5), x = std::log (std::clamp (s.ratio, 1.0, 100.0));
    const double lift = s.ratio > 1 ? 1 - std::exp (-(0.3 * x + 0.08 * std::exp (-x))) : 0, base = 0.2262 * std::max (0.0, threshold + 36) * steep (s.ratio) * leaning (s.attack);
    const double down = cap (base + (s.ratio > endless ? 1 : steep (hard)) * knee (level - threshold - starts[(size_t) band], s.knee), s.range, s.knee);
    return down - cap (lift * knee (threshold - 7 - std::max (level, quietest), s.knee), s.range, s.knee);
}

double target (const Settings& s, double level, double threshold)
{
    const double over = level - threshold;
    switch (s.style.law)
    {
        case Law::smooth: return cap (bow (s, over, threshold), s.range, s.knee);
        case Law::electro:
        {
            const double plain = knee (over, s.knee);
            return cap (steep (s.ratio) * (plain + foot (over) * std::exp (-(plain - std::max (0.0, over)) / 1.9)), s.range, s.knee);
        }
        case Law::vocal: return cap (toLog * std::log1p (std::max (0.0, gain (-threshold) - 1) * gain (level)), s.range, s.knee);
        case Law::lift: return 0.3768 * std::max (0.0, threshold + 36) * steep (s.ratio) * leaning (s.attack) - cap (steep (s.ratio) * knee (threshold - std::max (level, quietest) - s.knee / 2, s.knee), s.range, s.knee);
        case Law::classic: return balance ([&] (double r) { return cap (classicWish (s.ratio, over - r), s.range, s.knee); });
        case Law::valve: return balance ([&, v = valve (s)] (double r) { return cap (valveWish (v, gain (level - r), gain (threshold)), s.range, s.knee); });
        case Law::three: return bandTarget (s, level, threshold, 1);
        default: break;
    }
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
        case Law::open:
        {
            const double x = 1 - gain (-v);
            if (x >= turn)
            {
                turn += k (0.4092 * a + 0.02) * (x - turn);
                peak = std::max (peak - 0.001993 * std::exp (-r / 1189) * step, std::min (std::max (0.0, turn - 0.07304), peak + step / 129.3));
            }
            else
            {
                turn += k (std::max (0.02, 0.4514 * r - 3.22)) * (x - turn);
                peak = std::max (0.0, peak - 0.001993 * std::exp (-r / 1189) * step);
            }
            first = -level (1 - std::max (turn, peak));
            break;
        }
        case Law::smooth:
        case Law::electro:
        {
            const bool soft = s.law == Law::smooth;
            if (v >= first)
            {
                const double q = soft ? -0.0895 : -0.3895, ms = soft ? 1.198 * std::pow (a + 0.02, 0.8084) : 5.357 * std::pow (a + 0.02, 0.8801);
                first = straighten (q, bend (q, first) + k (ms) * (bend (q, v) - bend (q, first)));
            }
            else
            {
                const double q = soft ? 0.1672 : 0.2134, ms = soft ? std::max (0.3, 1.049 * r - 4.122) : 0.993 * r + 4.11;
                first = straighten (q, bend (q, first) + k (ms) * (bend (q, v) - bend (q, first)));
            }
            break;
        }
        case Law::vocal:
        {
            const double x = 1 - gain (-v);
            slow += k (x > slow ? 118.3 : 220.6 + 0.035 * r) * (x - slow);
            middle += k (x > middle ? 99.05 : 232.4 + 0.07105 * r) * (x - middle);
            peak += k (2.444) * (middle - peak);
            if (x >= turn) turn += k (0.6928 * a + 0.02) * (x - turn);
            else turn += k (18.67 + 945.2 * std::pow (std::max (0.0, peak), 5.465)) * (std::max (x, std::min (turn, slow)) - turn);
            first = -level (1 - turn);
            break;
        }
        case Law::lift:
            if (v >= first)
            {
                first += k (0.4906 * a + 0.02) * (v - first);
                turn = 0;
            }
            else
            {
                turn += k (21) * (1 - turn);
                first += turn * k (41.83 * std::pow (r, 0.4011)) * (v - first);
            }
            break;
        default: break;
    }
    return first;
}

double Envelope::ease (Speeds& s)
{
    const double pace = push (s, first);
    if (s.automatic)
    {
        lasting += (1 - std::exp (-1 / (400 * s.ms))) * (first - lasting);
        s.r *= 0.5 + 2.5 * (std::abs (first) > 0.01 ? std::clamp (lasting / first, 0.0, 1.0) : 0);
    }
    return pace;
}

double Envelope::listen (double db, const Speeds& s, double pace)
{
    const double step = pace / s.ms, a = s.a, r = s.r;
    const auto k = [&] (double ms) { return 1 - std::exp (-step / ms); };
    if (s.law == Law::classic)
    {
        constexpr double share = 0.325;
        const double fa = k (1.934 * std::pow (a + 0.02, 0.8476) + 0.05), fr = k (std::max (0.5, 10.75 + 0.645 * r - 4.41 * std::sqrt (a))), ma = k (125.7 * std::pow (a + 1.385, 1.095)), mr = k (1270);
        const double over = db - s.start, wish = classicWish (s.ratio, over - turn - slow);
        const double fast = wish * share > turn ? fa : fr, calm = wish * (1 - share) > slow ? ma : mr, full = 2 * (std::min (s.ratio, 100.0) - 1);
        const double left = (over - (1 - fast) * turn - (1 - calm) * slow) / (1 + full * (fast * share + calm * (1 - share)));
        const double now = classicWish (s.ratio, left);
        turn += fast * (now * share - turn);
        slow += calm * (now * (1 - share) - slow);
        return first = turn + slow;
    }
    const double output = gain (db - first), threshold = gain (s.start), wish = valveWish (s.valve, output, threshold);
    if (wish <= first) return first += k (std::max (0.3, 0.2507 * r - 1.2)) * (wish - first);
    const double speed = k (3.9 * std::pow (a, 0.64) + 0.3), over = std::max (1e-9, output - threshold * s.valve[3]), pull = wish * (1 - wish / s.valve[2]) * s.valve[1] * output / over * toLinear;
    return first += speed * (wish - first) / (1 + speed * std::max (0.0, pull));
}

double Envelope::loudness (double db, const Speeds& given, double rise, double fall, bool frozen)
{
    Speeds s = given;
    const double x = gain (keep (db, s.hold));
    if (frozen && x < turn) return level (turn);
    const double step = ease (s) / s.ms;
    turn += (1 - std::exp (-step / (x > turn ? rise * s.a + 0.02 : std::max (0.3, fall * s.r)))) * (x - turn);
    return level (turn);
}

double Envelope::heard (double db, const Speeds& given, bool frozen)
{
    Speeds s = given;
    const double x = gain (keep (db, s.hold));
    if (frozen && x < turn) return level (turn);
    const double step = ease (s) / s.ms;
    const auto k = [&] (double ms) { return ms <= 1e-6 ? 1 : 1 - std::exp (-step / ms); };
    peak = x > peak ? x : peak + k (5.256 + 0.2659 * s.r) * (x - peak);
    middle = peak > middle ? peak : middle + k (11.35 + 0.2342 * s.r) * (peak - middle);
    turn = middle > turn ? turn + k ((s.a + 0.045) / natural) * (middle - turn) : middle;
    return level (turn);
}

double Envelope::next (double wanted, Speeds s, bool frozen)
{
    if (frozen && wanted < fast) return s.poles < 2 ? first : second;
    const double pace = s.law != Law::plain ? ease (s) : push (s, first);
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
    if (s.law != Law::plain)
    {
        const double before = first, quick = turn, calm = slow, pace = ease (s);
        s.start = threshold;
        listen (keep (level, s.hold), s, pace);
        if (frozen && first < before)
        {
            first = before;
            turn = quick;
            slow = calm;
        }
        return second = std::min (first, settings.range);
    }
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
    if (s.law == Law::lift || s.law == Law::three) return s.hold + 3 * s.r * s.ms;
    if (s.law != Law::plain)
    {
        Envelope copy = *this;
        copy.clear();
        double passed = 0;
        for (int i = 0; i < 6000 && copy.first > goal; ++i)
        {
            const double part = std::max (0.5 * s.ms, 0.005 * passed);
            Speeds wide = s;
            wide.hold = 0;
            wide.ms = s.ms / part;
            if (s.law == Law::pump) copy.first = std::max (0.0, s.slope * (copy.heard (-140, wide, false) - s.start));
            else if (loops) copy.listen (-140, wide, copy.ease (wide));
            else copy.next (0, wide, false);
            passed += part;
        }
        return s.hold + passed;
    }
    push (s, first);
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
    while (size < (1 << finest) * ((int) std::ceil (rooms.back() * rate / 1000) + 1)) size *= 2;
    for (size_t c = 0; c < 2; ++c)
    {
        line[c].assign ((size_t) size, 0);
        for (size_t k : { c, c + 2, c + 4 }) keys[k].assign ((size_t) size, 0);
    }
    bands.prepare (rate);
    spread.prepare (rate);
    for (auto& k : kept) k.assign ((size_t) spread.latency(), 0);
    for (auto& p : pieceLine) for (auto& l : p) l.assign ((size_t) std::ceil (rooms.back() * rate / 1000) + 2, 0);
    turn = Quadrature::factors (30 / rate);
    arrange (now.oversample);
}

void Compressor::arrange (int oversample)
{
    stages = std::clamp (oversample, 0, finest);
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
    double kept = 0;
    for (const auto& part : lasting) for (const auto& m : part) kept = std::max (kept, m.kept);
    if (now.linger && kept > 0.1 * most) longest = std::max (longest, now.letGo * inner / 1000 * std::log10 (kept / (0.1 * most)));
    return longest * 1000 / inner + 2.5 * now.style.average;
}

void Compressor::set (const Settings& s)
{
    now = s;
    if (s.style.split) now.target = Target::stereo;
    if (s.attackShape > 0) now.style.poles = s.attackShape;
    const bool changes = std::exchange (spreads, spreadsOut (now)) != spreads;
    if (line[0].empty()) return;
    if (changes) reset();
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
    speeds = { pole (s.attack, inner, y.poles > 1 ? 3.88972 : std::numbers::ln10), pole (release, inner), pole (release * slow, inner), pole (release * charge, inner), share, 20 / (std::max (1.0, release) * inner / 1000), (int) ((s.hold + held + calm) * inner / 1000), y.poles, y.line && ! s.autoRelease, s.inertia, false, y.law, inner / 1000, s.attack, s.release, s.ratio > endless ? 1 : 1 - 1 / s.ratio };
    speeds.ratio = s.ratio;
    speeds.automatic = s.autoRelease;
    speeds.valve = valve (s);
    steady = { pole (150 + 3 * s.attack, inner), pole (s.steady, inner), 0, 0, 0, 0, (int) ((s.hold + y.still + calm) * inner / 1000), 1, false, s.inertia, true };
    buildPace = 1 - pole (s.build, inner, 3.88972);
    letGoPace = 1 - pole (s.letGo, inner);
    average = y.average > 0 ? 1 - pole (y.average, rate, 1) : 0;
    crestPace = 1 - pole (200, rate, 1);
    pausePace = 1 - pole (3, rate, 1);
    const double look = s.room < 0 ? s.look : std::min (s.look, rooms[(size_t) std::min (s.room, 3)]);
    if (const int wanted = s.room < 0 ? room (look) : std::min (s.room, 3); wanted != spot)
    {
        before = spot;
        spot = wanted;
        fade = 0;
    }
    ahead = std::max (0, delays[(size_t) spot] - (int) std::round (look * inner / 1000));
    for (int i = 0; i < sideBands; ++i) bands.setBand (i, s.bands[(size_t) i]);
    lows = s.target == Target::stereo && ! y.split && s.link < 1 && s.linkBelow > 0;
    below = Cook::highCut (std::max (s.linkBelow, 1.0), 0.70710678, rate);
    widthPace = 1 - std::exp (-1000 / (20 * inner));
    drift = 1 - std::exp (-1 / (3.0 * rate));
    const double cuts[] { y.law == Law::three ? 90.0 : 150.0, 2500 };
    for (size_t i = 0; i < 2; ++i)
    {
        edges[2 * i] = Cook::highCut (cuts[i], 0.70710678, inner);
        edges[2 * i + 1] = Cook::lowCut (cuts[i], 0.70710678, inner);
    }
    if (spreads) spread.set ({ s.places, effectiveThreshold(), 12, s.relief, s.reliefHz, s.reliefShare, s.link, s.target != Target::stereo, s.target == Target::apart });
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
    aim.only = s.only;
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
    widths = {};
    clearPlaces();
    lifted = near = far = known = 0;
    lasting = {};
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

double Compressor::linger (Memory& m, double reduction) const
{
    const double wanted = std::max (0.0, reduction);
    if (now.linger)
    {
        if (wanted > m.near) m.near += buildPace * (wanted - m.near);
        else if (! frozen) m.near = wanted;
        if (m.near > m.kept) m.kept += buildPace * (m.near - m.kept);
        else if (! frozen) m.kept += letGoPace * (wanted - m.kept);
    }
    else if (m.kept > 0 || m.near > 0) m = { 0, m.kept < 1e-5 ? 0 : m.kept * (1 - blend) };
    return reduction + std::max (0.0, m.kept - wanted);
}

void Compressor::measure (int stage, int channels, Seen& seen, double pairing)
{
    const double io[2] { many[0][stage], many[1][stage] }, sense[6] { manyKeys[0][stage], manyKeys[1][stage], manyKeys[2][stage], manyKeys[3][stage], manyKeys[4][stage], manyKeys[5][stage] };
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
    step = {};
    auto& delayed = step.delayed;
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
        const double most = std::max (v[0], v[1]), share = coded ? 1 : now.link * pairing;
        for (int c = 0; c < 2; ++c) v[c] += share * (most - v[c]);
    };
    const auto loud = [&] (size_t i) { return level (std::abs (keys[i][at])); };
    if (style.split)
    {
        auto& parts = step.parts;
        auto& wanted = step.goal;
        for (size_t c = 0; c < (size_t) channels; ++c)
        {
            const auto heardParts = keyParts[c].next (keys[c][at], edges, true);
            parts[c] = audioParts[c].next (delayed[c], edges, false);
            for (size_t b = 0; b < 3; ++b)
            {
                const double db = level (std::abs (heardParts[b]));
                seen.level = std::max (seen.level, db);
                wanted[b][c] = style.law == Law::three ? bandTarget (now, partly[b][c].loudness (db, speeds, b == 2 ? 0.08 : 0.16, b == 2 ? 0.1 : 0.2, frozen), threshold, (int) b) : openwork::compressor::target (now, db, threshold);
            }
            delayed[c] = parts[c][0] + parts[c][1] + parts[c][2];
        }
        for (auto& w : wanted) linked (w);
        return;
    }
    double db[2] { -140, -140 };
    auto& floor = step.floor;
    auto& soften = step.soften;
    floor[0] = floor[1] = threshold;
    for (size_t c = 0; c < (size_t) channels; ++c)
    {
        db[c] = loud (c);
        if (style.dual) seen.level = std::max (seen.level, loud (c + 4));
        else if (! apart || c == 0) seen.level = std::max (seen.level, db[c]);
    }
    if (apart)
    {
        for (size_t c = 0; c < 2; ++c) widths[c] += widthPace * (keys[c][at] * keys[c][at] - widths[c]);
        const double side = level (std::sqrt (widths[1])), width = std::clamp (side - level (std::sqrt (widths[0])), -100.0, 24.0);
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
        for (size_t c = 0; c < 2; ++c) step.goal[0][c] = db[c];
        return;
    }
    const auto path = [&] (const double* levels, double extra, std::array<Envelope, 2>& all, const Envelope::Speeds& pace, double (&wanted)[2])
    {
        const bool fades = pace.law == Law::pump;
        for (int c = 0; c < channels; ++c) wanted[c] = openwork::compressor::target (now, fades ? all[(size_t) c].heard (levels[c], pace, frozen) : levels[c], floor[c] + extra);
        wanted[1] *= soften;
        if (linkLows && extra == 0)
        {
            const double other[2] { openwork::compressor::target (now, loud (3), threshold), openwork::compressor::target (now, loud (2), threshold) };
            for (int c = 0; c < 2; ++c) wanted[c] = std::max (wanted[c], other[c]);
        }
        linked (wanted);
    };
    path (db, style.dual ? now.margin : 0, envelopes, speeds, step.goal[0]);
    if (style.dual)
    {
        double calm[2] { loud (4), two ? loud (5) : -140 };
        if (apart && now.filtered) calm[1] = db[1];
        path (calm, 0, steadies, steady, step.goal[1]);
    }
}

void Compressor::act (int stage, int channels, Seen& seen)
{
    const bool two = channels == 2, coded = two && now.target != Target::stereo, apart = parted (channels);
    const auto& style = now.style;
    const auto& delayed = step.delayed;
    double pair[2] {}, reduced[2] {};
    if (role == Bond::Part::idle)
    {
        for (int c = 0; c < channels; ++c) many[c][stage] = now.removed ? 0 : delayed[c] * glide.output[c];
        lately = 0;
        return;
    }
    if (style.split)
    {
        const auto& parts = step.parts;
        auto& wanted = step.goal;
        for (size_t b = 0; b < 3; ++b)
            for (size_t c = 0; c < (size_t) channels; ++c)
            {
                const double r = std::clamp (linger (lasting[b][c], style.law == Law::three ? partly[b][c].take (wanted[b][c], speeds) : partly[b][c].next (wanted[b][c], speeds, frozen)) * glide.depth, -60.0, 120.0);
                pair[c] += parts[c][b] * gain (-r);
                if (std::abs (r) > std::abs (reduced[c])) reduced[c] = r;
            }
    }
    else
    {
        const auto& goal = step.goal;
        const double soften = step.soften;
        const auto& floor = step.floor;
        if (style.loop)
            for (size_t c = 0; c < (size_t) channels; ++c) reduced[c] = envelopes[c].loop (now, c == 1 && soften < 1 ? floor[c] + (goal[0][c] - floor[c]) * soften : goal[0][c], floor[c], speeds, frozen);
        else
            for (size_t c = 0; c < (size_t) channels; ++c)
            {
                reduced[c] = speeds.law == Law::pump ? envelopes[c].take (goal[0][c], speeds) : envelopes[c].next (goal[0][c], speeds, frozen);
                if (style.dual) reduced[c] = std::max (reduced[c], steadies[c].next (goal[1][c], steady, frozen));
            }
        for (size_t c = 0; c < (size_t) channels; ++c) reduced[c] = std::clamp (linger (lasting[0][c], reduced[c]) * glide.depth, -60.0, 120.0);
        for (int c = 0; c < 2; ++c) pair[c] = delayed[c];
    }
    lately = channels == 2 && std::abs (reduced[1]) > std::abs (reduced[0]) ? reduced[1] : reduced[0];
    for (int c = 0; c < channels; ++c)
        if (auto& shown = apart && c == 1 ? seen.side : seen.down; std::abs (reduced[c]) > std::abs (shown)) shown = reduced[c];

    const auto colour = [&]
    {
        if (now.colour == Tone::none) return;
        for (size_t c = 0; c < (size_t) channels; ++c) pair[c] = tones[c].next (pair[c], now.colour, gain (now.drive - 6 + (now.colourGrows ? std::clamp (reduced[c], 0.0, 24.0) : 0)));
    };
    if (now.colourFirst) colour();
    const auto rest = [&] (double g) { return 1 + (g - 1) * (1 - glide.only); };
    if (coded)
    {
        const double m = (pair[0] + pair[1]) / 2, s = (pair[0] - pair[1]) / 2, first = gain (-reduced[0]), second = gain (-reduced[1]);
        const double a = m * (movesMid (now.target) ? first : rest (second)) + (movesMid (now.target) ? moved (0, stage, reduced[0]) : (1 - glide.only) * moved (0, stage, reduced[1]));
        const double b = s * (movesSide (now.target) ? second : rest (first)) + (movesSide (now.target) ? moved (1, stage, reduced[1]) : (1 - glide.only) * moved (1, stage, reduced[0]));
        pair[0] = a + b;
        pair[1] = a - b;
    }
    else
    {
        if (! style.split)
            for (int c = 0; c < channels; ++c) pair[c] = pair[c] * gain (-reduced[c]) + moved ((size_t) c, stage, reduced[c]);
        if (now.relief > 0 && ! spreads) relieve (pair, std::max (reduced[0], reduced[1]));
    }
    if (! now.colourFirst) colour();
    double raised[2] { pair[0] * glide.middle, pair[1] * glide.middle };
    if (two && (coded || glide.middle != glide.sides))
    {
        const double m = (pair[0] + pair[1]) / 2, s = (pair[0] - pair[1]) / 2, a = m * (! coded || movesMid (now.target) ? glide.middle : rest (glide.sides)), b = s * (! coded || movesSide (now.target) ? glide.sides : rest (glide.middle));
        raised[0] = a + b;
        raised[1] = a - b;
    }
    for (int c = 0; c < channels; ++c)
        many[c][stage] = (now.removed ? delayed[c] - pair[c] : delayed[c] + glide.mix * (raised[c] - delayed[c]) + glide.dry * delayed[c]) * glide.output[c];
}

double Compressor::power (const double* const* audio, int channels, int at, int count)
{
    double sum = 0;
    for (int c = 0; c < channels; ++c)
        for (int i = at; i < at + count; ++i) sum += audio[c][i] * audio[c][i];
    return sum / (channels * count);
}

void Compressor::carry (double power, int count)
{
    const double start = gain (lifted);
    if (now.ride)
    {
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
    for (int i = 0; i < count; ++i) lift[(size_t) i] = told[(size_t) i] = start + step * (i + 1);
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
        else
        {
            const double part = hearsMid (now.target) ? m : s, other = (1 - glide.only) * (m + s - part);
            l[i] = part + other;
            r[i] = part - other;
        }
    }
}

void Compressor::clearPlaces()
{
    if (kept[0].empty()) return;
    spread.reset();
    for (auto& k : kept) std::fill (k.begin(), k.end(), 0);
    for (auto& p : pieceLine) for (auto& l : p) std::fill (l.begin(), l.end(), 0);
    pieces = {};
    piece = {};
    pieceSteps = {};
    keptAt = pieceHead = 0;
}

// Splits the sound by how much of the reduction each frequency should take, and holds back all that goes with it

void Compressor::scatter (std::span<Compressor* const> all, const Pointers* audio, const int* channels, const Bond& bond, int at, int count)
{
    std::array<Spread*, 16> list {};
    std::array<double, 16> reductions {};
    std::array<bool, 16> joins {};
    for (size_t g = 0; g < all.size(); ++g)
    {
        list[g] = &all[g]->spread;
        reductions[g] = all[g]->lately;
        joins[g] = all[g]->role == Bond::Part::joins;
    }
    for (int done = 0; done < count;)
    {
        const int n = std::min (count - done, list[0]->room());
        for (size_t g = 0; g < all.size(); ++g)
        {
            auto& one = *all[g];
            const bool two = channels[g] > 1, coded = two && one.now.target != Target::stereo;
            double sound[2][chunk];
            for (int c = 0; c < channels[g]; ++c)
                for (int i = 0; i < n; ++i) sound[c][i] = audio[g][(size_t) c][at + done + i] * (one.role == Bond::Part::idle ? 1 : one.lift[(size_t) (done + i)]);
            const double *from[] { sound[0], sound[1] }, *side[] { one.heardKey[0].data() + done, one.heardKey[1].data() + done };
            one.spread.feed (from, side, channels[g], n);
            std::array<std::array<const double*, 2>, Spread::parts> out;
            one.spread.next (n, out);
            for (int i = 0; i < n; ++i)
            {
                const auto to = (size_t) (done + i);
                double whole[2] {};
                for (size_t p = 0; p < (size_t) Spread::parts; ++p)
                    for (size_t c = 0; c < 2; ++c)
                    {
                        whole[c] += out[p][c][i];
                        if (p != 2) one.pieces[p < 2 ? p : p - 1][c][to] = out[p][c][i];
                    }
                audio[g][0][at + (int) to] = coded ? whole[0] + whole[1] : whole[0];
                if (two) audio[g][1][at + (int) to] = coded ? whole[0] - whole[1] : whole[1];
                double* late[] { &one.heardKey[0][to], &one.heardKey[1][to], &one.raw[to], &one.told[to] };
                for (size_t k = 0; k < one.kept.size(); ++k) std::swap (*late[k], one.kept[k][(size_t) one.keptAt]);
                one.keptAt = (one.keptAt + 1) % (int) one.kept[0].size();
            }
        }
        Spread::turn ({ list.data(), all.size() }, channels, joins.data(), bond.all(), reductions.data());
        done += n;
    }
    for (auto* one : all) one->lift.fill (1);
}

double Compressor::moved (size_t slot, int stage, double reduction) const
{
    if (! spreads || reduction <= 0) return 0;
    const double even = gain (-reduction);
    double sum = 0;
    for (size_t p = 0; p < extras; ++p) sum += manyPieces[p][slot][stage] * (gain (-reduction * multiples[p]) - even);
    return sum;
}

void Compressor::sample (double* in, const double* key, int channels, Seen& seen)
{
    open (in, key, channels, seen);
    weigh (in, channels);
    for (int i = 0; i < factor; ++i)
    {
        measure (i, channels, seen, 1);
        act (i, channels, seen);
    }
    close (in, key, channels);
}

// Several pairs of speakers

Compressor::Seen Compressor::sample (std::span<Compressor* const> all, const Pointers* audio, const int* channels, const Bond& bond, int at, int n)
{
    constexpr size_t most = 16;
    double in[most][2] {}, key[most][2] {};
    Seen seen[most], whole;
    const auto i = (size_t) n;
    const double share = bond.all();
    double loudest = 0, sum = 0;
    for (size_t g = 0; g < all.size(); ++g)
    {
        auto& one = *all[g];
        const bool joins = one.role == Bond::Part::joins;
        const double lift = one.role == Bond::Part::idle ? 1 : one.lift[i];
        for (size_t c = 0; c < (size_t) channels[g]; ++c) { in[g][c] = audio[g][c][at + n] * lift; key[g][c] = one.heardKey[c][i]; }
        seen[g].raw = one.raw[i];
        seen[g].lift = one.role == Bond::Part::idle ? 1 : one.told[i];
        one.pick (n);
        one.open (in[g], key[g], channels[g], seen[g]);
        if (joins) { loudest = std::max (loudest, one.strength); sum = std::max (sum, one.whole); }
    }
    for (size_t g = 0; g < all.size(); ++g)
    {
        auto& one = *all[g];
        if (one.role == Bond::Part::joins && share > 0) { one.strength += share * (loudest - one.strength); one.whole += share * (sum - one.whole); }
        one.weigh (in[g], channels[g]);
    }
    const bool relative = all[0]->now.style.loop && ! all[0]->now.style.split;
    for (int step = 0; step < all[0]->factor; ++step)
    {
        for (size_t g = 0; g < all.size(); ++g) all[g]->measure (step, channels[g], seen[g], bond.pairs());
        for (int slot = 0; share > 0 && slot < all[0]->slots(); ++slot)
        {
            double top[2] { -1e9, -1e9 };
            const auto each = [&] (auto&& what)
            {
                for (size_t g = 0; g < all.size(); ++g)
                    for (int c = 0; c < channels[g] && all[g]->role == Bond::Part::joins; ++c) what (all[g]->step.goal[slot][c], top[all[g]->parted (channels[g]) ? c : 0], relative ? all[g]->step.floor[c] : 0);
            };
            each ([] (double goal, double& most, double floor) { most = std::max (most, goal - floor); });
            each ([share] (double& goal, double most, double floor) { goal += share * (most + floor - goal); });
        }
        for (size_t g = 0; g < all.size(); ++g) all[g]->act (step, channels[g], seen[g]);
    }
    bool first = true;
    for (size_t g = 0; g < all.size(); ++g)
    {
        auto& one = *all[g];
        one.close (in[g], key[g], channels[g]);
        for (size_t c = 0; c < (size_t) channels[g]; ++c) audio[g][c][at + n] = in[g][c];
        if (one.role == Bond::Part::idle) continue;
        const auto& was = seen[g];
        if (std::abs (was.down) > std::abs (whole.down)) whole.down = was.down;
        if (std::abs (was.side) > std::abs (whole.side)) whole.side = was.side;
        whole.level = std::max (whole.level, was.level);
        whole.in = std::max (whole.in, was.in);
        whole.width = std::max (whole.width, was.width);
        whole.raw += was.raw;
        whole.key += was.key;
        if (std::exchange (first, false)) whole.lift = was.lift;
    }
    return whole;
}

void Compressor::open (double* in, const double* key, int channels, Seen& seen)
{
    auto* moving = reinterpret_cast<double*> (&glide);
    const auto* goal = reinterpret_cast<const double*> (&aim);
    for (int i = 0; i < glides; ++i) moving[i] = std::abs (goal[i] - moving[i]) < 1e-9 ? goal[i] : moving[i] + blend * factor * (goal[i] - moving[i]);
    const bool two = channels == 2, apart = two && now.target == Target::apart && now.filtered, linkLows = lows && two, dual = now.style.dual;
    seen.key = ! two || apart ? key[0] : (key[0] + key[1]) / 2;
    double power = 0;
    std::fill (std::begin (sense), std::end (sense), 0.0);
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
    strength = power;
    if (! now.pauses) return;
    whole = quadrature[4].power (key[0], turn);
    if (two && ! apart) whole = (whole + quadrature[5].power (key[1], turn)) / 2;
}

void Compressor::weigh (const double* in, int channels)
{
    const double power = strength;
    const bool linkLows = lows && channels == 2, dual = now.style.dual;
    if (power > 1e-10)
    {
        const double weight = power > heard * 0.01 ? 1 : 0.1;
        warm += weight;
        heard += weight * std::max (drift, 1 / std::max (1.0, warm)) * (power - heard);
    }
    if (now.pauses) recent += pausePace * (whole / 2 - recent);
    frozen = now.pauses && recent < heard * 0.0005;
    if (now.autoAttack)
    {
        usual += crestPace * (power - usual);
        tallest = std::max (power, tallest + (power - tallest) * crestPace);
        const double crest = usual > 1e-20 ? std::clamp (tallest / usual, 2.0, 24.0) : usualCrest;
        speeds.a = now.attack * usualCrest / crest;
        speeds.attack = pole (speeds.a, inner, now.style.poles > 1 ? 3.88972 : std::numbers::ln10);
    }
    if (spreads)
    {
        const bool coded = channels == 2 && now.target != Target::stereo;
        const int size = (int) pieceLine[0][0].size();
        const auto late = [&] (int place) { return (size_t) ((pieceHead - delays[(size_t) place] / factor + size) % size); };
        for (size_t p = 0; p < extras; ++p)
        {
            auto& x = piece[p];
            if (coded) x = { ((x[0] + x[1]) * glide.input[0] + (x[0] - x[1]) * glide.input[1]) / 2, ((x[0] + x[1]) * glide.input[0] - (x[0] - x[1]) * glide.input[1]) / 2 };
            else for (size_t c = 0; c < 2; ++c) x[c] *= glide.input[c];
            for (size_t c = 0; c < (size_t) channels; ++c)
            {
                auto& l = pieceLine[p][c];
                l[(size_t) pieceHead] = x[c];
                double v = l[late (spot)];
                if (fade < 1) v = l[late (before)] * (1 - fade) + v * fade;
                pieceSteps[p][c].up (v, stages, manyPieces[p][c]);
            }
        }
        pieceHead = (pieceHead + 1) % size;
    }
    for (size_t c = 0; c < (size_t) channels; ++c)
    {
        audioSteps[c].up (in[c], stages, many[c]);
        for (size_t i : { c, c + 2, c + 4 })
            if (i < 2 || (i < 4 ? linkLows : dual)) keySteps[i].up (sense[i], stages, manyKeys[i]);
    }
}

void Compressor::close (double* in, const double* key, int channels)
{
    const bool apart = channels == 2 && now.target == Target::apart && now.filtered;
    for (size_t c = 0; c < (size_t) channels; ++c) in[c] = audioSteps[c].down (many[c], stages);
    if (now.listen)
        for (int c = 0; c < channels; ++c) in[c] = role == Bond::Part::idle ? 0 : (apart ? (c == 0 ? key[0] + key[1] : key[0] - key[1]) : key[c]) * glide.output[c];
}
}
