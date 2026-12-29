#include "Pane.h"
#include "Sight.h"

namespace openwork::analyser
{
void Sound::read (const AnalyserProcessor& p)
{
    rate = p.rate();
    const int now = p.afterWide.written();
    if (seen < 0) seen = now - Tap::size / 2;
    fresh = juce::jmin ((now - seen) & 0x3fffffff, Tap::size - 4096);
    seen = now;
    if (end + fresh > (int) data[0].size())
    {
        for (auto& d : data) std::copy (d.begin() + end - room, d.begin() + end, d.begin());
        end = room;
    }
    for (int i = 0; i < fresh; ++i)
    {
        const float m = p.after.at (now - fresh + i), s = p.afterWide.at (now - fresh + i);
        const float l = m + s, r = m - s;
        data[0][(size_t) (end + i)] = std::isfinite (l) ? l : 0;
        data[1][(size_t) (end + i)] = std::isfinite (r) ? r : 0;
    }
    end += fresh;
}

float Sound::peak (int samples) const
{
    float top = 0;
    for (int c = 0; c < 2; ++c)
        for (const float *x = last (c, samples), *to = x + samples; x < to; ++x) top = juce::jmax (top, std::abs (*x));
    return top;
}

float mix (int side, float l, float r) { return side == 1 ? l : side == 2 ? r : side == 4 ? (l - r) / 2 : (l + r) / 2; }

void Reader::set (int points, double low, double high, double rate, int size, double slope)
{
    const std::array<double, 6> now { (double) points, low, high, rate, (double) size, slope };
    if (now == last) return;
    last = now;
    all.resize ((size_t) points);
    const double step = std::pow (high / low, 0.5 / (points - 1));
    for (int i = 0; i < points; ++i)
    {
        const double hz = low * std::pow (high / low, i / (points - 1.0)), at = juce::jmin (hz * size / rate, size / 2.0 - 3), a = at / step, b = at * step;
        auto& q = all[(size_t) i];
        q.lift = (float) (slope * std::log2 (hz / 1000));
        if (hz > 0.5 * rate) q.lift = -1000;
        if (b - a > 1.5) q = { (int) std::ceil (a), juce::jlimit ((int) std::ceil (a), size / 2 - 1, (int) std::floor (b)), -1, q.lift };
        else q = { (int) at, (int) at, (float) (at - std::floor (at)), q.lift };
    }
}

void Reader::read (const std::vector<double>& power, std::vector<float>& level) const
{
    level.resize (all.size());
    for (size_t i = 0; i < all.size(); ++i)
    {
        const auto& q = all[i];
        double v = 0;
        if (q.part < 0) for (int k = q.from; k <= q.to; ++k) v = juce::jmax (v, power[(size_t) k]);
        else
        {
            const auto db = [&] (int k) { return std::log10 (power[(size_t) juce::jmax (0, k)] + 1e-20); };
            const double a = db (q.from - 1), b = db (q.from), c = db (q.from + 1), d = db (q.from + 2), t = q.part;
            level[i] = (float) (10 * juce::jmin (0.6 + juce::jmax (b, c), b + 0.5 * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a))))) + q.lift;
            continue;
        }
        level[i] = (float) (10 * std::log10 (v + 1e-20)) + q.lift;
    }
}

void Glow::size (int nw, int nh)
{
    nw = juce::jlimit (8, 1600, nw);
    nh = juce::jlimit (8, 1600, nh);
    if (nw == w && nh == h) return;
    std::vector<float> next ((size_t) (nw * nh), 0.0f);
    if (w > 0)
        for (int y = 0; y < nh; ++y)
            for (int x = 0; x < nw; ++x) next[(size_t) (y * nw + x)] = light[(size_t) (y * h / nh * w + x * w / nw)];
    light = std::move (next);
    w = nw;
    h = nh;
    image = juce::Image (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
}

void Glow::fade (float keep) { for (auto& v : light) v = v * keep - 0.0004f > 0 ? v * keep - 0.0004f : 0; }

void Glow::spark (float x, float y, float amount)
{
    const int i = (int) x, k = (int) y;
    if (x < 0 || y < 0 || i >= w - 1 || k >= h - 1) return;
    const float a = x - (float) i, b = y - (float) k;
    float* q = light.data() + k * w + i;
    q[0] += amount * (1 - a) * (1 - b);
    q[1] += amount * a * (1 - b);
    q[w] += amount * (1 - a) * b;
    q[w + 1] += amount * a * b;
}

void Glow::line (float x0, float y0, float x1, float y1, float amount)
{
    const float far = juce::jmax (std::abs (x1 - x0), std::abs (y1 - y0));
    const int steps = juce::jlimit (1, 4000, (int) std::ceil (far));
    const float each = amount / (1 + 0.25f * (float) steps);
    for (int i = 0; i < steps; ++i) { const float t = (float) i / (float) steps; spark (x0 + t * (x1 - x0), y0 + t * (y1 - y0), each); }
}

void Glow::dot (float x, float y, float amount, float radius)
{
    const int x0 = juce::jmax (0, (int) (x - radius)), x1 = juce::jmin (w - 1, (int) (x + radius) + 1), y0 = juce::jmax (0, (int) (y - radius)), y1 = juce::jmin (h - 1, (int) (y + radius) + 1);
    for (int k = y0; k <= y1; ++k)
        for (int i = x0; i <= x1; ++i)
        {
            const float dx = (float) i - x, dy = (float) k - y, q = 1 - (dx * dx + dy * dy) / (radius * radius);
            if (q > 0) { auto& v = light[(size_t) (k * w + i)]; v = juce::jmax (v, amount * juce::jmin (1.0f, 2 * q)); }
        }
}

void Glow::draw (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour colour)
{
    if (w == 0) return;
    static constexpr int steps = 1024;
    std::array<juce::PixelARGB, steps + 1> table;
    for (int i = 0; i <= steps; ++i)
    {
        const float v = (float) i / steps * 4, a = 1 - std::exp (-1.6f * v), white = juce::jlimit (0.0f, 0.75f, (v - 0.8f) / 2.4f);
        table[(size_t) i] = colour.interpolatedWith (juce::Colours::white, white).withAlpha (a).getPixelARGB();
    }
    {
        const juce::Image::BitmapData to (image, juce::Image::BitmapData::writeOnly);
        const float* v = light.data();
        for (int y = 0; y < h; ++y)
        {
            auto* row = reinterpret_cast<juce::PixelARGB*> (to.getLinePointer (y));
            for (int x = 0; x < w; ++x, ++v) row[x] = table[(size_t) juce::jmin (steps, (int) (*v * steps / 4))];
        }
    }
    g.setOpacity (1);
    g.drawImage (image, area);
}

namespace pen
{
void text (juce::Graphics& g, const juce::String& s, float x, float y, float size, juce::Colour c, juce::Justification how, Skin::Weight weight)
{
    g.setColour (c);
    g.setFont (Skin::font (size, weight));
    const float wide = 400, tall = size * 1.5f;
    const float from = how.testFlags (juce::Justification::right) ? x - wide : how.testFlags (juce::Justification::horizontallyCentred) ? x - wide / 2 : x;
    g.drawText (s, juce::Rectangle<float> (from, y - tall / 2, wide, tall), how.testFlags (juce::Justification::right) ? juce::Justification::centredRight : how.testFlags (juce::Justification::horizontallyCentred) ? juce::Justification::centred : juce::Justification::centredLeft, false);
}

juce::String number (double v, int places)
{
    if (! std::isfinite (v) || v <= -99) return juce::String::charToString (0x2013);
    if (std::abs (v) < 0.5 * std::pow (10, -places)) v = 0;
    return (places > 0 ? juce::String (v, places) : juce::String (juce::roundToInt (v))).replace ("-", juce::String::charToString (0x2212));
}

juce::String hertz (double hz) { return hz < 1000 ? juce::String (juce::roundToInt (hz)) + " Hz" : juce::String (hz / 1000, hz < 10000 ? 2 : 1) + " kHz"; }

juce::String note (double hz, double a4)
{
    if (hz <= 0) return {};
    const double n = 69 + 12 * std::log2 (hz / a4);
    const int near = juce::roundToInt (n), cents = juce::roundToInt ((n - near) * 100);
    return juce::MidiMessage::getMidiNoteName (near, true, true, 4) + (cents == 0 ? juce::String() : (cents > 0 ? " +" : " ") + number (cents, 0));
}

float across (double hz, float w, double low, double high) { return (float) (std::log (hz / low) / std::log (high / low)) * w; }
double hertzAt (float x, float w, double low, double high) { return low * std::pow (high / low, (double) (x / juce::jmax (1.0f, w))); }

juce::PixelARGB heat (int palette, float v)
{
    static constexpr float stops[5][6][3] {
        { { 6, 7, 13 }, { 45, 30, 110 }, { 165, 60, 200 }, { 242, 88, 127 }, { 244, 177, 63 }, { 255, 246, 220 } },
        { { 5, 4, 6 }, { 70, 8, 20 }, { 170, 25, 20 }, { 240, 95, 25 }, { 253, 190, 60 }, { 255, 250, 210 } },
        { { 4, 6, 14 }, { 12, 35, 90 }, { 20, 90, 175 }, { 50, 165, 220 }, { 140, 220, 240 }, { 245, 253, 255 } },
        { { 4, 8, 6 }, { 10, 50, 35 }, { 15, 110, 70 }, { 53, 190, 115 }, { 160, 230, 130 }, { 248, 255, 220 } },
        { { 6, 6, 8 }, { 42, 43, 48 }, { 88, 90, 98 }, { 140, 142, 150 }, { 198, 200, 206 }, { 255, 255, 255 } } };
    const float at = juce::jlimit (0.0f, 4.999f, v * 5), t = at - std::floor (at);
    const auto *a = stops[juce::jlimit (0, 4, palette)][(int) at], *b = a + 3;
    const auto mixed = [&] (int i) { return (juce::uint8) juce::roundToInt (a[i] + (b[i] - a[i]) * t); };
    return juce::PixelARGB (255, mixed (0), mixed (1), mixed (2));
}

juce::Colour rainbow (double hz)
{
    static constexpr float stops[][4] { { 20, 235, 15, 35 }, { 72, 254, 20, 22 }, { 100, 254, 125, 15 }, { 190, 253, 181, 13 }, { 280, 240, 212, 10 }, { 460, 175, 205, 10 }, { 750, 72, 225, 8 }, { 1100, 20, 252, 25 }, { 1900, 0, 253, 180 }, { 3400, 5, 250, 252 }, { 6000, 15, 205, 252 }, { 11000, 35, 110, 250 }, { 22000, 60, 60, 240 } };
    size_t i = 0;
    while (i + 2 < std::size (stops) && hz > stops[i + 1][0]) ++i;
    const float t = juce::jlimit (0.0f, 1.0f, (float) (std::log (hz / stops[i][0]) / std::log (stops[i + 1][0] / stops[i][0])));
    const auto mixed = [&] (size_t k) { return (juce::uint8) juce::roundToInt (stops[i][k] + (stops[i + 1][k] - stops[i][k]) * t); };
    return { mixed (1), mixed (2), mixed (3) };
}

juce::PixelARGB rainbow (double hz, float v)
{
    const auto own = rainbow (hz);
    const float q = juce::jlimit (0.0f, 1.0f, v), lit = std::pow (q, 1.4f), white = 0.45f * juce::jmax (0.0f, q - 0.8f) / 0.2f;
    const auto mixed = [&] (float c, float dark) { return (juce::uint8) juce::roundToInt (dark + ((c + (255 - c) * white) - dark) * lit); };
    return juce::PixelARGB (255, mixed (own.getRed(), 6), mixed (own.getGreen(), 7), mixed (own.getBlue(), 13));
}

void grid (juce::Graphics& g, float w, float h, double low, double high)
{
    float last = -100;
    for (double base : { 10.0, 100.0, 1000.0, 10000.0 })
        for (int m = 1; m < 10; ++m)
        {
            const double hz = base * m;
            if (hz <= low * 1.02 || hz >= high * 0.98) continue;
            const float x = across (hz, w, low, high);
            g.setColour (line.withMultipliedAlpha (m == 1 ? 1.4f : m == 2 || m == 5 ? 1.0f : 0.45f));
            g.fillRect (x, 0.0f, 1.0f, h);
            if ((m == 1 || m == 2 || m == 5 || w > 900) && x - last > 30 && x < w - 12) { text (g, hz < 1000 ? juce::String (juce::roundToInt (hz)) : juce::String (juce::roundToInt (hz / 1000)) + "k", x, h + 9, 10, soft, juce::Justification::horizontallyCentred); last = x; }
        }
}
}

std::unique_ptr<Pane> makePane (int kind, AnalyserProcessor& p)
{
    if (kind <= bits) return levelPane (kind, p);
    if (kind <= tuner) return tonePane (kind, p);
    if (kind <= scope) return stereoPane (kind, p);
    return sightPane (p);
}
}
