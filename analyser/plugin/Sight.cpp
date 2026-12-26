#include "Sight.h"

namespace openwork::analyser
{
static constexpr float pi = juce::MathConstants<float>::pi, circle = 2 * pi;
static float unit (float v) { return juce::jlimit (0.0f, 1.0f, v); }
static float square (float v) { return v * v; }
static float part (float v) { return v - std::floor (v); }
static float mess (float a) { return (float) part ((float) std::fmod (std::sin ((double) a * 12.9898) * 43758.5453, 1.0)); }

class SightPane : public Pane
{
public:
    using Pane::Pane;

    void restart() override { scene = -1; }

    void advance (double passed, const Sound& s) override
    {
        if (const int every = get (sightChange); every > 0 && (shown += passed) > every)
        {
            shown = 0;
            wander = (wander + 1) % (int) Sight::scenes.size();
        }
        if (get (sightChange) == 0) wander = 0;
        const int next = (get (sightScene) + wander) % (int) Sight::scenes.size();
        if (std::exchange (chosen, get (sightScene)) != get (sightScene)) { wander = 0; shown = 0; }
        if (next != scene) { scene = next; named = 0; clear(); }
        named += passed;
        ears.listen (s, passed, (float) get (sightGain) / 100, (float) get (sightSpeed) / 100, scene == 13 || scene == 15 || scene == 16 || scene == 17 || scene == 24);
        paint (get (sightPalette));
        paint (s);
        ++frames;
    }

    void draw (juce::Graphics& g, float W, float H, float) override
    {
        if (frames == 0 || scene < 0) return g.fillAll (juce::Colours::black);
        (grid ? small : page).show (g, { W, H });
        if (scene == 7)
            for (int n = 0; n < 90; ++n)
            {
                g.setColour (juce::Colour (0xffd9e0ff).withAlpha (unit (0.35f + 0.3f * std::sin ((float) ears.now * (1.5f + (float) (n % 7) * 0.4f) + (float) n))));
                const float r = n % 5 == 0 ? 1.3f : 0.8f;
                g.fillEllipse (mess ((float) n) * W - r, mess ((float) n + 500) * H * 0.62f - r, 2 * r, 2 * r);
            }
        if (scene == 15)
            for (int k = 0; k < 12; ++k)
            {
                const auto pc = (size_t) (k * 7 % 12);
                const float t = -pi / 2 + (float) k * circle / 12 + ears.turn * 0.1f, r = juce::jmin (W, H) * 0.47f;
                static constexpr const char* names[] { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
                pen::text (g, names[pc], W / 2 + std::cos (t) * r, H / 2 + std::sin (t) * r, juce::jlimit (9.0f, 18.0f, juce::jmin (W, H) * 0.032f), Skin::ivory.withAlpha (unit (0.3f + 0.6f * ears.chroma[pc])), juce::Justification::horizontallyCentred);
            }
        if (get (sightNames) && W > 200 && named < 4) pen::text (g, Sight::scenes[(size_t) scene], W - 12, H - 14, 12, Skin::ivory.withAlpha ((float) juce::jlimit (0.0, 0.7, (4 - named) * 0.7)), juce::Justification::right);
    }

private:
    Ink at (float v) const { return palette[(size_t) ((int) std::floor (v * 256) & 255)]; }
    Ink tinted (float v) const { return at (ears.colour + v); }
    float rnd (float x) { return random.nextFloat() * x; }
    float both() { return random.nextFloat() * 2 - 1; }

    void paint (int which)
    {
        if (which == built) return;
        built = which;
        static constexpr float all[12][12] {
            { 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 1, 1, 1, 0, 0.33f, 0.67f }, { 0.55f, 0.4f, 0.45f, 0.45f, 0.4f, 0.45f, 1, 1, 1, 0, 0.1f, 0.2f }, { 0.15f, 0.4f, 0.55f, 0.15f, 0.35f, 0.4f, 1, 1, 1, 0.5f, 0.58f, 0.66f },
            { 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 2, 1, 0, 0.5f, 0.2f, 0.25f }, { 0.5f, 0.25f, 0.08f, 0.5f, 0.25f, 0.08f, 1, 1, 1, 0, 0.06f, 0.12f }, { 0.25f, 0.5f, 0.45f, 0.25f, 0.45f, 0.4f, 1, 1, 1, 0.75f, 0.1f, 0.4f },
            { 0.75f, 0.6f, 0.75f, 0.25f, 0.3f, 0.25f, 1, 1, 1, 0, 0.2f, 0.45f }, { 0.3f, 0.45f, 0.22f, 0.25f, 0.3f, 0.18f, 1, 1, 1, 0.55f, 0.42f, 0.7f }, { 0.5f, 0.54f, 0.6f, 0.45f, 0.45f, 0.42f, 1, 1, 1, 0, 0.02f, 0.04f },
            { 0.62f, 0.4f, 0.72f, 0.38f, 0.4f, 0.28f, 1, 1, 1, 0.92f, 0.3f, 0.6f }, { 0.55f, 0.42f, 0.22f, 0.45f, 0.38f, 0.22f, 1, 1, 1, 0, 0.05f, 0.12f }, { 0.35f, 0.4f, 0.6f, 0.35f, 0.45f, 0.4f, 1, 2, 1, 0.6f, 0.1f, 0.3f } };
        const auto* c = all[juce::jlimit (0, 11, which)];
        for (size_t i = 0; i < 256; ++i)
        {
            const auto wave = [&] (int k) { return unit (c[k] + c[3 + k] * std::cos (circle * (c[6 + k] * (float) i / 256 + c[9 + k]))); };
            palette[i] = { wave (0), wave (1), wave (2) };
        }
    }

    void clear()
    {
        page.fill ({});
        old.fill ({});
        for (auto* v : { &sparks, &shots }) for (auto& q : *v) q.life = 0;
        for (auto& r : past) r.fill (0);
        roofs.fill (0);
        for (auto& s : signs) s.at = -1000;
        for (auto& k : knots) k.at = -1000;
        burstAt = -1000;
        for (auto& d : drops) d.on = false;
        warpStars.clear();
        threads.clear();
        slime.clear();
        lit.fill (0);
        for (auto& q : smoke) q.fill ({});
        kicked = ears.kicks.count;
        snapped = ears.snaps.count;
        began = ears.onsets.count;
        sparked = ears.onsets.count;
        sparkedSnap = ears.snaps.count;
    }

    // Where something new begins since the scene last looked

    bool kick() { return std::exchange (kicked, ears.kicks.count) != ears.kicks.count; }
    bool snap() { return std::exchange (snapped, ears.snaps.count) != ears.snaps.count; }
    bool onset() { return std::exchange (began, ears.onsets.count) != ears.onsets.count; }

    void paint (const Sound& s)
    {
        const int fine = get (sightFine);
        const bool grids = scene == 0 || scene == 1 || scene == 3 || scene == 4 || scene == 7 || (scene >= 11 && scene <= 13) || scene == 20;
        grid = grids;
        const float aspect = h / juce::jmax (1.0f, w);
        if (grids)
        {
            static constexpr float parts[] { 7, 4, 2.6f, 1.7f };
            const int wide = juce::jlimit (64, scene == 20 ? 320 : fine == 3 ? 720 : 440, (int) (w / parts[fine] * (scene == 12 ? 1.3f : 1.0f)));
            if (small.size (wide, juce::jlimit (8, scene == 20 ? 320 : 700, (int) ((float) wide * aspect)))) slime.clear();
            small.add = false;
            return square();
        }
        static constexpr float parts[] { 0.45f, 0.7f, 1, 1.5f };
        const float most = fine == 3 ? 1.6e6f : 0.8e6f, k = juce::jmin (parts[fine] * (fine == 3 ? 1 : juce::jmin (scale, 1.5f)), std::sqrt (most / juce::jmax (1.0f, w * h)));
        page.size ((int) (w * k), (int) (h * k));
        old.size (page.w, page.h);
        page.add = false;
        W = (float) page.w;
        H = (float) page.h;
        sc = W / juce::jmax (1.0f, w);
        frame = ears.dt * 30;
        cx = W / 2;
        cy = H / 2;
        switch (scene)
        {
            case 2: nebula (s); break;
            case 5: stars(); break;
            case 6: ridges(); break;
            case 8: fireworks(); break;
            case 9: silk(); break;
            case 10: phosphor (s); break;
            case 14: skyline(); break;
            case 15: chroma(); break;
            case 16: score(); break;
            case 17: constellations(); break;
            case 18: bloom(); break;
            case 19: rain(); break;
            case 21: galaxy(); break;
            case 22: synthwave(); break;
            case 23: globe(); break;
            default: harmonograph();
        }
        page.add = false;
    }

    // Fields of colour, one point at a time

    template <typename Dot> void each (Dot&& dot)
    {
        const float asp = (float) small.w / (float) small.h, ia = 2 / (float) (small.w - 1), ja = 2 / (float) (small.h - 1);
        for (int j = 0; j < small.h; ++j)
        {
            Ink* row = small.row (j);
            const float v = (float) j * ja - 1;
            for (int i = 0; i < small.w; ++i) row[i] = dot (((float) i * ia - 1) * asp, v, i, j);
        }
    }

    void square()
    {
        const float asp = (float) small.w / (float) small.h, ja = 2 / (float) (small.h - 1);
        const auto& e = ears;
        switch (scene)
        {
            case 0:
            {
                const float t = e.even, k = 2.6f, x1 = 0.55f * asp * std::sin (t * 0.31f), y1 = 0.45f * std::sin (t * 0.23f + 1), d1 = 1.1f * e.energy, d2 = 0.8f * e.energy * e.energy, full = 0.3f + 0.8f * e.energy;
                return each ([&] (float u, float v, int, int)
                {
                    const float a = u + 0.3f * std::sin (v * 2.3f + t * 0.9f), b = v + 0.3f * std::cos (u * 1.9f - t * 0.7f);
                    float q = std::sin (a * k + t) + std::sin (b * k * 1.2f - t * 1.1f) + std::sin ((a + b) * k * 0.6f + t * 0.6f) + std::sin (std::sqrt (analyser::square (a - x1) + analyser::square (b - y1)) * k * 2 - t * 1.5f);
                    if (e.width > 0.02f) q += 1.5f * e.width * std::sin (std::sqrt (analyser::square (a + x1) + analyser::square (b + y1)) * k * 2.4f + t * 1.2f);
                    if (d1 > 0.01f) q += d1 * (std::sin (a * k * 2.6f + t * 1.7f) + std::sin (b * k * 3.1f - t * 1.4f));
                    if (d2 > 0.01f) q += d2 * std::sin ((a - b) * k * 5.2f + t * 2.3f);
                    const Ink c = tinted (q * 0.11f);
                    const float grey = 0.3f * c.r + 0.59f * c.g + 0.11f * c.b, br = e.richBright * (0.55f + 0.45f * std::cos (q * 1.6f + t * 0.5f)) * (1 - 0.15f * (analyser::square (u / asp) + v * v));
                    return Ink { grey, grey, grey }.towards (c, full) * br;
                });
            }
            case 1:
            {
                struct Blob { float x, y, r2; Ink c; };
                std::array<Blob, 8> all;
                const float t = e.time * 0.8f, br = 0.55f + 0.45f * e.bright;
                for (int k = 0; k < 8; ++k)
                {
                    const auto i = (size_t) k;
                    const float n = (float) k, fx = 0.21f + 0.37f * analyser::part (n * 0.618034f), fy = 0.17f + 0.41f * analyser::part (n * 0.414214f), loud = (e.bands[2 * i] + e.bands[2 * i + 1]) / 2;
                    all[i] = { asp * (0.6f * std::sin (t * fx + n * 2.399f) + 0.22f * std::sin (t * fy * 1.7f + n * 3.462f + 1.4f)), 0.58f * std::sin (t * fy + n * 1.731f + 0.7f) + 0.24f * std::cos (t * fx * 1.3f + n), analyser::square (0.08f + 0.17f * loud + 0.04f * e.kick), tinted (n / 8 * 0.85f) };
                }
                const Ink behind = tinted (0.5f);
                return each ([&] (float u, float v, int, int)
                {
                    float f = 0, sum = 0;
                    Ink c;
                    for (const auto& b : all)
                    {
                        const float q = b.r2 / (analyser::square (u - b.x) + analyser::square (v - b.y) + 0.0004f), m = q * std::sqrt (q);
                        f += q;
                        sum += m;
                        c = c + b.c * m;
                    }
                    if (sum > 1e-7f) c = c * (1 / sum);
                    const float edge = unit ((f - 0.92f) * 9), sh = (0.22f * analyser::square (juce::jmin (1.0f, f * 0.8f)) + edge * (0.62f + 0.4f * unit ((f - 1) * 0.35f)) + 0.4f * std::exp (-analyser::square ((f - 1.05f) * 5))) * br;
                    return c * sh + behind * (0.05f + 0.05f * (1 - v)) + e.flash * edge;
                });
            }
            case 3:
            {
                const float t = e.time, seg = circle / 6, z = 1.5f + 0.7f * e.slowBass + 0.4f * e.slowKick, high = 0.9f * e.slowTreble, often = 1.5f + 0.8f * e.slowBass;
                return each ([&] (float u, float v, int, int)
                {
                    const float r = std::sqrt (u * u + v * v);
                    float a = std::atan2 (v, u) + e.turn;
                    a -= std::floor (a / seg) * seg;
                    a = juce::jmin (a, seg - a);
                    const float x = r * z * std::cos (a), y = r * z * std::sin (a);
                    float q = std::sin (x * 3.1f + t) + std::sin (y * 4.3f - t * 1.3f) + std::sin ((x + y) * 2.2f + t * 0.7f) + std::sin (r * z * 5 - t * 2);
                    if (high > 0.01f) q += high * std::sin (x * 11 + y * 7 + t * 3);
                    return tinted (q * 0.1f + r * 0.3f) * (e.slowBright * (0.6f + 0.4f * std::cos (q * often + t * 0.5f)) * (1 - 0.15f * r * r)) + e.slowFlash;
                });
            }
            case 4:
            {
                const float hue = 0.35f * e.slowLoud, bx = juce::jlimit (-0.68f, 0.68f, e.steer * 0.7f), by = juce::jlimit (-0.4f, 0.4f, e.climb * 0.6f), cb = std::cos (e.steer * 0.3f), sb = std::sin (e.steer * 0.3f), lively = 0.4f + 0.6f * e.slowLoud;
                return each ([&] (float u0, float v0, int, int)
                {
                    float u = u0 * cb - v0 * sb, v = u0 * sb + v0 * cb;
                    const float far = std::exp (-(u * u + v * v) * 2.5f);
                    u -= bx * far;
                    v -= by * far;
                    const float r = std::sqrt (u * u + v * v) + 0.0001f, a = std::atan2 (v, u), depth = 0.45f / r + e.road * 2, near = unit (1.2f - 2.4f * (0.9f / (r * r)) * ja);
                    const float lane = analyser::square (analyser::square (0.5f + 0.5f * std::cos (a * 8))) * unit (1.3f - 4 * ja / r);
                    const float c = 0.3f + 0.12f * near * std::sin (depth * 4 * pi) + 0.9f * lane * (0.45f + 0.55f * near * (0.5f + 0.5f * std::sin (depth * 6 * pi))), fog = juce::jmin (1.0f, r * 2.2f);
                    return tinted (depth * 0.03f + std::abs (a) / pi * 0.2f + lane * 0.15f + hue) * (e.slowBright * fog * fog * (0.12f + 0.88f * c) * (0.8f + 0.4f * lively) + e.slowFlash * fog);
                });
            }
            case 7:
            {
                const float t = e.time * 0.7f, br = 0.55f + 0.45f * e.bright;
                struct Curtain { float tall, low, strong, ground; };
                std::vector<Curtain> all ((size_t) small.w);
                for (int i = 0; i < small.w; ++i)
                {
                    const float u = ((float) i * 2 / (float) (small.w - 1) - 1) * asp, sp = e.fine (std::abs (u) / asp);
                    all[(size_t) i] = { 0.3f + 1.2f * sp, 0.32f + 0.1f * std::sin (u * 2.1f + t * 0.6f) + 0.06f * std::sin (u * 5.3f - t), 0.45f + 1.4f * sp, 0.8f + 0.05f * std::sin (u * 3 + 1) + 0.03f * std::sin (u * 7.7f) };
                }
                return each ([&] (float u, float v, int i, int)
                {
                    const auto& q = all[(size_t) i];
                    const float up = q.low - v, x = u + 0.16f * std::sin (v * 2.6f + t * 0.7f + u * 1.3f);
                    const float s = (up >= 0 ? std::exp (-up * 2.6f / q.tall) : std::exp (up * 25)) * q.strong * br * (0.5f + 0.5f * std::sin (x * 23 + 3 * std::sin (x * 4 + t * 0.4f) + t * 0.3f)), sky = 1 - unit ((v - q.ground) / ja + 0.5f);
                    return (tinted (0.3f * unit (up / q.tall)) * s + Ink { 0.02f, 0.03f, 0.07f } + e.flash * 0.5f) * sky + Ink { 0.008f, 0.008f, 0.012f };
                });
            }
            case 11:
            {
                struct Shard { float x, y; Ink c; };
                std::array<Shard, 16> all;
                const float t = e.time * 0.25f;
                for (size_t k = 0; k < 16; ++k)
                {
                    const float n = (float) k, ph = analyser::part (n * 0.618034f);
                    all[k] = { asp * 0.85f * std::sin (t * (0.3f + 0.4f * ph) + n * 2.399f), 0.85f * std::sin (t * (0.25f + 0.35f * (1 - ph)) + n * 1.731f), tinted (n / 16 * 0.9f) * ((0.25f + 1.05f * e.bands[k]) * (0.55f + 0.45f * e.bright) + 0.25f * e.kick) };
                }
                return each ([&] (float u, float v, int, int)
                {
                    float d1 = 100, d2 = 100;
                    size_t k1 = 0;
                    for (size_t k = 0; k < 16; ++k)
                    {
                        const float d = analyser::square (u - all[k].x) + analyser::square (v - all[k].y);
                        if (d < d1) { d2 = d1; d1 = d; k1 = k; }
                        else if (d < d2) d2 = d;
                    }
                    const float open = unit ((std::sqrt (d2) - std::sqrt (d1) - 0.012f) * 40);
                    return all[k1].c * ((0.82f + 0.18f * std::sin (u * 9 + v * 13 + (float) k1 * 1.7f)) * (1.2f - 0.5f * juce::jmin (1.0f, std::sqrt (d1))) * open) + Ink { 0.04f, 0.04f, 0.05f } * (1 - open);
                });
            }
            case 12:
            {
                const float a = e.time * 0.05f + e.turn * 0.2f, mr = 0.985f * std::cos (a), mi = 0.985f * std::sin (a), cr = mr / 2 - (mr * mr - mi * mi) / 4, ci = mi / 2 - mr * mi / 2, ca = std::cos (e.turn * 0.3f), sa = std::sin (e.turn * 0.3f), zoom = 1.45f / (1 + 0.3f * e.slowBass + 0.2f * e.slowKick);
                return each ([&] (float u, float v, int, int)
                {
                    float x = (u * ca - v * sa) * zoom, y = (u * sa + v * ca) * zoom, x2 = x * x, y2 = y * y, trap = 100;
                    int n = 0;
                    for (; n < 28 && x2 + y2 < 16; ++n)
                    {
                        y = 2 * x * y + ci;
                        x = x2 - y2 + cr;
                        x2 = x * x;
                        y2 = y * y;
                        trap = juce::jmin (trap, x2 + y2);
                    }
                    if (n >= 28)
                    {
                        trap = std::sqrt (trap);
                        return tinted (0.5f + 0.9f * trap) * ((0.15f + 0.55f * analyser::square (1 - juce::jmin (1.0f, trap * 1.6f))) * (0.5f + 0.5f * e.slowBright) * (1 + 0.6f * e.slowBass)) + e.flash;
                    }
                    const float mu = (float) n + 1 - std::log2 (juce::jmax (0.0001f, std::log (x2 + y2) * 0.5f));
                    return tinted (mu * 0.045f) * (e.bright * unit (mu / 7)) + e.flash;
                });
            }
            case 13: return plate();
            default: return mould();
        }
    }

    void plate()
    {
        static constexpr int first[] { 3, 5, 4, 6, 5, 4, 7, 5, 6, 7, 8, 6 }, second[] { 1, 2, 1, 1, 3, 3, 2, 1, 4, 3, 1, 2 };
        const auto& e = ears;
        if (e.note != sand)
        {
            sand = e.note;
            if (settled >= 0.5f) { fromN = toN; fromM = toM; }
            toN = first[sand % 12] + juce::jmax (0, sand / 12 - 4) / 2;
            toM = second[sand % 12];
            settled = 0;
        }
        settled = juce::jmin (1.0f, settled + e.dt / 0.7f);
        const float k = settled * settled * (3 - 2 * settled), asp = (float) small.w / (float) small.h, wide = 0.06f + 0.2f * e.energy, tick = std::floor ((float) std::fmod (e.now, 1000.0) * 12) * 3.7f, br = 0.5f + 0.5f * e.slowBright;
        const auto wave = [] (int n, int count, float reach) { std::vector<float> v ((size_t) count); for (int i = 0; i < count; ++i) v[(size_t) i] = std::cos ((float) n * pi * ((float) i * 2 / (float) (count - 1) - 1) * reach); return v; };
        const auto a = wave (toN, small.w, asp / 2), b = wave (toM, small.w, asp / 2), c = wave (fromN, small.w, asp / 2), d = wave (fromM, small.w, asp / 2);
        const auto p = wave (toN, small.h, 0.5f), q = wave (toM, small.h, 0.5f), r = wave (fromN, small.h, 0.5f), s = wave (fromM, small.h, 0.5f);
        const Ink metal = tinted (0.55f), grains = tinted (0.08f) * 0.75f + 0.25f;
        each ([&] (float u, float v, int i, int j)
        {
            const auto x = (size_t) i, y = (size_t) j;
            const float in = 1 - 0.35f * (analyser::square (u / asp) + v * v), f = (1 - k) * (c[x] * s[y] - d[x] * r[y]) + k * (a[x] * q[y] - b[x] * p[y]);
            float dust = std::exp (-analyser::square (f / wide));
            const auto seed = (juce::uint32) (i * 374761393 + j * 668265263 + (int) tick * 69069), mixed = (seed ^ (seed >> 13)) * 1274126177u;
            dust *= (1 - 0.45f * e.energy + 0.45f * e.energy * (float) (mixed >> 16 & 1023) / 1023) * br * in;
            return metal * ((0.1f + 0.04f * (1 - v)) * in) + grains * dust;
        });
    }

    void mould()
    {
        const auto& e = ears;
        const int sw = small.w, sh = small.h;
        const auto cells = (size_t) (sw * sh);
        if (slime.size() != cells)
        {
            slime.assign (cells, 0);
            trail.assign (cells, 0);
            walkers.resize (5000);
            for (size_t n = 0; n < walkers.size(); ++n)
            {
                const float a = rnd (circle), r = rnd ((float) juce::jmin (sw, sh) * 0.25f);
                walkers[n] = { (float) sw / 2 + std::cos (a) * r, (float) sh / 2 + std::sin (a) * r, a, (int) n % 16 };
            }
        }
        float scatter = 0;
        if (kick()) scatter = 0.15f + 0.25f * e.kicks.strength;
        if (onset() && e.calm) scatter = juce::jmax (scatter, 0.05f + 0.15f * e.onsets.strength);
        scattered = juce::jmax (scattered, scatter);
        for (owed = juce::jmin (3.0f, owed + e.dt * 30); owed >= 1; owed -= 1)
        {
            const float size = (float) sw / 160, far = 7 * size, look = 0.35f + 0.55f * e.slowMid, bend = 0.25f + 0.2f * e.slowMid, pace = size * (0.35f + 1.4f * e.slowLoud + 2 * e.slowKick) * (0.4f + 1.2f * e.speed) * 2, food = (float) cells / 14400;
            const auto smell = [&] (const Walker& q, float a) { const int x = ((int) std::floor (q.x + std::cos (a) * far) + sw) % sw, y = ((int) std::floor (q.y + std::sin (a) * far) + sh) % sh; return slime[(size_t) (juce::jlimit (0, sh - 1, y) * sw + juce::jlimit (0, sw - 1, x))]; };
            for (auto& q : walkers)
            {
                if (scattered > 0 && rnd (1) < scattered) q.way = rnd (circle);
                const float ahead = smell (q, q.way), left = smell (q, q.way - look), right = smell (q, q.way + look);
                if (ahead < left && ahead < right) q.way += rnd (1) < 0.5f ? -bend : bend;
                else if (! (ahead > left && ahead > right)) q.way += left > right ? -bend : right > left ? bend : 0;
                q.x = std::fmod (q.x + std::cos (q.way) * pace + (float) sw, (float) sw);
                q.y = std::fmod (q.y + std::sin (q.way) * pace + (float) sh, (float) sh);
                slime[(size_t) (juce::jmin (sh - 1, (int) q.y) * sw + juce::jmin (sw - 1, (int) q.x))] += (0.3f + 0.9f * e.soft[(size_t) q.band]) * food;
            }
            scattered = 0;
            const float keep = 0.86f + 0.08f * (1 - e.energy);
            for (int j = 0; j < sh; ++j)
                for (int i = 0; i < sw; ++i)
                {
                    const auto o = (size_t) (j * sw + i);
                    const bool edge = i == 0 || j == 0 || i == sw - 1 || j == sh - 1;
                    trail[o] = edge ? slime[o] * keep * 0.8f : (slime[o] * 4 + slime[o - 1] + slime[o + 1] + slime[o - (size_t) sw] + slime[o + (size_t) sw]) * 0.125f * keep;
                }
            std::swap (slime, trail);
        }
        each ([&] (float, float, int i, int j)
        {
            float br = 1 - std::exp (-slime[(size_t) (j * sw + i)] * 0.16f);
            const Ink c = tinted (0.55f * br);
            br *= (0.4f + 0.6f * br) * (0.35f + 0.75f * e.slowBright);
            return c * (br * 1.2f) + 0.25f * br * br * br;
        });
    }

    // Pictures that leave a trace

    float leave (float zoom, float rotate, float keep, Ink tint = { 1, 1, 1 })
    {
        std::swap (page.pixels, old.pixels);
        for (auto& q : old.pixels) q = { juce::jmin (1.0f, q.r), juce::jmin (1.0f, q.g), juce::jmin (1.0f, q.b) };
        const float k = std::pow (keep, frame);
        const auto slow = [&] (float v) { return std::pow (v, frame) * k; };
        page.warp (old, std::pow (zoom, frame), rotate * frame, { slow (tint.r), slow (tint.g), slow (tint.b) });
        page.add = true;
        return (1 - k) / (1 - keep);
    }

    void nebula (const Sound& s)
    {
        const auto& e = ears;
        const Ink wash = tinted (0) * 0.03f + 0.975f;
        const float each = leave (1.012f + 0.035f * e.bass * (0.5f + e.speed) + 0.07f * e.kick, (0.004f + 0.03f * (e.highMid - e.lowMid)) * (0.4f + 1.2f * e.speed), 0.86f + 0.08f * (1 - e.treble), wash);
        const float x0 = cx + W * 0.04f * std::sin (e.time * 0.37f), y0 = cy + H * 0.04f * std::sin (e.time * 0.29f + 1), r0 = juce::jmin (W, H) * (0.14f + 0.04f * e.bass + 0.06f * e.kick), spin = e.time * 0.15f;
        constexpr int n = 120;
        for (int k = 0; k <= 2 * n; ++k)
        {
            const float t = (float) (k % n) / n, m = t < 0.5f ? t * 2 : (1 - t) * 2, r = r0 * (1 + 1.1f * e.band (m)), a = circle * t + spin, x = x0 + std::cos (a) * r, y = y0 + std::sin (a) * r;
            if (k > 0 && k <= n) page.line (lastX, lastY, x, y, tinted (m * 0.5f), each * 1.1f * (0.4f + 0.6f * e.bright), 2.4f * sc);
            lastX = x;
            lastY = y;
            if (k == n) break;
        }
        const float *l = s.last (0, 1024), *r = s.last (1, 1024), gain = 0.8f + 2.5f * e.sens;
        for (int k = 0; k <= n; ++k)
        {
            const int i = 1023 - (n - k % n) * 8;
            const float v = s.quiet < 0.3 ? juce::jlimit (-0.9f, 0.9f, (l[i] + r[i]) / 2 * gain) : 0, far = r0 * 0.55f * (1 + v), a = circle * (float) k / n - spin * 1.7f, x = x0 + std::cos (a) * far, y = y0 + std::sin (a) * far;
            if (k > 0) page.line (lastX, lastY, x, y, tinted (0.5f), each * (0.35f + 0.4f * e.loud), 1.4f * sc);
            lastX = x;
            lastY = y;
        }
        spray();
    }

    struct Spark { float x = 0, y = 0, vx = 0, vy = 0, life = 0, hue = 0; int kind = 0; };

    void spray()
    {
        const auto& e = ears;
        const auto more = [&] (int count, float strength)
        {
            for (auto& q : sparks)
            {
                if (count <= 0) break;
                if (q.life > 0) continue;
                const float a = rnd (circle), v = 0.15f + rnd (0.35f) * (0.5f + strength);
                q = { both(), both(), std::cos (a) * v, std::sin (a) * v, 0.6f + rnd (0.4f), rnd (1), 0 };
                --count;
            }
        };
        if (std::exchange (sparkedSnap, e.snaps.count) != e.snaps.count) more (4 + (int) (10 * e.snaps.strength), e.snaps.strength);
        if (std::exchange (sparked, e.onsets.count) != e.onsets.count && e.calm) more (3 + (int) (8 * e.onsets.strength), e.onsets.strength);
        page.add = true;
        for (auto& q : sparks)
        {
            if (q.life <= 0) continue;
            q.x += q.vx * e.dt;
            q.y += q.vy * e.dt;
            q.life -= e.dt * 1.4f;
            const float a = unit (q.life), x = (q.x + 1) / 2 * W, y = (q.y + 1) / 2 * H;
            page.disc (x, y, (1 + 2 * a) * sc, tinted (q.hue * 0.3f + 0.25f) + 0.4f, 0.9f * a);
            page.glow (x, y, (4 + 6 * a) * sc, tinted (q.hue * 0.3f + 0.25f), 0.4f * a);
        }
    }

    void fireworks()
    {
        auto& e = ears;
        const float each = leave (1, 0, 0.84f), asp = W / H;
        const auto room = [&] () -> Spark* { for (auto& q : shots) if (q.life <= 0) return &q; return nullptr; };
        const auto burst = [&] (float x, float y, float hue, int count, float fast)
        {
            for (int k = 0; k < count; ++k)
                if (auto* q = room()) { const float a = rnd (circle), v = (0.3f + rnd (0.7f)) * fast; *q = { x, y, std::cos (a) * v, std::sin (a) * v - 0.05f, 0.8f + rnd (0.7f), hue + (k % 3 == 0 ? 0.12f : 0), 0 }; }
        };
        const auto shell = [&] (float strength)
        {
            const float x = 0.15f + rnd (0.7f), y = 0.15f + rnd (0.35f), hue = (float) e.loudest() / 16 * 0.8f + rnd (0.15f);
            burst (x, y, hue, 50 + (int) (70 * strength), 0.25f + 0.3f * strength);
            if (auto* q = room()) *q = { x, y, 0, 0, 1, hue, 2 };
        };
        if (kick()) shell (0.4f + 0.6f * e.kicks.strength);
        if (snap()) burst (0.1f + rnd (0.8f), 0.1f + rnd (0.5f), rnd (1), 12 + (int) (18 * e.snaps.strength), 0.1f + 0.12f * e.snaps.strength);
        if (onset() && e.calm) shell (0.2f + 0.6f * e.onsets.strength);
        if (e.now - e.kicks.at > 2.5 && e.now - e.onsets.at > 1.5 && e.loud > 0.3f && (rockets += e.dt * (0.3f + 0.9f * e.loud) * (0.4f + e.speed)) >= 1)
        {
            rockets = 0;
            if (auto* q = room()) *q = { 0.12f + rnd (0.76f), 1.02f, both() * 0.08f, -(0.85f + rnd (0.25f) + 0.05f * e.loud), 1, (float) e.loudest() / 16 * 0.8f + rnd (0.15f), 1 };
        }
        for (auto& q : shots)
        {
            if (q.life <= 0) continue;
            if (q.kind == 2)
            {
                q.life -= e.dt * 5;
                const float a = juce::jmax (0.0f, q.life);
                page.line (q.x * W, q.y * H, q.x * W, (q.y + 0.35f * a) * H, tinted (q.hue) + 0.5f, 0.7f * a * each, 1.5f * sc);
                page.glow (q.x * W, q.y * H, (4 + 22 * a) * sc, tinted (q.hue) + 0.5f, 0.9f * a * each);
                continue;
            }
            if (q.kind == 1)
            {
                q.vy += 0.75f * e.dt;
                q.x += q.vx * e.dt / asp;
                q.y += q.vy * e.dt;
                page.disc (q.x * W, q.y * H, 1.7f * sc, { 1, 0.92f, 0.8f }, 0.9f * each);
                if (q.vy > -0.08f) { q.life = 0; burst (q.x, q.y, q.hue, 40 + (int) (50 * e.loud), 0.2f + 0.2f * e.loud); }
                continue;
            }
            const float drag = std::exp (-e.dt * 1.3f);
            const float x0 = q.x, y0 = q.y;
            q.vx *= drag;
            q.vy = q.vy * drag + 0.22f * e.dt;
            q.x += q.vx * e.dt / asp;
            q.y += q.vy * e.dt;
            q.life -= e.dt * 0.55f;
            const float a = unit (q.life * 1.5f);
            page.line (x0 * W, y0 * H, q.x * W, q.y * H, tinted (q.hue) + 0.3f * a, a * 0.8f * each, (0.9f + 1.3f * a) * sc);
            page.disc (q.x * W, q.y * H, (0.8f + 1.2f * a) * sc, tinted (q.hue) + 0.3f * a, a * 0.8f * each);
        }
    }

    void silk()
    {
        const auto& e = ears;
        leave (1, 0, 0.965f);
        struct Born { static void at (SightPane& p, Thread& q, int n) { q = { p.both(), p.both(), 0.3f + p.rnd (0.7f), n % 16 }; } };
        if (threads.empty()) { threads.resize (900); for (size_t n = 0; n < threads.size(); ++n) Born::at (*this, threads[n], (int) n); }
        const float asp = W / H, k = 3.3f * (1 + 0.8f * e.mid), t = e.time;
        for (size_t n = 0; n < threads.size(); ++n)
        {
            auto& q = threads[n];
            const float a = pi * (std::sin (q.x * asp * 1.7f + t * 0.3f) + std::cos (q.y * 2.1f - t * 0.25f) + 0.5f * std::sin ((q.x * asp + q.y) * k + t * 0.5f)), loud = e.bands[(size_t) q.band], v = (0.08f + 0.3f * e.speed) * (0.3f + 1.3f * loud + 0.6f * e.bass + 1.5f * e.kick) * e.dt;
            const float x = q.x + std::cos (a) * v / asp, y = q.y + std::sin (a) * v;
            q.life -= e.dt * 0.2f;
            if (q.life <= 0 || std::abs (x) > 1.02f || std::abs (y) > 1.02f) { Born::at (*this, q, (int) n); continue; }
            page.line ((q.x + 1) / 2 * W, (q.y + 1) / 2 * H, (x + 1) / 2 * W, (y + 1) / 2 * H, tinted ((float) q.band / 16 * 0.7f), (0.12f + 0.5f * loud) * juce::jmin (1.0f, q.life * 4), 1.4f * sc);
            q.x = x;
            q.y = y;
        }
    }

    void phosphor (const Sound& s)
    {
        const auto& e = ears;
        const float each = leave (1.004f, 0, 0.8f);
        const int skip = s.rate > 60000 ? s.rate > 120000 ? 8 : 4 : 2, n = 800;
        const float *l = s.last (0, n * skip), *r = s.last (1, n * skip);
        double power = 0;
        for (int k = 0; k < n; ++k) power += (l[k * skip] * l[k * skip] + r[k * skip] * r[k * skip]) / 2;
        const float strong = s.quiet < 0.3 ? (float) std::sqrt (power / n) : 0;
        beam += (juce::jmax (0.0003f, strong) - beam) * (1 - std::exp (-e.dt / (strong > beam ? 0.3f : 1.5f)));
        const float gain = juce::jmin (W, H) * (0.14f + 0.12f * e.sens) / beam;
        if (s.quiet > 0.3) return;
        for (int c = 0; c < 3; ++c)
        {
            const float a = e.turn * 0.6f + (float) c * circle / 3, ca = std::cos (a), sa = std::sin (a);
            for (int k = 0; k < n; ++k)
            {
                const float side = (l[k * skip] - r[k * skip]) / 2 * gain, up = -(l[k * skip] + r[k * skip]) / 2 * gain, x = cx + side * ca - up * sa, y = cy + side * sa + up * ca;
                if (k > 0) page.line (lastX, lastY, x, y, tinted ((float) k / n * 0.3f + (float) c * 0.33f), (0.18f + 0.3f * e.loud) * each, 1.3f * sc);
                lastX = x;
                lastY = y;
            }
        }
    }

    void chroma()
    {
        const auto& e = ears;
        const float each = leave (1.006f, 0, 0.8f), size = juce::jmin (W, H), r0 = size * 0.07f;
        const auto way = [&] (int k) { return -pi / 2 + (float) k * circle / 12 + e.turn * 0.1f; };
        const auto tall = [&] (int k) { return size * (0.06f + 0.32f * e.chroma[(size_t) (k * 7 % 12)]); };
        for (int k = 0; k < 12; ++k)
        {
            const float v = e.chroma[(size_t) (k * 7 % 12)], ca = std::cos (way (k)), sa = std::sin (way (k)), far = tall (k), wide = far * 0.3f + r0 * 0.25f;
            const auto spot = [&] (float out, float side) { return juce::Point<float> (cx + ca * out - sa * side, cy + sa * out + ca * side); };
            const juce::Point<float> petal[] { spot (r0, wide * 0.3f), spot (r0 + far * 0.55f, wide), spot (r0 + far, 0), spot (r0 + far * 0.55f, -wide), spot (r0, -wide * 0.3f) };
            page.shape (petal, 5, tinted ((float) k / 12), (0.12f + 0.5f * v) * each);
        }
        bool first = true;
        for (int k = 0; k <= 12; ++k)
        {
            if (e.chroma[(size_t) (k % 12 * 7 % 12)] <= 0.55f) continue;
            const float x = cx + std::cos (way (k % 12)) * (r0 + tall (k % 12)), y = cy + std::sin (way (k % 12)) * (r0 + tall (k % 12));
            if (! first) page.line (lastX, lastY, x, y, { 1, 1, 1 }, 0.35f * e.slowBright * each, 1.6f * sc);
            first = false;
            lastX = x;
            lastY = y;
        }
        page.disc (cx, cy, r0 * (0.8f + 0.4f * e.energy), tinted ((float) (e.note % 12) / 12), (0.25f + 0.4f * e.energy) * each);
    }

    void globe()
    {
        const auto& e = ears;
        const float each = leave (1, 0, 0.5f), y0 = H * 0.46f, r = juce::jmin (W, H) * 0.4f, core = r * 0.1f;
        const bool one = kick(), two = onset(), hit = one || (two && e.calm);
        zap = juce::jmax (zap * std::exp (-e.dt / 0.15f), hit ? 1.0f : 0.0f);
        constexpr int joints = 22;
        const int many = juce::jmin (16, 4 + (int) (10 * e.energy + 4 * zap));
        const float t0 = (float) std::fmod (e.now, 1000.0);
        for (int i = 0; i < many; ++i)
        {
            auto& q = arcs[(size_t) i];
            if (q.wait == 0) q.way = q.to = rnd (circle);
            if ((q.wait -= e.dt) <= 0 || hit) { q.to = q.way + both() * 1.6f; q.wait = 0.6f + rnd (1.4f); }
            q.way += (q.to - q.way) * (1 - std::exp (-e.dt / 0.5f));
            const float dx = std::cos (q.way), dy = std::sin (q.way), v = e.soft[(size_t) (i * 5 % 16)], br = (0.35f + 0.8f * v) * (0.6f + 0.4f * e.slowBright) + 0.5f * zap;
            const Ink c = tinted ((float) i / 16 * 0.25f);
            float x = 0, y = 0;
            for (int k = 0; k <= joints; ++k)
            {
                const float t = (float) k / joints, off = r * 0.14f * std::sin (pi * t) * (0.6f * std::sin (t * 7 + t0 * (6 + 8 * v) + (float) i * 3) + 0.4f * std::sin (t * 19 - t0 * 11 + (float) i)) + (k > 0 && k < joints ? both() * r * 0.02f * (1 + 2 * zap) : 0);
                x = cx + dx * (core + (r - core) * t) - dy * off;
                y = y0 + dy * (core + (r - core) * t) + dx * off;
                if (k > 0)
                {
                    page.line (lastX, lastY, x, y, c, 0.3f * br * each, 5 * sc);
                    page.line (lastX, lastY, x, y, c + 0.35f, 0.9f * br * each, 1.4f * sc);
                }
                lastX = x;
                lastY = y;
            }
            page.glow (x, y, r * 0.09f, c, 0.7f * br * each);
        }
        const float size = core * (1 + 0.3f * e.slowBass + 0.4f * zap);
        page.glow (cx, y0, size * 3, tinted (0.05f), 0.9f * each);
        page.disc (cx, y0, size, { 1, 1, 1 }, 0.8f * each);
        page.ring (cx, y0, r, { 0.75f, 0.8f, 0.95f }, 0.3f * each, 1.2f * sc);
        page.ring (cx, y0, r * 0.92f, { 1, 1, 1 }, 0.18f * each, 2 * sc, -2.77f, -1.82f);
        page.add = false;
        const float base = y0 + r * 0.97f;
        const juce::Point<float> stand[] { { cx - r * 0.35f, base }, { cx + r * 0.35f, base }, { cx + r * 0.55f, H + 1 }, { cx - r * 0.55f, H + 1 } };
        page.shape (stand, 4, { 0.08f, 0.08f, 0.1f }, 1);
        page.line (cx - r * 0.35f, base, cx + r * 0.35f, base, { 0.3f, 0.3f, 0.34f }, 1, 1.2f * sc);
    }

    void harmonograph()
    {
        const auto& e = ears;
        const float each = leave (1, 0, 0.88f);
        int one = -1, two = -1;
        float v1 = 0.25f, v2 = 0.25f;
        for (int i = 0; i < 12; ++i)
        {
            const float v = e.chroma[(size_t) i];
            if (v > v1) { v2 = v1; two = one; v1 = v; one = i; }
            else if (v > v2) { v2 = v; two = i; }
        }
        int apart = one >= 0 && two >= 0 ? (two - one + 12) % 12 : 0;
        if (apart > 6) apart = 12 - apart;
        static constexpr float ratios[] { 2, 32 / 15.0f, 9 / 4.0f, 6 / 5.0f, 5 / 4.0f, 4 / 3.0f, 45 / 32.0f };
        ratio += (std::log (ratios[apart]) - ratio) * (1 - std::exp (-e.dt / 1.2f));
        swing += e.dt * (0.3f + 1.2f * e.speed);
        reach += (0.45f + 0.4f * e.energy + 0.3f * e.slowKick - reach) * (1 - std::exp (-e.dt / 0.3f));
        const float f = std::exp (ratio), size = juce::jmin (W, H) * 0.42f * reach;
        constexpr int n = 1100;
        for (int i = 0; i <= n; ++i)
        {
            const float p = (float) i / n, t = swing * 2 + circle * 9 * p, d = std::exp (-p * 1.2f) / 1.55f * size;
            const float x = cx + d * (std::sin (t + swing * 0.3f) + 0.55f * std::sin (1.004f * t + 1.3f)), y = cy + d * (std::sin (f * t + swing * 0.21f + 0.6f) + 0.55f * std::sin (f * 0.996f * t + 2.1f));
            if (i > 0) page.line (lastX, lastY, x, y, tinted (0.5f * p), 0.5f * (1 - 0.7f * p) * each, 1.3f * sc);
            lastX = x;
            lastY = y;
        }
    }

    // Pictures drawn anew each time

    void stars()
    {
        const auto& e = ears;
        page.fill (tinted (0) * (e.kick > 0.02f ? 0.12f * e.kick : 0));
        const auto born = [&] (Star& q, bool far) { q = { both(), both(), far ? 1 : 0.05f + rnd (0.95f), random.nextInt (16) }; };
        if (warpStars.empty()) { warpStars.resize (400); for (auto& q : warpStars) born (q, false); }
        const float dz = e.dt * (0.12f + 0.5f * e.speed) * (0.4f + 2.4f * e.bass + e.loud + 4 * e.kick), f = juce::jmax (W, H) / 2, cr = std::cos (e.turn / 2), sr = std::sin (e.turn / 2);
        page.add = true;
        for (auto& q : warpStars)
        {
            const float before = q.z;
            q.z -= dz;
            if (q.z <= 0.02f) { born (q, true); continue; }
            const float xr = q.x * cr - q.y * sr, yr = q.x * sr + q.y * cr, x = cx + xr / q.z * f, y = cy + yr / q.z * f;
            if (x < -20 || y < -20 || x > W + 20 || y > H + 20) { born (q, true); continue; }
            const float loud = e.bands[(size_t) q.band], a = juce::jmin (1.0f, (1 - q.z) * 1.4f) * (0.3f + 0.7f * loud), hue = (float) q.band / 16 * 0.8f;
            page.line (cx + xr / before * f, cy + yr / before * f, x, y, tinted (hue) + 0.25f, a, (0.8f + (1 - q.z) * 1.2f) * sc);
            page.disc (x, y, (0.5f + (1 - q.z) * 0.8f) * sc, tinted (hue) + 0.25f, a);
            if (q.z < 0.35f) page.glow (x, y, (0.35f - q.z) * (14 + 20 * loud) * sc + 1, tinted (hue), a * 0.8f);
        }
        spray();
    }

    void ridges()
    {
        const auto& e = ears;
        constexpr int rows = 48, n = 64;
        for (gap += e.dt; gap >= 1 / 30.0f; gap -= 1 / 30.0f) { front = (front + 1) % rows; past[(size_t) front] = e.thin; }
        page.fill ({});
        const float slide = gap * 30;
        std::array<juce::Point<float>, n + 2> line;
        for (int a = rows - 1; a >= 0; --a)
        {
            const float p = ((float) a + slide) / rows, y0 = H * (0.93f - 0.66f * std::pow (p, 0.85f)), wide = W * (0.84f - 0.38f * p), tall = H * 0.36f * (1 - 0.55f * p), a1 = 1 - 0.8f * p;
            const auto& q = past[(size_t) ((front - a + rows) % rows)];
            for (int k = 0; k < n; ++k) line[(size_t) k] = { cx - wide / 2 + wide * (float) k / (n - 1), y0 - tall * q[(size_t) k] * (0.25f + 0.75f * std::sin (pi * (float) k / (n - 1))) - 1 };
            line[n] = { line[n - 1].x, y0 + 1 };
            line[n + 1] = { line[0].x, y0 + 1 };
            page.shape (line.data(), n + 2, {}, 1);
            for (size_t k = 1; k < n; ++k) page.line (line[k - 1].x, line[k - 1].y, line[k].x, line[k].y, tinted (0.45f * p + 0.25f * q[k]) * (0.6f + 0.6f * q[k]), a1, 1.4f * sc);
        }
    }

    void skyline()
    {
        const auto& e = ears;
        const float ground = std::floor (H * 0.7f), t = (float) std::fmod (e.now, 1000.0), mx = W * 0.8f, my = H * 0.18f, moon = H * (0.06f + 0.015f * e.slowBass);
        const Ink sky = tinted (0.6f) * 0.06f, dusk = tinted (0.15f);
        page.shade (0, 0, W, ground, sky, dusk * (0.35f * e.slowBright));
        page.add = true;
        page.glow (mx, my, moon * 3.4f, dusk, 0.3f);
        page.add = false;
        page.disc (mx, my, moon, dusk + 0.5f, 0.85f);
        page.rect (0, ground, W, H - ground, { 0.02f, 0.02f, 0.035f });
        constexpr int n = 32;
        const float each = W / n;
        for (int i = 0; i < n; ++i)
        {
            const auto k = (size_t) i;
            const float to = juce::jmax (e.thin[2 * k], e.thin[2 * k + 1]);
            auto& v = houses[k];
            v += (to - v) * (1 - std::exp (-e.dt / (to > v ? 0.04f : 0.25f)));
            roofs[k] = juce::jmax (v, roofs[k] - e.dt * 0.12f);
            const float nn = (float) i, wide = each * (0.72f + 0.22f * mess (nn + 3)), x = nn * each + (each - wide) / 2, low = H * (0.06f + 0.07f * mess (nn + 11)), tall = low + v * H * 0.5f, top = ground - tall;
            const Ink c = tinted (nn / n * 0.6f);
            const float pane = juce::jmax (1.5f, wide / 7);
            const int across = juce::jmax (1, (int) ((wide - pane) / (pane * 2))), floors = (int) ((tall - pane * 2) / (pane * 2.2f));
            page.rect (x, top, wide, tall, { 0.045f, 0.045f, 0.065f });
            page.rect (x, ground, wide, tall * 0.9f, c * (0.06f * v) + Ink { 0.05f, 0.05f, 0.075f });
            const float lights = 0.2f + 0.75f * v, inset = (wide - pane - (float) across * pane * 2) / 2 + pane;
            for (int j = 0; j < floors * across; ++j)
            {
                if (mess (nn * 131 + (float) j * 7.3f) >= lights) continue;
                const float a = 0.55f + 0.45f * mess (nn * 17 + (float) j), level = (float) (j / across), wx = x + inset + (float) (j % across) * pane * 2, wy = ground - pane * 2 - level * pane * 2.2f, down = ground + (ground - wy + pane) * 0.9f;
                page.rect (wx, wy - pane, pane, pane, c * 0.8f + 0.25f, a);
                if (down < H) page.rect (wx + std::sin (level * 1.3f + t * 2) * 1.5f * sc, down, pane, pane * 0.7f, c, 0.5f * a * (1 - 0.5f * (down - ground) / juce::jmax (1.0f, H - ground)));
            }
            page.add = true;
            page.line (x, top, x + wide, top, c, 0.5f + 0.5f * v, 1.2f * sc);
            page.line (x, ground + tall * 0.9f, x + wide, ground + tall * 0.9f, c, 0.25f + 0.25f * v, 1.2f * sc);
            const float peak = ground - (low + roofs[k] * H * 0.5f) - 5 * sc, mirror = ground + (ground - peak) * 0.9f, mid = x + wide / 2;
            page.disc (mid, peak, 1.6f * sc, c + 0.4f, 0.9f);
            page.glow (mid, peak, 7 * sc, c, 0.5f);
            if (mirror < H) page.disc (mid + std::sin (t * 2 + nn) * 1.5f * sc, mirror, 1.6f * sc, c, 0.4f);
            page.add = false;
        }
        page.shade (0, ground, W, H - ground, {}, {}, 0.05f, 0.4f);
        page.add = true;
        for (float y = ground + 2; y < H; y += 4 * sc)
        {
            const float wide = moon * (0.5f + 0.7f * mess (std::floor ((y - ground) / (4 * sc)) + std::floor (t * 6)));
            page.rect (mx - wide + std::sin (y / sc * 0.15f + t * 2) * 3 * sc, y, wide * 2, 1.5f * sc, dusk, 0.22f * (1 - (y - ground) / juce::jmax (1.0f, H - ground)));
        }
        page.add = false;
        for (int k = 0; k < 14; ++k) page.rect (mess ((float) k + 80) * W + std::sin (t * 0.5f + (float) k) * 20 * sc, ground + 4 + mess ((float) k + 50) * (H - ground - 8), (20 + 60 * mess ((float) k + 90)) * sc, sc, { 0.6f, 0.65f, 0.8f }, 0.06f + 0.06f * e.slowBright);
    }

    static bool black (int pc) { return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; }
    static float white (int n) { static constexpr int places[] { 0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6 }; return (float) (n / 12 * 7 + places[n % 12] - 12); }

    void score()
    {
        const auto& e = ears;
        const float key = W / 52, thin = key * 0.6f, deep = juce::jmax (40 * sc, H * 0.17f), top = H - deep, rail = juce::jmax (4.0f, std::floor (10 * sc)), edge = top - rail;
        page.fill (tinted (0.6f) * 0.035f);
        for (size_t i = 0; i < Ears::notes; ++i) lit[i] += (e.keys[i] - lit[i]) * (1 - std::exp (-e.dt / (e.keys[i] > lit[i] ? 0.04f : 0.5f)));
        rise (key, edge);
        for (float c = 0; c < rail; c += 1) { const float a = 0.5f + 0.5f * std::sin (pi * c / rail); page.rect (0, edge + c, W, 1, { 0.2f + 0.26f * a, 0.22f + 0.29f * a, 0.26f + 0.34f * a }); }
        page.rect (0, top, W, deep, { 0.2f, 0.22f, 0.26f });
        for (int n = 21; n <= 108; ++n)
        {
            if (black (n % 12)) continue;
            const float v = juce::jmin (1.0f, lit[(size_t) (n - 21)] * 1.4f), x = std::floor (white (n) * key) + juce::jmax (1.0f, std::floor (sc)), wide = std::floor ((white (n) + 1) * key) - x;
            const Ink c = Ink { 0.95f, 0.96f, 0.97f }.towards (tinted ((float) (n % 12) / 12) * 0.8f + 0.25f, v);
            page.shade (x, top, wide, deep, c, c + -0.12f);
            page.rect (x, top, wide, 2 * sc, {}, 0.22f);
        }
        for (int n = 22; n < 108; ++n)
        {
            if (! black (n % 12)) continue;
            const float v = juce::jmin (1.0f, lit[(size_t) (n - 21)] * 1.4f), x = std::floor ((white (n - 1) + 1) * key - thin / 2), tall = deep * 0.63f;
            const Ink c = Ink { 0.075f, 0.08f, 0.09f }.towards (tinted ((float) (n % 12) / 12) * 0.85f, v);
            page.rect (x + sc, top, thin, tall + 2 * sc, {}, 0.35f);
            page.shade (x, top, thin, tall, c, c + 0.1f);
            page.rect (x + thin * 0.2f, top + tall - 7 * sc, thin * 0.6f, 5 * sc, { 1, 1, 1 }, 0.1f);
        }
    }

    // Smoke or paint, carried upwards by a field of slow and fast whirls

    void rise (float key, float edge)
    {
        const auto& e = ears;
        static constexpr int sizes[] { 110, 170, 240, 320 };
        const int gw = sizes[get (sightFine)], gh = juce::jlimit (24, 300, (int) ((float) gw * edge / W));
        const bool paintLook = get (sightLook) == 1;
        for (auto& q : smoke) q.size (gw, gh);
        auto &src = smoke[flip ? 1u : 0u], &dst = smoke[flip ? 0u : 1u];
        flip = ! flip;
        const float dt = juce::jmin (0.05f, e.dt), scaleX = (float) gw / W, soft = juce::jmax (0.45f, key * scaleX * 0.16f), give = dt * (paintLook ? 1.3f : 2.2f) * (0.6f + 0.6f * e.slowBright);
        for (int i = 0; i < Ears::notes; ++i)
        {
            const float v = lit[(size_t) i];
            if (v <= 0.01f) continue;
            const int n = 21 + i;
            const float x = (black (n % 12) ? white (n - 1) + 1 : white (n) + 0.5f) * key * scaleX;
            const Ink c = tinted ((float) (n % 12) / 12);
            for (int k = juce::jmax (0, (int) (x - soft * 3)), last = juce::jmin (gw - 1, (int) std::ceil (x + soft * 3)); k <= last; ++k)
            {
                float a = v * std::exp (-analyser::square (((float) k - x) / soft) / 2) * give;
                for (int row = gh - 1; row > gh - 4; --row)
                {
                    auto& q = src.row (row)[k];
                    a *= juce::jmax (0.0f, 1 - juce::jmax (q.r, q.g, q.b) / 1.4f);
                    q = q + c * a;
                    a *= 0.6f;
                }
            }
        }
        const float t = e.even * 0.8f, up = (0.3f + 0.12f * e.slowLoud) * (0.5f + e.speed) * (float) gh * (paintLook ? 1.35f : 1.0f), keep = std::exp (-dt / (paintLook ? 8.0f : 1.5f));
        for (int j = 0; j < gh; ++j)
        {
            const float high = 1 - (float) j / (float) (gh - 1), wild = (0.15f + 1.4f * high * high) * (0.7f + 0.6f * e.slowMid) * (float) gh * (paintLook ? 0.5f : 1.0f), py = (float) j / (float) gh;
            for (int i = 0; i < gw; ++i)
            {
                const float px = (float) i / (float) gh, a = std::cos (4.1f * px + 3.3f * py + t * 0.9f), b = std::cos (-6.7f * px + 5.2f * py - t * 1.3f + 1.7f), c = std::cos (11.3f * px - 9.1f * py + t * 2.1f + 0.4f), d = std::cos (19.7f * px + 14.3f * py - t * 3.3f + 2.9f), f = std::cos (-31.3f * px + 27.1f * py + t * 4.7f + 1.1f);
                const float u = 0.33f * a + 0.312f * b - 0.4095f * c + 0.3575f * d + 0.3252f * f, v = -(0.41f * a - 0.402f * b + 0.5085f * c + 0.4925f * d - 0.3756f * f);
                const float x = juce::jlimit (0.0f, (float) gw - 1.001f, (float) i - u * wild * dt), y = juce::jlimit (0.0f, (float) gh - 1.001f, (float) j - (v * wild - up) * dt), fx = x - std::floor (x), fy = y - std::floor (y);
                const Ink* q = src.row ((int) y) + (int) x;
                dst.row (j)[i] = q[0].towards (q[1], fx).towards (q[gw].towards (q[gw + 1], fx), fy) * keep;
            }
        }
        const float br = (0.7f + 0.4f * e.slowBright) * juce::jlimit (0.35f, 1.6f, 1.1f / juce::jmax (0.0001f, thick));
        float most = 0;
        for (const auto& q : dst.pixels) most = juce::jmax (most, q.r, q.g, q.b);
        thick += (juce::jmax (0.5f, most) - thick) * (1 - std::exp (-e.dt / (most > thick ? 0.6f : 2.5f)));
        look.size (gw, gh);
        const auto sum = [&] (int x, int y) { const auto& q = dst.row (juce::jlimit (0, gh - 1, y))[juce::jlimit (0, gw - 1, x)]; return q.r + q.g + q.b; };
        for (int j = 0; j < gh; ++j)
            for (int i = 0; i < gw; ++i)
            {
                const Ink q = dst.row (j)[i];
                const float m = juce::jmax (q.r, q.g, q.b);
                auto& to = look.row (j)[i];
                to = {};
                if (m <= 0.002f) continue;
                if (paintLook)
                {
                    float nx = -2 * (sum (i + 1, j) - sum (i - 1, j)), ny = -2 * (sum (i, j + 1) - sum (i, j - 1));
                    const float nz = 1 / std::sqrt (nx * nx + ny * ny + 1);
                    nx *= nz;
                    ny *= nz;
                    const float lit1 = juce::jmax (0.0f, -0.48f * nx - 0.62f * ny + 0.62f * nz), shine = std::pow (juce::jmax (0.0f, -0.26f * nx - 0.34f * ny + 0.9f * nz), 32.0f) * 0.5f * juce::jmin (1.0f, m * 3);
                    float a = juce::jmin (1.0f, (1 - std::exp (-m * 1.8f)) * 1.15f);
                    a = a * a * (3 - 2 * a) * br;
                    to = (q * (0.62f / m) + tinted (0.45f * m + 0.25f * (nx - ny)) * 0.38f) * (a * (0.62f + 0.42f * lit1)) + shine;
                }
                else
                {
                    const float high = 1 - (float) j / (float) (gh - 1), pure = 1 - 0.8f * high, a = (1 - std::exp (-m * 1.1f)) * (1.2f - 0.6f * high) * br;
                    to = (q * (pure / m) + Ink { 0.74f, 0.77f, 0.84f } * (1 - pure)) * (a * 0.85f) + a * a * 0.1f;
                }
            }
        for (int y = 0; y < juce::jmin (page.h, (int) edge); ++y)
        {
            const float v = juce::jlimit (0.0f, (float) gh - 1.001f, ((float) y + 0.5f) / edge * (float) gh - 0.5f), fy = v - std::floor (v);
            for (int x = 0; x < page.w; ++x)
            {
                const float u = juce::jlimit (0.0f, (float) gw - 1.001f, ((float) x + 0.5f) * scaleX - 0.5f), fx = u - std::floor (u);
                const Ink* q = look.row ((int) v) + (int) u;
                auto& to = page.row (y)[x];
                to = to + q[0].towards (q[1], fx).towards (q[gw].towards (q[gw + 1], fx), fy);
            }
        }
    }

    void constellations()
    {
        const auto& e = ears;
        constexpr int n = 48;
        if (onset())
        {
            const int k = (nextSign + n - 1) % n;
            signs[(size_t) nextSign] = { e.now, e.note, 0.3f + 0.7f * e.onsets.strength, both(), e.now - signs[(size_t) k].at < 1.6 ? k : -1 };
            nextSign = (nextSign + 1) % n;
        }
        const Ink sky = tinted (0.6f) * 0.03f;
        page.shade (0, 0, W, H, sky, sky * 2.7f);
        page.add = true;
        const float t = (float) std::fmod (e.now, 1000.0), pace = 0.015f + 0.05f * e.speed;
        for (int k = 0; k < 120; ++k) page.disc (mess ((float) k + 300) * W, mess ((float) k + 700) * H, 0.9f * sc, { 0.7f, 0.75f, 0.9f }, juce::jmax (0.0f, 0.18f + 0.12f * std::sin (t * (0.7f + (float) (k % 5) * 0.3f) + (float) k)));
        const auto place = [&] (const Sign& q) { return juce::Point<float> (W * (0.88f - (float) (e.now - q.at) * pace), H * (0.88f - 0.76f * unit ((float) (q.note - 36) / 60)) + q.off * H * 0.025f); };
        for (int i = 0; i < n; ++i)
        {
            const auto& q = signs[(size_t) i];
            const float age = (float) (e.now - q.at);
            if (age > 200) continue;
            const auto here = place (q);
            if (here.x < -20) continue;
            const Ink c = tinted ((float) (q.note % 12) / 24);
            if (q.from >= 0)
                if (const auto& o = signs[(size_t) q.from]; o.at < q.at && q.at - o.at < 1.6) { const auto there = place (o); page.line (there.x, there.y, here.x, here.y, c, 0.35f * juce::jmin (1.0f, age * 3), 1.2f * sc); }
            const float a = (0.8f + 0.2f * std::sin (t * 3 + (float) i * 1.7f)) * (1 + 5 * juce::jmax (0.0f, 0.3f - age));
            page.glow (here.x, here.y, (9 + 18 * q.strong) * sc * juce::jmin (2.0f, a), c, 0.4f * a);
            page.disc (here.x, here.y, (1.2f + 2 * q.strong) * sc, c + 0.5f, juce::jmin (1.0f, 0.7f * a));
        }
        page.glow (W * 0.88f, H * (0.88f - 0.76f * unit (e.height)), (6 + 9 * e.energy) * sc, tinted (0.1f), 0.3f + 0.6f * e.slowLoud);
    }

    void bloom()
    {
        const auto& e = ears;
        page.fill (tinted (0.6f) * 0.045f);
        const float size = juce::jmin (W, H) / 2;
        std::array<juce::Point<float>, 96> edge;
        for (int k = 15; k >= 0; --k)
        {
            const float v = e.soft[(size_t) k], n = (float) k, petals = (float) (5 + k % 4), far = size * (0.2f + 0.05f * n) * (0.8f + 0.4f * v), way = e.turn * (k % 2 ? 0.35f : -0.35f) * (1 + n * 0.05f) + n * 0.4f;
            for (size_t i = 0; i < edge.size(); ++i)
            {
                const float a = (float) i * circle / (float) edge.size(), p = std::abs (std::cos (petals * (a + way) / 2)), r = far * (0.55f + 0.45f * p * std::sqrt (p));
                edge[i] = { cx + std::cos (a) * r, cy + std::sin (a) * r };
            }
            const Ink c = tinted (n / 16 * 0.8f);
            page.shape (edge.data(), (int) edge.size(), c * ((0.12f + 0.75f * v) * (0.55f + 0.45f * e.slowBright)), 1);
            page.add = true;
            for (size_t i = 0; i < edge.size(); ++i) { const auto a = edge[i], b = edge[(i + 1) % edge.size()]; page.line (a.x, a.y, b.x, b.y, c * 0.6f + 0.3f * v, 0.3f + 0.4f * v, 1.2f * sc); }
            page.add = false;
        }
        page.add = true;
        page.glow (cx, cy, size * (0.1f + 0.05f * e.slowBass), tinted (0.1f), 0.5f + 0.5f * e.energy);
    }

    void rain()
    {
        const auto& e = ears;
        const int cw = juce::jmax (5, juce::roundToInt (13 * sc)), ch = juce::jmax (7, juce::roundToInt (17 * sc)), across = juce::jmin (240, page.w / cw + 1), down = juce::jmin (160, page.h / ch + 2);
        static const juce::String signsUsed ("0123456789ABCDEFHKMNRTXZ:=+*<>|$#@%&?!/^");
        const int many = signsUsed.length();
        if (letters.getHeight() != ch || letters.getWidth() != cw * many)
        {
            letters = juce::Image (juce::Image::ARGB, cw * many, ch, true, juce::SoftwareImageType());
            juce::Graphics g (letters);
            g.setColour (juce::Colours::white);
            g.setFont (Skin::font ((float) ch * 0.95f, Skin::bold));
            for (int i = 0; i < many; ++i) g.drawText (signsUsed.substring (i, i + 1), i * cw, 0, cw, ch, juce::Justification::centred, false);
        }
        if (faces.empty()) { faces.resize (240 * 160); for (auto& f : faces) f = random.nextInt (many); }
        for (int i = (int) (rnd (1) + e.dt * 60 * (0.3f + e.energy)); --i >= 0;) faces[(size_t) random.nextInt ((int) faces.size())] = random.nextInt (many);
        const auto launch = [&] (Drop& d, float v) { d.on = true; d.y = -rnd (4); d.tall = 6 + (int) (rnd (6) + 22 * v); };
        const auto some = [&] (int count, float v, bool over) { for (int i = 0; i < count; ++i) if (auto& d = drops[(size_t) random.nextInt (across)]; ! d.on || (over && d.y > (float) down * 0.6f)) launch (d, v); };
        if (kick()) some (4 + (int) (8 * e.kicks.strength), 0.6f + 0.4f * e.kicks.strength, true);
        if (snap()) some (2 + (int) (4 * e.snaps.strength), 0.4f, false);
        if (onset() && e.calm) some (2 + (int) (6 * e.onsets.strength), 0.3f + 0.5f * e.onsets.strength, false);
        page.fill ({});
        page.add = true;
        const juce::Image::BitmapData mask (letters, juce::Image::BitmapData::readOnly);
        for (int c = 0; c < across; ++c)
        {
            auto& d = drops[(size_t) c];
            const float half = (float) (across - 1) / 2, m = std::abs ((float) c - half) / juce::jmax (1.0f, half), k = 1 - std::exp (-e.dt / 0.25f);
            d.first += (e.fine (m) - d.first) * k;
            d.loud += (d.first - d.loud) * k;
            const float v = d.loud;
            if (! d.on && rnd (1) < e.dt * (0.05f + 1.2f * v * v) * (0.4f + e.speed)) launch (d, v);
            if (! d.on) continue;
            d.y += e.dt * (4 + 26 * v + 10 * e.slowKick) * (0.4f + 1.2f * e.speed);
            if (d.y - (float) d.tall > (float) down) { d.on = false; continue; }
            const int top = (int) std::floor (d.y);
            const float full = 0.35f + 0.65f * juce::jmin (1.0f, v * 1.3f + 0.2f * e.energy);
            const Ink c1 = tinted (m * 0.35f);
            for (int q = 0; q < d.tall; ++q)
            {
                const int row = top - q;
                if (row < 0 || row >= down) continue;
                const float a = analyser::square (1 - (float) q / (float) d.tall) * full;
                const Ink ink = q == 0 ? tinted (0.05f) * 0.3f + 0.8f : c1 * (0.6f + 0.6f * a);
                const float strong = q == 0 ? juce::jmin (1.0f, 0.6f + full) : a;
                const int from = faces[(size_t) (c * 160 + row)] * cw;
                for (int y = 0; y < ch; ++y)
                    for (int x = 0; x < cw; ++x)
                        if (const auto cover = mask.getPixelPointer (from + x, y)[juce::PixelARGB::indexA]; cover > 0) page.spot (c * cw + x, row * ch + y, ink, strong * (float) cover / 255);
            }
            page.glow (((float) c + 0.5f) * (float) cw, ((float) top + 0.5f) * (float) ch, (float) ch * 1.3f, c1, 0.3f * full);
        }
    }

    void galaxy()
    {
        const auto& e = ears;
        if (suns.empty())
        {
            suns.resize (3200);
            for (size_t n = 0; n < suns.size(); ++n)
            {
                auto& q = suns[n];
                q.r = 0.04f + 0.96f * std::pow (rnd (1), 1.6f);
                q.a = n % 5 == 0 ? rnd (circle) : (float) (n % 2) * pi + 2.6f * std::log (q.r) + both() * (0.25f + 0.5f * (1 - q.r));
                q.size = 0.4f + rnd (0.6f);
                q.y = both() * (0.015f + 0.09f * juce::jmax (0.0f, 0.35f - q.r));
            }
            clouds.resize (150);
            for (size_t n = 0; n < clouds.size(); ++n)
            {
                auto& q = clouds[n];
                q.r = 0.12f + 0.85f * rnd (1);
                q.a = (float) (n % 2) * pi + 2.6f * std::log (q.r) + both() * 0.35f;
                q.r *= 0.92f + rnd (0.16f);
                q.size = 0.05f + rnd (0.08f);
            }
        }
        orbit += e.dt * (0.04f + 0.12f * e.speed) * (0.6f + 0.8f * e.slowLoud);
        camera += e.dt * 0.08f * (0.4f + e.speed);
        const float k = 1 - std::exp (-e.dt / 1.5f);
        zoomHalf += (0.85f + 0.45f * e.slowLoud - zoomHalf) * k;
        zoom += (zoomHalf - zoom) * k;
        const float lean = 0.3f + 0.95f * (0.5f - 0.5f * std::cos (camera)), roll = 0.35f + 0.3f * std::sin (camera * 0.37f), ci = std::cos (lean), si = std::sin (lean), ca = std::cos (roll), sa = std::sin (roll), size = juce::jmin (W, H * 1.6f) * 0.46f * juce::jmax (0.5f, zoom);
        const auto place = [&] (float r, float a, float y) { const float t = a + orbit * (1 + 0.15f / (0.2f + r)), x = std::cos (t) * r, z = std::sin (t) * r * ci + y * si; return juce::Point<float> (cx + (x * ca - z * sa) * size, cy + (x * sa + z * ca) * size); };
        page.fill ({});
        page.add = true;
        for (int i = 0; i < 220; ++i) page.disc (mess ((float) i + 2500) * W, mess ((float) i + 3100) * H, 0.8f * sc, { 0.75f, 0.8f, 1 }, 0.1f + 0.2f * mess ((float) i + 2000));
        for (int i = 0; i < 2; ++i) { const float x = W * (i ? 0.12f : 0.86f), y = H * (i ? 0.8f : 0.16f); page.glow (x, y, 14 * sc, tinted (0.4f + (float) i * 0.3f), 0.35f); page.disc (x, y, 1.5f * sc, { 1, 1, 1 }, 0.4f); }
        bool big = false;
        if (kick()) { shock = e.now; big = e.kicks.strength > 0.85f; }
        if (onset())
        {
            const float r = 0.25f + rnd (0.7f);
            knots[(size_t) nextKnot] = { r, (float) random.nextInt (2) * pi + 2.6f * std::log (r) + both() * 0.12f, e.now, 0.4f + 0.6f * e.onsets.strength };
            nextKnot = (nextKnot + 1) % (int) knots.size();
            big = big || (e.calm && e.onsets.strength > 0.9f);
        }
        if (big && e.now - burstAt > 6) { burstAt = e.now; burstSun = (size_t) random.nextInt ((int) suns.size()); }
        page.glow (cx, cy, size * 0.42f * (1 + 0.3f * e.slowBass + 0.25f * e.slowKick), tinted (0.05f), 0.32f + 0.3f * e.slowBass + 0.4f * e.slowKick);
        static constexpr float hues[] { 0.88f, 0.55f, 0.7f };
        for (size_t n = 0; n < clouds.size(); ++n) { const auto& q = clouds[n]; const auto o = place (q.r, q.a, 0); page.glow (o.x, o.y, q.size * size * 1.6f, tinted (hues[n % 3]), (0.045f + 0.09f * e.soft[(size_t) juce::jmin (15, (int) (q.r * 16))]) * (0.6f + 0.4f * e.slowBright)); }
        page.add = false;
        for (size_t n = 2; n < clouds.size(); n += 3) { const auto& q = clouds[n]; const auto o = place (q.r * 0.94f, q.a - 0.12f, 0); page.glow (o.x, o.y, q.size * size, {}, 0.28f); }
        page.add = true;
        const float since = (float) (e.now - shock), wave = since < 1.6f ? 1.5f * (1 - since / 1.6f) : 0;
        for (const auto& q : suns)
        {
            const auto o = place (q.r, q.a, q.y);
            float b = q.size * (0.35f + 1.1f * e.soft[(size_t) juce::jmin (15, (int) (q.r * 16))]) * (0.55f + 0.5f * e.slowBright);
            if (wave > 0) b *= 1 + wave * std::exp (-analyser::square ((q.r - since * 0.8f) * 9));
            page.disc (o.x, o.y, (q.size > 0.93f ? 1.5f : 0.85f) * sc, tinted (q.r * 0.7f) * b + 0.3f * b * b, 1);
        }
        for (const auto& q : knots)
        {
            const float age = (float) (e.now - q.at);
            if (age > 5) continue;
            const auto o = place (q.r, q.a, 0);
            const float a = q.strong * juce::jmin (1.0f, age * 6) * std::exp (-age * 0.7f);
            page.glow (o.x, o.y, (9 + 14 * a) * sc, tinted (0.55f), 0.8f * a);
            page.disc (o.x, o.y, (1 + 1.5f * a) * sc, { 0.85f, 0.92f, 1 }, 0.9f * a);
        }
        if (const float age = (float) (e.now - burstAt); age < 3)
        {
            const auto& q = suns[burstSun];
            const auto o = place (q.r, q.a, q.y);
            const float a = std::exp (-age * 1.4f);
            page.disc (o.x, o.y, (2 + 5 * a) * sc, { 1, 1, 1 }, a);
            page.glow (o.x, o.y, (22 + 55 * a) * sc, tinted (0.9f), 0.8f * a);
            page.ring (o.x, o.y, size * 0.12f * (1 - std::exp (-age * 1.5f)), { 1, 0.9f, 0.8f }, 0.6f * a, 1.3f * sc);
        }
        page.glow (cx, cy, size * (0.05f + 0.03f * e.slowBass + 0.04f * e.slowKick), tinted (0.02f) + 0.4f, 0.8f + 0.3f * e.slowBass);
    }

    void synthwave()
    {
        const auto& e = ears;
        const float ground = std::floor (H * 0.6f), t = (float) std::fmod (e.now, 1000.0);
        const Ink high = tinted (0.62f) * 0.13f, low = tinted (0.92f) * (0.35f + 0.3f * e.slowBright);
        page.shade (0, 0, W, ground, high, low);
        page.add = true;
        for (int k = 0; k < 70; ++k) page.disc (mess ((float) k + 900) * W, mess ((float) k + 1300) * ground * 0.7f, 0.9f * sc, { 1, 1, 1 }, 0.25f + 0.2f * std::sin (t * (0.8f + (float) (k % 4) * 0.3f) + (float) k));
        const float r = H * 0.22f * (1 + 0.06f * e.slowBass + 0.05f * e.slowKick), y0 = std::floor (ground - r * 0.92f);
        const Ink one = tinted (0.12f), two = tinted (0.02f);
        page.glow (cx, y0, r * 1.9f, two, 0.4f + 0.2f * e.slowBass);
        page.add = false;
        const auto wide = [&] (float y) { return std::sqrt (juce::jmax (0.0f, r * r - (y - y0) * (y - y0))); };
        for (float y = std::floor (y0 - r); y < juce::jmin (ground, y0 + r); y += 1)
        {
            const float q = (y + 0.5f - y0 + r) / (2 * r), half = wide (y + 0.5f);
            page.line (cx - half, y + 0.5f, cx + half, y + 0.5f, one * ((1 - q) * 0.7f) + Ink { two.r * q, two.g * q * 0.8f, two.b * q } + Ink { 0.5f, 0.45f, 0.25f } * (1 - q), 1, 1);
        }
        for (int k = 0; k < 8; ++k)
        {
            const float st = ((float) k + analyser::part (e.road * 0.12f)) / 8, y = y0 - r * 0.1f + st * r * 1.1f, gapTall = juce::jmax (1.0f, r * (0.015f + 0.11f * st));
            if (y >= ground || y >= y0 + r) continue;
            const float half = wide (y + gapTall / 2) + 2;
            page.rect (cx - half, y, half * 2, juce::jmin (gapTall, ground - y), high.towards (low, (y + gapTall / 2) / ground) + two * 0.2f);
        }
        constexpr int n = 64;
        const float each = W / (n - 1);
        std::array<juce::Point<float>, n + 2> peaks;
        for (int k = 0; k < n; ++k)
        {
            auto& v = hills[(size_t) k];
            v += (e.fine (std::abs ((float) k - 31.5f) / 31.5f) - v) * (1 - std::exp (-e.dt / 0.2f));
            const float x = (float) k * each;
            peaks[(size_t) k] = { x, ground - H * (0.02f + 0.03f * mess ((float) k + 40) + 0.13f * v) * (0.25f + 0.75f * juce::jmin (1.0f, std::abs (x - cx) / (W * 0.3f))) };
        }
        peaks[n] = { W, ground };
        peaks[n + 1] = { 0, ground };
        const Ink rock = tinted (0.75f);
        page.shape (peaks.data(), n + 2, rock * 0.13f, 1);
        page.add = true;
        for (size_t k = 1; k < n; ++k) page.line (peaks[k - 1].x, peaks[k - 1].y, peaks[k].x, peaks[k].y, rock, 0.8f, 1.3f * sc);
        page.add = false;
        page.rect (0, ground, W, H - ground, { 0.02f, 0, 0.04f });
        race = analyser::part (race + e.dt * (0.6f + 3 * e.slowLoud + 3 * e.slowKick) * (0.4f + 1.2f * e.speed));
        const Ink neon = tinted (0.85f);
        page.add = true;
        for (int k = 1; k < 25; ++k)
        {
            const float z = (float) k - race, y = ground + (H - ground) / juce::jmax (0.01f, z);
            if (z > 0.2f && y < H) page.line (0, y, W, y, neon, juce::jmin (1.0f, juce::jmin (1.0f, 1.6f / z) * (0.5f + 0.5f * e.slowBright) + 0.3f * e.slowKick), juce::jmin (2.5f, 0.8f + 1.4f / z) * sc);
        }
        for (int k = -16; k <= 16; ++k) page.line (cx + (float) k * W / 350, ground, cx + (float) k * W / 7, H, neon, 0.55f + 0.3f * e.slowKick, 1.2f * sc);
        page.glow (cx, ground, W * 0.5f, two, 0.06f + 0.05f * e.slowBass);
        page.rect (0, ground - 1, W, 2 * sc, tinted (0.92f), 0.25f + 0.2f * e.slowBass);
    }

    struct Walker { float x, y, way; int band; };
    struct Thread { float x, y, life; int band; };
    struct Star { float x, y, z; int band; };
    struct Sign { double at = -1000; int note = 60; float strong = 0, off = 0; int from = -1; };
    struct Drop { bool on = false; float y = 0, first = 0, loud = 0; int tall = 10; };
    struct Sun { float r = 0, a = 0, y = 0, size = 0; };
    struct Knot { float r = 0, a = 0; double at = -1000; float strong = 0; };
    struct Arc { float way = 0, to = 0, wait = 0; };

    Ears ears;
    Canvas page, old, small, look;
    std::array<Canvas, 2> smoke;
    std::array<Ink, 256> palette {};
    juce::Random random;
    juce::Image letters;
    int built = -1, scene = -1, chosen = -1, wander = 0, frames = 0;
    double named = 0, shown = 0;
    bool grid = false, flip = false;
    float W = 1, H = 1, sc = 1, cx = 0, cy = 0, frame = 1, lastX = 0, lastY = 0;
    int kicked = 0, snapped = 0, began = 0, sparked = 0, sparkedSnap = 0;
    std::vector<Spark> sparks = std::vector<Spark> (64), shots = std::vector<Spark> (900);
    std::array<std::array<float, 64>, 48> past {};
    std::array<float, 32> houses {}, roofs {};
    std::array<float, 64> hills {};
    std::array<float, Ears::notes> lit {};
    std::array<Sign, 48> signs;
    std::array<Knot, 24> knots;
    std::array<Drop, 240> drops;
    std::array<Arc, 16> arcs;
    std::vector<Walker> walkers;
    std::vector<Thread> threads;
    std::vector<Star> warpStars;
    std::vector<Sun> suns, clouds;
    std::vector<float> slime, trail;
    std::vector<int> faces;
    int front = 0, nextSign = 0, nextKnot = 0, sand = -1, toN = 3, toM = 1, fromN = 3, fromM = 1;
    size_t burstSun = 0;
    double burstAt = -1000, shock = -1000;
    float settled = 1, owed = 0, scattered = 0, rockets = 0, beam = 0.1f, zap = 0, ratio = 0.5f, swing = 0, reach = 0.5f, gap = 0, thick = 1, orbit = 0, camera = 0, zoom = 0.9f, zoomHalf = 0.9f, race = 0;
};

std::unique_ptr<Pane> sightPane (AnalyserProcessor& p) { return std::make_unique<SightPane> (p); }
}
