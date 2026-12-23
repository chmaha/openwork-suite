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

double target (const Settings& s, double level, double threshold)
{
    const double slope = 1 - 1 / s.ratio, width = std::max (s.knee, s.style.knee);
    double sum = 0;
    if (s.style.press > 0) sum += std::min (s.range, s.style.press * slope * knee (level - threshold - s.style.rise * width / 2, width));
    if (s.style.lift > 0) sum -= std::min (s.range, s.style.lift * slope * knee (threshold - level, width)) * std::clamp ((level + 80) / 20, 0.0, 1.0);
    return sum;
}

double automaticGain (const Settings& s) { return std::max (0.0, target (s, 0, s.threshold)) * s.depth / 3; }

// Timing

double Envelope::next (double wanted, const Speeds& s)
{
    if (wanted >= fast)
    {
        fast = wanted;
        wait = s.hold;
    }
    else if (wait > 0) --wait;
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

// Compressor

void Compressor::prepare (double sampleRate)
{
    rate = sampleRate;
    int size = 1;
    while (size < 8 * ((int) std::ceil (rooms.back() * rate / 1000) + 1)) size *= 2;
    for (size_t c = 0; c < 2; ++c)
    {
        line[c].assign ((size_t) size, 0);
        keys[c].assign ((size_t) size, 0);
    }
    arrange (now.oversample);
}

void Compressor::arrange (int oversample)
{
    stages = std::clamp (oversample, 0, 3);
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

void Compressor::set (const Settings& s)
{
    now = s;
    if (line[0].empty()) return;
    if (now.oversample != stages) arrange (now.oversample);
    else update();
}

void Compressor::update()
{
    const auto& s = now;
    const auto& y = s.style;
    const double whole = s.autoRelease ? s.release * 0.5 : s.release, held = std::min (y.still, 0.6 * whole), release = whole - held;
    const double share = s.autoRelease ? std::max (0.6, y.share) : y.share, slow = s.autoRelease ? std::max (8.0, y.slow) : y.slow, charge = s.autoRelease ? std::max (2.0, y.charge) : y.charge;
    speeds = { pole (s.attack, inner, y.poles > 1 ? 3.88972 : std::numbers::ln10), pole (release, inner), pole (release * slow, inner), pole (release * charge, inner), share, 20 / (std::max (1.0, release) * inner / 1000), (int) ((s.hold + held) * inner / 1000), y.poles, y.line && ! s.autoRelease };
    average = y.average > 0 ? 1 - pole (y.average, inner, 1) : 0;
    if (const int wanted = room (s.look); wanted != spot)
    {
        before = spot;
        spot = wanted;
        fade = 0;
    }
    ahead = std::max (0, delays[(size_t) spot] - (int) std::round (s.look * inner / 1000));
    filters = { Cook::lowCut (s.lowCut, 0.70710678, rate), Cook::highCut (s.highCut, 0.70710678, rate), Cook::bell (s.bellHz, s.bellQ, s.bellGain, rate) };
    drift = 1 - std::exp (-1 / (3.0 * rate));
}

void Compressor::reset()
{
    for (auto* all : { &line, &keys })
        for (auto& v : *all) std::fill_n (v.begin(), (size_t) mask + 1, 0.0);
    for (auto& e : envelopes) e.reset();
    for (auto& t : tones) t.reset();
    sections = {};
    audioSteps = {};
    keySteps = {};
    square = quiet = {};
    heard = warm = 0;
    head = 0;
    fade = 1;
    input = gain (now.input);
    wet = gain (now.makeup + (now.autoGain ? automaticGain (now) : 0));
    output = gain (now.output);
    mix = now.mix;
    depth = now.depth;
}

void Compressor::tick (double* io, const double* key, int channels, Seen& seen)
{
    const auto k = (size_t) (head & mask);
    for (int c = 0; c < channels; ++c)
    {
        line[(size_t) c][k] = io[c];
        keys[(size_t) c][k] = key[c];
    }
    const double threshold = effectiveThreshold();
    double wanted[2] {}, most = -1000;
    for (int c = 0; c < channels; ++c)
    {
        const auto i = (size_t) c;
        double v = std::abs (keys[i][(size_t) ((head - ahead) & mask)]);
        if (average > 0)
        {
            square[i] += average * (v * v - square[i]);
            v = std::sqrt (2 * square[i]);
        }
        const double db = level (v);
        seen.level = std::max (seen.level, db);
        wanted[c] = target (now, db, threshold);
        most = std::max (most, wanted[c]);
    }
    const bool coded = channels == 2 && now.target != Target::stereo;
    double delayed[2] {}, reduced[2] {};
    fade = std::min (1.0, fade + blend * 0.5);
    for (int c = 0; c < channels; ++c)
    {
        const auto& l = line[(size_t) c];
        delayed[c] = l[(size_t) ((head - delays[(size_t) spot]) & mask)];
        if (fade < 1) delayed[c] = l[(size_t) ((head - delays[(size_t) before]) & mask)] * (1 - fade) + delayed[c] * fade;
        const double r = envelopes[(size_t) c].next (coded ? most : wanted[c] + now.link * (most - wanted[c]), speeds) * depth;
        reduced[c] = std::clamp (r, -60.0, 120.0);
        if (std::abs (reduced[c]) > std::abs (seen.down)) seen.down = reduced[c];
    }
    ++head;
    double pair[2] { delayed[0], channels > 1 ? delayed[1] : 0 };
    const int kind = now.colour;
    const double push = kind == Tone::none ? 1 : gain (now.drive - 6);
    if (kind != Tone::none && now.colourFirst)
        for (int c = 0; c < channels; ++c) pair[c] = tones[(size_t) c].next (pair[c], kind, push);
    if (coded)
    {
        const double m = (pair[0] + pair[1]) / 2, s = (pair[0] - pair[1]) / 2, g = gain (-reduced[0]);
        const double a = now.target == Target::mid ? m * g : m, b = now.target == Target::side ? s * g : s;
        pair[0] = a + b;
        pair[1] = a - b;
    }
    else
        for (int c = 0; c < channels; ++c) pair[c] *= gain (-reduced[c]);
    if (kind != Tone::none && ! now.colourFirst)
        for (int c = 0; c < channels; ++c) pair[c] = tones[(size_t) c].next (pair[c], kind, push);
    double raised[2] { pair[0] * wet, pair[1] * wet };
    if (coded)
    {
        const double m = (pair[0] + pair[1]) / 2, s = (pair[0] - pair[1]) / 2, a = now.target == Target::mid ? m * wet : m, b = now.target == Target::side ? s * wet : s;
        raised[0] = a + b;
        raised[1] = a - b;
    }
    for (int c = 0; c < channels; ++c)
    {
        const double out = now.removed ? delayed[c] - pair[c] : delayed[c] + mix * (raised[c] - delayed[c]);
        io[c] = out * output;
    }
}

void Compressor::sample (double* in, double* key, int channels, Seen& seen)
{
    input += blend * factor * (gain (now.input) - input);
    wet += blend * factor * (gain (now.makeup + (now.autoGain ? automaticGain (now) : 0)) - wet);
    output += blend * factor * (gain (now.output) - output);
    mix += blend * factor * (now.mix - mix);
    depth += blend * factor * (now.depth - depth);
    const double drive = gain (now.side);
    double power = 0;
    if (channels == 2 && now.target != Target::stereo && now.filtered) key[0] = key[1] = (now.target == Target::mid ? key[0] + key[1] : key[0] - key[1]) / 2;
    for (int c = 0; c < channels; ++c)
    {
        const auto i = (size_t) c;
        in[c] *= input;
        seen.in = std::max (seen.in, std::abs (in[c]));
        double v = key[c] * drive;
        if (now.filtered)
        {
            if (now.lowCut > 10.5) v = sections[i][0].next (v, filters[0]);
            if (now.highCut < 21000) v = sections[i][1].next (v, filters[1]);
            if (std::abs (now.bellGain) > 0.05) v = sections[i][2].next (v, filters[2]);
        }
        key[c] = v;
        power += v * v / channels;
    }
    if (now.follow && power > 1e-10)
    {
        const double weight = power > heard * 0.01 ? 1 : 0.1;
        warm += weight;
        heard += weight * std::max (drift, 1 / std::max (1.0, warm)) * (power - heard);
    }
    if (stages == 0) tick (in, key, channels, seen);
    else
    {
        double a[2][8], b[2][8];
        for (int c = 0; c < channels; ++c)
            for (auto [v, s, x] : { std::tuple { a[c], &audioSteps[(size_t) c], in[c] }, std::tuple { b[c], &keySteps[(size_t) c], key[c] } })
            {
                const auto two = s->a.up (x);
                if (stages == 1) { v[0] = two[0]; v[1] = two[1]; continue; }
                for (int i = 0; i < 2; ++i)
                {
                    const auto four = s->c.up (two[(size_t) i]);
                    if (stages == 2) { v[2 * i] = four[0]; v[2 * i + 1] = four[1]; continue; }
                    for (int j = 0; j < 2; ++j)
                    {
                        const auto eight = s->e.up (four[(size_t) j]);
                        v[4 * i + 2 * j] = eight[0];
                        v[4 * i + 2 * j + 1] = eight[1];
                    }
                }
            }
        for (int i = 0; i < factor; ++i)
        {
            double x[2] { a[0][i], channels > 1 ? a[1][i] : 0 };
            const double y[2] { b[0][i], channels > 1 ? b[1][i] : 0 };
            tick (x, y, channels, seen);
            for (int c = 0; c < channels; ++c) a[c][i] = x[c];
        }
        for (int c = 0; c < channels; ++c)
        {
            auto& s = audioSteps[(size_t) c];
            if (stages == 3) for (int i = 0; i < 4; ++i) a[c][i] = s.f.down (a[c][2 * i], a[c][2 * i + 1]);
            if (stages >= 2) for (int i = 0; i < 2; ++i) a[c][i] = s.d.down (a[c][2 * i], a[c][2 * i + 1]);
            in[c] = s.b.down (a[c][0], a[c][1]);
        }
    }
    if (now.listen)
        for (int c = 0; c < channels; ++c) in[c] = key[c] * output;
}
}
