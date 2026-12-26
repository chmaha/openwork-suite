#include "Sight.h"

namespace openwork::analyser
{
static float unit (float v) { return juce::jlimit (0.0f, 1.0f, v); }
static float decibels (double power) { return (float) (10 * std::log10 (power + 1e-10)); }

void Ears::set (double r)
{
    if (r == rate) return;
    rate = r;
    size = r < 60000 ? 2048 : r < 120000 ? 4096 : 8192;
    deep = size * 4;
    fft = openwork::Fft (size);
    large = openwork::Fft (deep);
    const auto hann = [] (std::vector<double>& w, int n) { w.resize ((size_t) n); for (int i = 0; i < n; ++i) w[(size_t) i] = 0.5 - 0.5 * std::cos (2 * std::numbers::pi * i / n); };
    hann (window, size);
    hann (wide, deep);
    work.resize ((size_t) deep);
    const auto spread = [&] (auto& e, double low, double high, int n) { for (size_t i = 0; i < e.size(); ++i) e[i] = juce::jlimit (1, n / 2 - 2, (int) std::lround (low * std::pow (high / low, (double) i / (double) (e.size() - 1)) * n / rate)); };
    spread (edges, 30, 16000, size);
    spread (thinEdges, 40, 16000, size);
    for (int i = 0; i <= notes; ++i) keyEdges[(size_t) i] = juce::jlimit (1, deep / 2 - 2, (int) std::lround (440 * std::pow (2.0, (lowest + i - 69.5) / 12) * deep / rate));
}

void Ears::listen (const Sound& s, double passed, float sensitive, float speedy, bool pitches)
{
    set (s.rate);
    dt = juce::jlimit (0.001f, 0.1f, (float) passed);
    now += dt;
    sens = sensitive;
    speed = speedy;
    const bool live = s.quiet < 0.3;
    const float *l = s.last (0, size), *r = s.last (1, size);
    double middle = 0, sides = 0;
    for (int i = 0; i < size; ++i)
    {
        const double m = live ? (l[i] + r[i]) / 2 : 0, d = live ? (l[i] - r[i]) / 2 : 0;
        work[(size_t) i] = m * window[(size_t) i];
        middle += m * m;
        sides += d * d;
    }
    fft.forward (work.data());
    const double scale = 32.0 / (3.0 * size * size);
    const auto power = [&] (int from, int to) { double sum = 0; for (int k = from; k < juce::jmax (from + 1, to); ++k) sum += std::norm (work[(size_t) k]); return sum * scale; };
    const float reach = 0.55f - 0.4f * sens;
    double total = 0, weight = 0, low = 0, high = 0;
    float rising = 0;
    for (size_t i = 0; i < 16; ++i)
    {
        const double p = power (edges[i], edges[i + 1]);
        total += p;
        weight += p * (double) i;
        if (i < 4) low += p;
        if (i >= 10) high += p;
        const float db = decibels (p), level = unit ((db + 72) / 66);
        if (level > 0.1f) rising += juce::jlimit (0.0f, 12.0f, db - before[i]);
        before[i] = db;
        top[i] = juce::jmax (0.3f, level, top[i] - dt * 0.05f);
        const float e = unit ((level - (top[i] - reach)) / reach), jump = unit ((level - average[i]) / (0.05f + 0.1f * (1 - sens)));
        chase (average[i], level, 0.9f);
        const float to = level < 0.08f ? 0 : 0.55f * e * e + 0.45f * jump;
        chase (bands[i], to, to > bands[i] ? 0.03f : 0.28f);
    }
    const auto four = [&] (size_t i) { return (bands[i] + bands[i + 1] + bands[i + 2] + bands[i + 3]) / 4; };
    bass = four (0);
    lowMid = four (4);
    highMid = four (8);
    treble = four (12);
    mid = (lowMid + highMid) / 2;
    const float all = decibels (total);
    reference = juce::jmax (all, -50.0f, reference - dt * 0.6f);
    chase (loud, unit (0.35f * (all + 60) / 54 + 0.65f * (all - reference + 30) / 30), 0.25f);

    const auto hit = [&] (Hits& h, float strength) { h.at = now; ++h.count; h.strength = strength; };
    float d = rising - flow;
    if (live && d > juce::jmax (4.0f, 1.6f * flowSpread) * (1.5f - 0.8f * sens) && all > -70 && now - onsets.at > 0.09) hit (onsets, unit (d / (4 * flowSpread + 8)));
    chase (flow, rising, 0.6f);
    chase (flowSpread, std::abs (d), 0.6f);
    calm = now - kicks.at > 0.8;
    if (total > 1e-8) chase (centre, (float) (weight / total / 15), 0.8f);
    chase (width, middle + sides > 1e-7 ? (float) juce::jmin (1.0, 2 * sides / (middle + sides)) : 0, 0.4f);
    const float lowDb = decibels (low), highDb = decibels (high);
    d = lowDb - bassAverage;
    if (live && d > 7 - 4 * sens && lowDb > -50 && now - kicks.at > 0.14) { hit (kicks, unit (d / 12)); kick = juce::jmax (kick, kicks.strength); }
    chase (bassAverage, lowDb, d > 0 ? 0.25f : 0.12f);
    d = highDb - highAverage;
    if (live && d > 6 - 3 * sens && highDb > -56 && now - snaps.at > 0.08) { hit (snaps, unit (d / 10)); snap = juce::jmax (snap, snaps.strength); }
    chase (highAverage, highDb, d > 0 ? 0.2f : 0.1f);

    thinTop = juce::jmax (0.35f, thinTop - dt * 0.04f);
    const float thinReach = 0.7f - 0.35f * sens;
    for (size_t i = 0; i < 64; ++i)
    {
        const float level = unit ((decibels (power (thinEdges[i], thinEdges[i + 1])) + 4.5f * std::log10 (1.0f + (float) i) + 75) / 70);
        thinTop = juce::jmax (thinTop, level);
        const float to = level < 0.06f ? 0 : unit ((level - (thinTop - thinReach)) / thinReach);
        chase (thin[i], to, to > thin[i] ? 0.02f : 0.15f);
    }
    if (pitches) pitch (s);
    move();
    kick *= std::exp (-dt / 0.2f);
    snap *= std::exp (-dt / 0.12f);
}

void Ears::pitch (const Sound& s)
{
    const float *l = s.last (0, deep), *r = s.last (1, deep);
    for (int i = 0; i < deep; ++i) work[(size_t) i] = s.quiet < 0.3 ? (l[i] + r[i]) / 2 * wide[(size_t) i] : 0;
    large.forward (work.data());
    std::array<float, notes> raw;
    float most = -200;
    for (size_t i = 0; i < notes; ++i)
    {
        double sum = 0;
        for (int k = keyEdges[i]; k < juce::jmax (keyEdges[i] + 1, keyEdges[i + 1]); ++k) sum += std::norm (work[(size_t) k]);
        raw[i] = decibels (sum * 32.0 / (3.0 * deep * deep));
        most = juce::jmax (most, raw[i]);
    }
    for (auto& v : raw) v = most > -75 ? unit ((v - (most - 30)) / 30) : 0;
    std::array<float, 12> now12 {};
    int best = -1;
    float high = 0.45f;
    for (int i = notes; --i >= 0;)
    {
        float v = raw[(size_t) i];
        if (i >= 12 && raw[(size_t) i - 12] > v * 0.8f) v *= 0.45f;
        if (i >= 19 && raw[(size_t) i - 19] > v) v *= 0.6f;
        if (i >= 24 && raw[(size_t) i - 24] > v) v *= 0.6f;
        v *= v;
        auto& k = keys[(size_t) i];
        chase (k, v, v > k ? 0.03f : 0.25f);
        now12[(size_t) ((lowest + i) % 12)] += k;
        if (k > high) { high = k; best = i; }
    }
    const float most12 = juce::jmax (0.0001f, *std::max_element (now12.begin(), now12.end()));
    for (size_t i = 0; i < 12; ++i) chase (chroma[i], most > -75 ? now12[i] / most12 : 0, 0.12f);
    if (best >= 0)
    {
        if (best != candidate) { candidate = best; candidateAt = now; }
        else if (now - candidateAt > 0.12) note = best + lowest;
    }
    chase (height, (float) (note - 36) / 60, 0.15f);
}

void Ears::move()
{
    glide (slowBass, half[0], bass, 0.35f);
    glide (slowMid, half[1], mid, 0.35f);
    glide (slowTreble, half[2], treble, 0.35f);
    glide (slowLoud, half[3], loud, 0.35f);
    glide (slowKick, half[4], kick, 0.12f);
    glide (energy, half[5], unit ((bass + lowMid + highMid + treble) * 0.15f + loud * 0.4f + 0.25f * kick), 0.35f);
    const float pace = 0.15f + 1.7f * speed;
    time += dt * pace * (0.35f + 1.1f * slowBass + 0.4f * slowLoud + 0.6f * slowKick);
    chase (centreAverage, centre, 6);
    glide (steer, half[6], juce::jlimit (-1.0f, 1.0f, (centre - centreAverage) * 12) * 0.75f + 0.3f * std::sin (road * 0.11f) + 0.15f * std::sin (road * 0.29f + 2), 0.45f);
    glide (climb, half[7], 0.3f * std::sin (road * 0.07f + 1) + 0.35f * (slowBass - 0.4f), 1.2f);
    road += dt * pace * (0.25f + 1.6f * slowLoud + 0.6f * slowBass);
    even += dt * pace * 0.6f;
    hue += dt * (0.006f + 0.03f * speed) * (0.5f + mid);
    hue -= std::floor (hue);
    colour = hue + 0.35f * centre;
    turn += dt * (0.05f + 0.5f * slowMid) * (0.3f + 1.4f * speed);
    for (size_t i = 0; i < 16; ++i) glide (soft[i], softBefore[i], bands[i], 0.2f);
    bright = 0.4f + 0.6f * loud;
    slowBright = 0.4f + 0.6f * slowLoud;
    richBright = 0.45f + 0.6f * energy;
    flash = 0.1f * kick;
    slowFlash = 0.06f * slowKick;
}
}
