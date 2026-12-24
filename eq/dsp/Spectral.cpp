#include "Spectral.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace openwork::eq
{
void Spectral::prepare (double sampleRate)
{
    rate = sampleRate;
    for (int i = 0; i < resolutions; ++i) ffts[(size_t) i] = Fft (sizeFor (i));
    display = std::vector<std::atomic<double>> ((size_t) sizeFor (resolutions - 1) / 2 + 1);
    const int was = chosen;
    choose (resolutions - 1);
    choose (was);
}

void Spectral::choose (int resolution)
{
    chosen = std::clamp (resolution, 0, resolutions - 1);
    size = sizeFor (chosen);
    hop = hopFor (chosen);
    window.resize ((size_t) size);
    const int recent = (int) (size * tuning.recent), past = size - recent;
    double total = 0;
    for (int i = 0; i < size; ++i)
    {
        window[(size_t) i] = 0.5 - 0.5 * std::cos (std::numbers::pi * (i < past ? (double) i / past : (double) (size - i) / recent));
        total += window[(size_t) i];
    }
    scale = 4 / (total * total);
    frame.resize ((size_t) size);
    for (int i = 0; i < size; ++i) frame[(size_t) i] = std::sin (std::numbers::pi * (i + 0.5) / size);
    for (auto& v : late) v.assign ((size_t) latency(), 0);
    for (auto& v : sum) v.assign ((size_t) size, 0);
    const auto n = (size_t) bins();
    for (auto& r : ring) r.assign ((size_t) size, 0);
    for (auto* set : { &main, &other, &curves })
        for (auto& v : *set) v.assign (n, 0);
    for (auto* set : { &weight, &held, &offset, &muted })
        for (auto& v : *set) v.assign (n, 0);
    work.assign ((size_t) size, {});
    heard.assign (n, 0);
    wide.assign (n, 0);
    run.assign (n + 1, 0);
    runs.assign (n + 1, 0);
    for (auto& v : goals) v.assign (n * memory, 0);
    queue.assign (n, 0);
    bands = {};
    any = outside = false;
    reset();
}

void Spectral::reset()
{
    for (auto& r : ring) std::fill (r.begin(), r.end(), 0);
    for (auto* set : { &held, &offset })
        for (auto& v : *set) std::fill (v.begin(), v.end(), 0);
    usual.fill (-120);
    for (auto& v : goals) std::fill (v.begin(), v.end(), 0.0f);
    turn = 0;
    for (auto& v : curves) std::fill (v.begin(), v.end(), 0);
    for (auto& v : display) v = 0;
    for (auto* set : { &late, &sum })
        for (auto& v : *set) std::fill (v.begin(), v.end(), 0);
    filled = head = tail = 0;
}

void Spectral::setBands (const std::array<Band, maxBands>& all)
{
    any = outside = false;
    for (size_t i = 0; i < bands.size(); ++i)
    {
        const auto& b = all[i];
        const auto live = [] (const Band& x) { return x.on && x.spectral && hasGain (x.shape) && std::abs (x.range) > 0.01; };
        if (live (b))
        {
            any = true;
            outside = outside || b.external;
            const auto& w = bands[i];
            if (! live (w) || w.shape != b.shape || w.order != b.order || w.frequency != b.frequency || w.q != b.q || w.range != b.range)
            {
                const auto shape = b.shape == Shape::tilt || b.shape == Shape::flatTilt ? Shape::highShelf : b.shape;
                const double reach = std::abs (b.range);
                const auto d = prototype (shape, b.order, b.frequency, reach, isBand (shape) ? b.q * std::numbers::sqrt2 : b.q, rate);
                for (int k = 0; k < bins(); ++k) weight[i][(size_t) k] = std::clamp (10 * std::log10 (analoguePower (d, 2 * std::numbers::pi * k / size)) / reach, 0.0, 1.0);
            }
            if (! live (w) || w.ranged != b.ranged || w.low != b.low || w.high != b.high)
                for (int k = 0; k < bins(); ++k)
                {
                    const double hz = std::max (1.0, k * rate / size);
                    muted[i][(size_t) k] = b.ranged ? -10 * std::log10 ((1 + std::pow (b.low / hz, 4)) * (1 + std::pow (hz / b.high, 4))) : 0;
                }
        }
        else if (live (bands[i]))
        {
            std::fill (held[i].begin(), held[i].end(), 0);
            std::fill (offset[i].begin(), offset[i].end(), 0);
            std::fill (goals[i].begin(), goals[i].end(), 0.0f);
            usual[i] = -120;
        }
        bands[i] = b;
    }
    if (any) tail = 4;
}

void Spectral::analyse (const std::vector<double>& a, const std::vector<double>& b, std::array<std::vector<double>, 4>& levels)
{
    for (int i = 0; i < size; ++i)
    {
        const auto at = (size_t) ((head + i) % size);
        work[(size_t) i] = Complex (a[at], b[at]) * window[(size_t) i];
    }
    ffts[(size_t) chosen].forward (work.data());
    const int n = bins();
    for (int k = 0; k < n; ++k)
    {
        const auto [l, r] = Fft::split (work[(size_t) k], work[(size_t) ((size - k) % size)]);
        const double power[] { std::norm (l), std::norm (r), std::norm ((l + r) * 0.5), std::norm ((l - r) * 0.5) };
        for (size_t c = 0; c < 4; ++c) levels[c][(size_t) k] = 10 * std::log10 (power[c] * scale + 1e-14);
    }
}

void Spectral::spread (double octaves, double least)
{
    const int n = bins();
    const double up = std::exp2 (octaves), down = std::exp2 (-octaves), power = tuning.gather * std::numbers::ln10 / 10;
    int first = 0, last = 0, next = 0;
    for (int k = 0; k < n; ++k)
    {
        const double p = std::exp (power * heard[(size_t) k]);
        run[(size_t) k + 1] = run[(size_t) k] + p;
        runs[(size_t) k + 1] = runs[(size_t) k] + p * std::exp (heard[(size_t) k] * std::numbers::ln10 / 10);
    }
    for (int k = 0; k < n; ++k)
    {
        const int low = std::max (0, (int) std::lround (std::min (k - least, k * down))), high = std::min (n - 1, (int) std::lround (std::max (k + least, k * up)));
        for (; next <= high; ++next)
        {
            while (last > first && heard[(size_t) queue[(size_t) last - 1]] <= heard[(size_t) next]) --last;
            queue[(size_t) last++] = next;
        }
        while (queue[(size_t) first] < low) ++first;
        const double most = heard[(size_t) queue[(size_t) first]];
        const int from = std::min (low, std::max (0, k - (int) std::lround (tuning.room))), to = std::max (high, std::min (n - 1, k + (int) std::lround (tuning.room)));
        const double a = run[(size_t) to + 1] - run[(size_t) from], b = runs[(size_t) to + 1] - runs[(size_t) from];
        const double loose = a > 0 && b > 0 ? std::clamp (most - 10 * std::log10 (b / a) - tuning.lift, 0.0, 9.0) : 0;
        wide[(size_t) k] = most + loose * tuning.boost[(size_t) chosen];
    }
}

void Spectral::update()
{
    analyse (ring[0], ring[1], main);
    if (outside) analyse (ring[2], ring[3], other);
    for (auto& c : curves) std::fill (c.begin(), c.end(), 0);
    const int n = bins();
    turn = (turn + 1) % memory;
    for (size_t i = 0; i < bands.size(); ++i)
    {
        const auto& b = bands[i];
        if (! b.on || ! b.spectral || ! hasGain (b.shape) || std::abs (b.range) <= 0.01) continue;
        const auto& level = b.external ? other : main;
        const double octave = std::log2 (std::max (b.frequency, 10.0) / 1000), slowness = std::exp2 (-octave * (octave < 0 ? 0.386 : 0.286));
        const double a = std::clamp (b.attack / 100, 0.0, 1.0), r = std::clamp (b.release / 100, 0.0, 1.0), full = tuning.fall * std::exp (tuning.span * std::pow (r, tuning.curve));
        const auto glide = [this] (double milliseconds) { return 1 - std::exp (-1000 * hop / (milliseconds * rate)); };
        const double attack = glide (tuning.quick + tuning.slow * std::pow (a, tuning.bend) * slowness), hold = glide (tuning.hold * full), release = glide (full), range = std::abs (b.range);
        const auto from = heardPlace (b);
        for (size_t k = 0; k < (size_t) n; ++k)
        {
            double x = -140;
            if (from == Place::stereo || from == Place::left) x = std::max (x, level[0][k]);
            if (from == Place::stereo || from == Place::right) x = std::max (x, level[1][k]);
            if (from == Place::mid) x = std::max (x, level[2][k]);
            if (from == Place::side) x = std::max (x, level[3][k]);
            if (b.sloped) x += 3 * std::log2 (std::max (1.0, (double) k) * rate / size / 1000);
            heard[k] = x;
        }
        const double dense = b.density / 100;
        spread (tuning.wide * std::pow (tuning.narrow / tuning.wide, dense), tuning.least + (tuning.fewest - tuning.least) * dense);
        if (b.automatic)
        {
            double sum = 1e-300;
            const double shown = b.q * std::numbers::sqrt2;
            for (size_t k = 1; k < (size_t) n; ++k)
            {
                if (weight[i][k] < 0.01) continue;
                const double hz = (double) k * rate / size, off = shown * (hz / b.frequency - b.frequency / hz);
                const double filter = isBand (b.shape) ? 1 / (1 + off * off) : weight[i][k];
                sum += std::exp (tuning.crowd * std::numbers::ln10 / 10 * (wide[k] + tuning.focus * 10 * std::log10 (filter) + muted[i][k]));
            }
            const double now = std::max (-120.0, 10 / tuning.crowd * std::log10 (sum)), root = tuning.root / 10, fresh = std::pow (10, root * now), old = std::pow (10, root * usual[i]);
            usual[i] = now > usual[i] ? now : std::log10 (old + (fresh - old) * glide (tuning.calm)) / root;
        }
        const double threshold = b.automatic ? std::max (usual[i], -60.0) - range + tuning.shift[(size_t) chosen] : b.threshold;
        for (size_t k = 0; k < (size_t) n; ++k)
        {
            if (weight[i][k] < 0.01) continue;
            const double edge = tuning.skirt * 10 * std::log10 (weight[i][k]);
            const auto part = [&] (size_t j) { return std::clamp ((wide[j] + muted[i][j] + edge - threshold) / range, 0.0, 1.0); };
            const size_t below = k > 0 ? k - 1 : k, above = std::min (k + 1, (size_t) n - 1);
            const double reach = (part (below) + 2 * part (k) + part (above)) / 4;
            auto* past = goals[i].data() + k * memory;
            past[turn] = (float) reach;
            const double late = tuning.late * size / (16.0 * hop) * std::min (1.0, 2 * a);
            const int back = std::clamp ((int) late, 0, memory - 2);
            const double f = late - back;
            const double old = past[(turn + memory - back) % memory] * (1 - f) + past[(turn + memory - back - 1) % memory] * f, goal = reach < old - tuning.gap ? reach : old;
            auto &h = held[i][k], &o = offset[i][k];
            h += (goal - h) * (goal > h ? attack : hold);
            o = h > o ? h : o + (h - o) * release;
            const double g = offset[i][k] * b.range * weight[i][k];
            if (b.place == Place::stereo || b.place == Place::left) curves[0][k] += g;
            if (b.place == Place::stereo || b.place == Place::right) curves[1][k] += g;
            if (b.place == Place::mid) curves[2][k] += g;
            if (b.place == Place::side) curves[3][k] += g;
        }
    }
    for (size_t k = 0; k < (size_t) n; ++k)
    {
        double most = 0;
        for (const auto& c : curves) most = std::abs (c[k]) > std::abs (most) ? c[k] : most;
        display[k].store (most, std::memory_order_relaxed);
    }
}

void Spectral::rebuild()
{
    const double toLog = std::numbers::ln10 / 20;
    for (int i = 0; i < size; ++i) work[(size_t) i] = Complex (late[0][(size_t) i], late[1][(size_t) i]) * frame[(size_t) i];
    ffts[(size_t) chosen].forward (work.data());
    for (int k = 0; k <= size / 2; ++k)
    {
        const auto at = (size_t) k, mirror = (size_t) ((size - k) % size);
        auto [l, r] = Fft::split (work[at], work[mirror]);
        l *= std::exp (curves[0][at] * toLog);
        r *= std::exp (curves[1][at] * toLog);
        const Complex m = (l + r) * (0.5 * std::exp (curves[2][at] * toLog)), s = (l - r) * (0.5 * std::exp (curves[3][at] * toLog));
        l = m + s;
        r = m - s;
        work[at] = { l.real() - r.imag(), l.imag() + r.real() };
        if (mirror != at) work[mirror] = { l.real() + r.imag(), r.real() - l.imag() };
    }
    ffts[(size_t) chosen].inverse (work.data());
    const double level = 2.0 * hop / size;
    for (auto& v : sum)
    {
        std::copy (v.begin() + hop, v.end(), v.begin());
        std::fill (v.end() - hop, v.end(), 0);
    }
    for (int i = 0; i < size; ++i)
    {
        sum[0][(size_t) i] += work[(size_t) i].real() * frame[(size_t) i] * level;
        sum[1][(size_t) i] += work[(size_t) i].imag() * frame[(size_t) i] * level;
    }
}

void Spectral::process (double* left, double* right, int count, const double* sideLeft, const double* sideRight, bool filter)
{
    for (int at = 0; at < count;)
    {
        const int n = std::min (count - at, hop - filled);
        auto *l = left + at, *r = right + at;
        for (int i = 0; i < n; ++i)
        {
            const auto h = (size_t) ((head + i) % size);
            ring[0][h] = l[i];
            ring[1][h] = r[i];
            ring[2][h] = sideLeft != nullptr ? sideLeft[at + i] : 0;
            ring[3][h] = sideRight != nullptr ? sideRight[at + i] : 0;
        }
        head = (head + n) % size;
        if (filter)
            for (int i = 0; i < n; ++i)
            {
                late[0][late[0].size() - (size_t) (hop - filled - i)] = l[i];
                late[1][late[1].size() - (size_t) (hop - filled - i)] = r[i];
                l[i] = sum[0][(size_t) (filled + i)];
                r[i] = sum[1][(size_t) (filled + i)];
            }
        filled += n;
        at += n;
        if (filled < hop) continue;
        filled = 0;
        if (! any && tail > 0) --tail;
        update();
        if (! filter) continue;
        rebuild();
        for (auto& v : late) std::copy (v.begin() + hop, v.end(), v.begin());
    }
}
}
