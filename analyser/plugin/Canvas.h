#pragma once
#include <algorithm>
#include <cmath>
#include <juce_graphics/juce_graphics.h>
#include <vector>

namespace openwork::analyser
{
struct Ink
{
    float r = 0, g = 0, b = 0;
    Ink operator* (float k) const { return { r * k, g * k, b * k }; }
    Ink operator+ (float k) const { return { r + k, g + k, b + k }; }
    Ink operator+ (Ink o) const { return { r + o.r, g + o.g, b + o.b }; }
    Ink towards (Ink o, float t) const { return { r + (o.r - r) * t, g + (o.g - g) * t, b + (o.b - b) * t }; }
};

// A picture in floating point, painted over or with light added

class Canvas
{
public:
    int w = 0, h = 0;
    bool add = false;
    std::vector<Ink> pixels;

    bool size (int nw, int nh)
    {
        nw = juce::jlimit (8, 1920, nw);
        nh = juce::jlimit (8, 1200, nh);
        if (nw == w && nh == h) return false;
        w = nw;
        h = nh;
        pixels.assign ((size_t) (w * h), {});
        return true;
    }

    Ink* row (int y) { return pixels.data() + y * w; }
    void fill (Ink c) { std::fill (pixels.begin(), pixels.end(), c); }

    void touch (Ink& p, Ink c, float a) const
    {
        if (add) { p.r += c.r * a; p.g += c.g * a; p.b += c.b * a; }
        else p = p.towards (c, juce::jmin (1.0f, a));
    }

    void spot (int x, int y, Ink c, float a) { if (x >= 0 && y >= 0 && x < w && y < h) touch (row (y)[x], c, a); }

    void rect (float x, float y, float wide, float tall, Ink c, float a = 1) { shade (x, y, wide, tall, c, c, a, a); }

    void shade (float x, float y, float wide, float tall, Ink top, Ink bottom, float from = 1, float to = 1)
    {
        const int x0 = juce::jmax (0, juce::roundToInt (x)), x1 = juce::jmin (w, juce::roundToInt (x + juce::jmax (1.0f, wide))), y0 = juce::jmax (0, juce::roundToInt (y)), y1 = juce::jmin (h, juce::roundToInt (y + juce::jmax (1.0f, tall)));
        for (int k = y0; k < y1; ++k)
        {
            const float t = juce::jlimit (0.0f, 1.0f, ((float) k - y) / juce::jmax (1.0f, tall));
            const Ink c = top.towards (bottom, t);
            const float a = from + (to - from) * t;
            for (Ink *p = row (k) + x0, *end = row (k) + x1; p < end; ++p) touch (*p, c, a);
        }
    }

    void line (float x0, float y0, float x1, float y1, Ink c, float a, float thick = 1)
    {
        const bool steep = std::abs (y1 - y0) > std::abs (x1 - x0);
        if (steep) { std::swap (x0, y0); std::swap (x1, y1); }
        if (x0 > x1) { std::swap (x0, x1); std::swap (y0, y1); }
        const int across = steep ? h : w, tall = steep ? w : h;
        const float far = x1 - x0, slope = far > 0.001f ? (y1 - y0) / far : 0, half = juce::jmax (1.0f, thick) * std::sqrt (1 + slope * slope) / 2, part = juce::jmin (1.0f, thick);
        const int from = juce::jmax (0, (int) std::floor (x0)), to = juce::jmin (across - 1, (int) std::floor (x1));
        for (int i = from; i <= to; ++i)
        {
            const float end = juce::jmin ((float) i + 1, x1) - juce::jmax ((float) i, x0), y = y0 + slope * (juce::jlimit (x0, x1, (float) i + 0.5f) - x0), k = a * part * juce::jlimit (0.0f, 1.0f, far < 0.5f ? 0.6f : end);
            for (int j = juce::jmax (0, (int) (y - half - 0.5f)), last = juce::jmin (tall - 1, (int) (y + half + 0.5f)); j <= last; ++j)
            {
                const float cover = juce::jmin (1.0f, half + 0.5f - std::abs ((float) j + 0.5f - y));
                if (cover > 0) touch (steep ? row (i)[j] : row (j)[i], c, k * cover);
            }
        }
    }

    void disc (float x, float y, float r, Ink c, float a)
    {
        const float part = r < 0.7f ? r * r * 2 : 1, q = juce::jmax (0.7f, r);
        for (int j = juce::jmax (0, (int) (y - q)), last = juce::jmin (h - 1, (int) (y + q + 1)); j <= last; ++j)
        {
            const float dy = (float) j + 0.5f - y, half = std::sqrt (juce::jmax (0.0f, (q + 0.5f) * (q + 0.5f) - dy * dy));
            Ink* p = row (j);
            for (int i = juce::jmax (0, (int) (x - half)), end = juce::jmin (w - 1, (int) (x + half + 1)); i <= end; ++i)
            {
                const float dx = (float) i + 0.5f - x, d2 = dx * dx + dy * dy, cover = d2 < (q - 0.5f) * (q - 0.5f) ? 1 : q + 0.5f - std::sqrt (d2);
                if (cover > 0) touch (p[i], c, a * part * juce::jmin (1.0f, cover));
            }
        }
    }

    void glow (float x, float y, float r, Ink c, float a)
    {
        for (int j = juce::jmax (0, (int) (y - r)), last = juce::jmin (h - 1, (int) (y + r + 1)); j <= last; ++j)
            for (int i = juce::jmax (0, (int) (x - r)), end = juce::jmin (w - 1, (int) (x + r + 1)); i <= end; ++i)
            {
                const float dx = (float) i + 0.5f - x, dy = (float) j + 0.5f - y, q = 1 - (dx * dx + dy * dy) / (r * r);
                if (q > 0) touch (row (j)[i], c, a * q * q);
            }
    }

    void ring (float x, float y, float r, Ink c, float a, float thick, float from = 0, float to = 6.2832f)
    {
        const int n = juce::jlimit (12, 400, (int) (r * (to - from) / 3));
        for (int i = 0; i < n; ++i)
        {
            const float s = from + (to - from) * (float) i / (float) n, t = from + (to - from) * (float) (i + 1) / (float) n;
            line (x + std::cos (s) * r, y + std::sin (s) * r, x + std::cos (t) * r, y + std::sin (t) * r, c, a, thick);
        }
    }

    void shape (const juce::Point<float>* p, int n, Ink c, float a)
    {
        float top = 1e9f, bottom = -1e9f;
        for (int i = 0; i < n; ++i) { top = juce::jmin (top, p[i].y); bottom = juce::jmax (bottom, p[i].y); }
        std::array<float, 64> cross;
        for (int j = juce::jmax (0, (int) top), last = juce::jmin (h - 1, (int) bottom); j <= last; ++j)
        {
            const float y = (float) j + 0.5f;
            size_t many = 0;
            for (int i = 0, k = n - 1; i < n; k = i++)
                if ((p[i].y > y) != (p[k].y > y) && many < cross.size()) cross[many++] = p[i].x + (y - p[i].y) * (p[k].x - p[i].x) / (p[k].y - p[i].y);
            std::sort (cross.begin(), cross.begin() + (long) many);
            for (size_t i = 0; i + 1 < many; i += 2)
                for (int x = juce::jmax (0, (int) cross[i]), end = juce::jmin (w - 1, (int) cross[i + 1]); x <= end; ++x)
                    touch (row (j)[x], c, a * juce::jlimit (0.0f, 1.0f, juce::jmin ((float) x + 1, cross[i + 1]) - juce::jmax ((float) x, cross[i])));
        }
    }

    // The picture before, a little larger, turned and darker

    void warp (const Canvas& from, float zoom, float turn, Ink keep)
    {
        if (zoom == 1 && turn == 0)
        {
            for (size_t i = 0; i < pixels.size(); ++i) { const auto& p = from.pixels[i]; pixels[i] = { p.r * keep.r, p.g * keep.g, p.b * keep.b }; }
            return;
        }
        const float ca = std::cos (turn) / zoom, sa = std::sin (turn) / zoom, cx = (float) w / 2 - 0.5f, cy = (float) h / 2 - 0.5f;
        for (int y = 0; y < h; ++y)
        {
            float u = cx - cx * ca + ((float) y - cy) * sa, v = cy + cx * sa + ((float) y - cy) * ca;
            for (Ink *p = row (y), *end = p + w; p < end; ++p, u += ca, v -= sa)
            {
                const int i = (int) u, k = (int) v;
                if (u < 0 || v < 0 || i >= w - 1 || k >= h - 1) { *p = {}; continue; }
                const float a = u - (float) i, b = v - (float) k;
                const Ink* q = from.pixels.data() + k * w + i;
                const Ink c = q[0].towards (q[1], a).towards (q[w].towards (q[w + 1], a), b);
                *p = { c.r * keep.r, c.g * keep.g, c.b * keep.b };
            }
        }
    }

    void show (juce::Graphics& g, juce::Rectangle<float> area, bool through = false)
    {
        if (w == 0) return;
        const auto kind = through ? juce::Image::ARGB : juce::Image::RGB;
        if (image.getWidth() != w || image.getHeight() != h || image.getFormat() != kind) image = juce::Image (kind, w, h, false, juce::SoftwareImageType());
        {
            const juce::Image::BitmapData to (image, juce::Image::BitmapData::writeOnly);
            const Ink* p = pixels.data();
            const auto byte = [] (float v) { return (juce::uint8) (juce::jlimit (0.0f, 1.0f, v) * 255 + 0.5f); };
            for (int y = 0; y < h; ++y)
            {
                if (through)
                {
                    auto* q = reinterpret_cast<juce::PixelARGB*> (to.getLinePointer (y));
                    for (int x = 0; x < w; ++x, ++p) q[x].setARGB (byte (juce::jmax (p->r, p->g, p->b)), byte (p->r), byte (p->g), byte (p->b));
                    continue;
                }
                auto* q = reinterpret_cast<juce::PixelRGB*> (to.getLinePointer (y));
                for (int x = 0; x < w; ++x, ++p) q[x].setARGB (255, byte (p->r), byte (p->g), byte (p->b));
            }
        }
        g.setOpacity (1);
        g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
        g.drawImage (image, area);
    }

private:
    juce::Image image;
};
}
