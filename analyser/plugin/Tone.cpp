#include "Pane.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace openwork::analyser
{
using Just = juce::Justification;
using juce::Colour;
static constexpr double lowest = 20, topmost = 22000;

static double power (int side, Complex l, Complex r)
{
    switch (side)
    {
        case 1: return std::norm (l);
        case 2: return std::norm (r);
        case 3: return std::norm (l + r) / 4;
        case 4: return std::norm (l - r) / 4;
        default: return (std::norm (l) + std::norm (r)) / 2;
    }
}

class SpectrumPane : public Pane
{
public:
    using Pane::Pane;
    static constexpr int points = Kept::points;
    ~SpectrumPane() override { quit = true; pool.removeAllJobs (true, 10000); }
    void restart() override { mean.clear(); heard = 0; clear(); }
    void clear() { for (auto& c : curves) c.hold.assign (points, -200); }
    void advance (double passed, const Sound& s) override
    {
        const auto [first, second] = sides();
        const std::array<int, 4> key { first, second, get (specSize), get (specShape) };
        if (key != last) { last = key; clear(); }
        shot.set (get (specSize), get (specShape));
        shot.take (s.last (0, shot.size()), s.last (1, shot.size()));
        reader.set (points, lowest, topmost, s.rate, shot.size(), get (specSlope) / 10.0);
        static constexpr float falls[] { 22, 9, 3.5f, 1 };
        const float fall = 1 - (float) std::exp (-passed * falls[get (specFall)]), rise = 1 - (float) std::exp (-passed * juce::jmax (4.0f, falls[get (specFall)] * 4));
        powers.resize ((size_t) shot.size() / 2 + 1);
        for (size_t c = 0; c < 2; ++c)
        {
            auto& q = curves[c];
            const int side = c == 0 ? first : second;
            if (side < 0) continue;
            for (size_t k = 0; k + 1 < powers.size(); ++k) powers[k] = s.quiet > 0.2 ? 0 : power (side, shot.one[k], shot.two[k]);
            reader.read (powers, fresh);
            if (q.level.size() != points) q.level.assign (points, -200);
            if (q.hold.size() != points) q.hold.assign (points, -200);
            for (size_t i = 0; i < points; ++i)
            {
                const float to = juce::jmax (-160.0f, fresh[i]);
                q.level[i] = juce::jmax (-160.0f, q.level[i]) + (to > q.level[i] ? rise : fall) * (to - juce::jmax (-160.0f, q.level[i]));
                q.hold[i] = get (specHold) == 2 ? juce::jmax (q.hold[i], q.level[i]) : juce::jmax (q.level[i], q.hold[i] - 5 * (float) passed);
            }
        }
        kept = p.kept();
        note = juce::jmax (0.0, note - passed);
        heard = juce::jmin (heard + s.fresh, 1 << 20);
        if (const int n = Mean::size (s.rate); s.fresh > 0 && heard >= n + 4096 && s.peak (n) > 1e-4f)
        {
            const bool same = shot.size() == n && get (specShape) == 0;
            if (! same) { still.set (n, 0); still.take (s.last (0, n), s.last (1, n)); }
            mean.add (same ? shot : still);
            rate = s.rate;
        }
        average.clear();
        if (known())
        {
            gather (mean, rate, first, average);
            if (kept != nullptr) compare (kept->levels[(size_t) first]);
        }
        apart.resize (points, 0);
        const float slow = 1 - (float) std::exp (-passed * 3);
        if (second >= 0)
            for (size_t i = 0; i < points; ++i)
            {
                const float a = curves[0].level[i], b = curves[1].level[i];
                apart[i] += slow * ((juce::jmax (a, b) > -110 ? juce::jlimit (-24.0f, 24.0f, a - b) : 0) - apart[i]);
            }
    }

    void draw (juce::Graphics& g, float W, float H, float) override
    {
        if (wanted.exchange (false)) keep();
        const float tall = H - 18, range = (float) get (specRange), high = 3, low = high - range;
        const auto y = [&] (float v) { return (high - v) / range * tall; };
        const auto x = [&] (size_t i) { return (float) i / (points - 1) * W; };
        pen::grid (g, W, tall);
        const int step = range / tall * 14 > 12 ? 24 : range / tall * 14 > 6 ? 12 : 6;
        for (int v = 0; v > low; v -= step)
        {
            g.setColour (pen::line);
            g.fillRect (0.0f, y ((float) v), W, 1.0f);
            if (y ((float) v) > 8 && y ((float) v) < tall - 4) pen::text (g, pen::number (v, 0), W - 4, y ((float) v) - 6, 10, pen::soft, Just::right);
        }
        const auto [first, second] = sides();
        const auto path = [&] (const std::vector<float>& v)
        {
            juce::Path q;
            for (size_t i = 0; i < v.size(); ++i)
            {
                const float to = juce::jlimit (-10.0f, tall + 4, y (v[i]));
                i == 0 ? q.startNewSubPath (x (i), to) : q.lineTo (x (i), to);
            }
            return q;
        };
        {
            const juce::Graphics::ScopedSaveState keep (g);
            g.reduceClipRegion (0, 0, juce::roundToInt (W), (int) tall);
            if (curves[0].level.size() == points)
            {
                auto line = path (curves[0].level), fill = line;
                fill.lineTo (W, tall + 4);
                fill.lineTo (0, tall + 4);
                fill.closeSubPath();
                g.setGradientFill (juce::ColourGradient (Skin::glass (4).withAlpha (0.62f), 0, 0, Skin::glass (1).withAlpha (0.12f), 0, tall, false));
                g.fillPath (fill);
                if (get (specHold) != 0) { g.setColour (Skin::glass (0).withAlpha (0.8f)); g.strokePath (path (curves[0].hold), juce::PathStrokeType (1)); }
                g.setColour (Skin::ivory);
                g.strokePath (line, juce::PathStrokeType (1.5f));
            }
            if (second >= 0 && curves[1].level.size() == points) { g.setColour (Skin::glass (6)); g.strokePath (path (curves[1].level), juce::PathStrokeType (1.5f)); }
            const auto sloped = [&] (std::vector<float> v, float by) { for (size_t i = 0; i < v.size(); ++i) v[i] += by + (float) get (specSlope) / 10 * (float) std::log2 (hertz (i) / 1000); return v; };
            if (kept != nullptr) { g.setColour (Skin::glass (2)); g.strokePath (path (sloped (kept->levels[(size_t) first], get (specMatch) && known() ? shift : 0)), juce::PathStrokeType (1.4f)); }
            if ((kept != nullptr || get (specMean)) && average.size() == points) { g.setColour (Skin::glass (3)); g.strokePath (path (sloped (average, 0)), juce::PathStrokeType (1.4f)); }
            const bool against = differs();
            if (against || (get (specApart) && second >= 0 && apart.size() == points))
            {
                const auto& bend = against ? other : apart;
                const float mid = tall * 0.8f, each = tall * 0.17f / 12;
                g.setColour (Colour (0xff0c0e18).withAlpha (0.72f));
                g.fillRect (0.0f, mid - each * 12.6f, W, each * 25.2f);
                g.setColour (Skin::ivory.withAlpha (0.35f));
                g.fillRect (0.0f, mid, W, 1.0f);
                for (float v : { -12.0f, -6.0f, 6.0f, 12.0f }) { g.setColour (pen::line); g.fillRect (0.0f, mid - v * each, W, 1.0f); pen::text (g, (v > 0 ? "+" : "") + pen::number (v, 0), 4, mid - v * each, 9, pen::dim); }
                juce::Path q;
                q.startNewSubPath (0, mid);
                for (size_t i = 0; i < points; ++i) q.lineTo (x (i), mid - juce::jlimit (-12.0f, 12.0f, bend[i]) * each);
                q.lineTo (W, mid);
                q.closeSubPath();
                g.setColour (Skin::glass (0).withAlpha (0.55f));
                g.fillPath (q);
            }
        }
        if (second >= 0)
        {
            static const char* const names[] { "", "Left", "Right", "Middle", "Sides" };
            pen::text (g, names[first], 8, 11, 11, Skin::ivory);
            pen::text (g, names[second], 54, 11, 11, Skin::glass (6));
            if (get (specApart) && ! differs()) pen::text (g, juce::String (names[first]) + " minus " + juce::String (names[second]).toLowerCase(), 100, 11, 11, Skin::glass (0));
        }
        controls (g, W, H, second >= 0 ? 27.0f : 11.0f);
    }

    int button (juce::Point<float> at) const override { return keeps.contains (at) ? 0 : drops.contains (at) ? 1 : -1; }
    std::vector<Offer> offers() const override
    {
        std::vector<Offer> all { { "Keep this spectrum to compare with", 0 }, { "Keep the spectrum of a file...", 2 } };
        if (p.kept() != nullptr) all.push_back ({ "Forget the kept spectrum", 1 });
        return all;
    }

    void press (int i) override
    {
        if (i == 0) wanted = true;
        else if (i == 1) p.hold (nullptr);
        else
        {
            chooser = std::make_unique<juce::FileChooser> ("A recording to compare with", juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& c) { if (c.getResult() != juce::File()) hear (c.getResult()); });
        }
    }

    void hear (const juce::File& file) override
    {
        if (busy.exchange (true)) return;
        failed = false;
        pool.addJob ([this, file] { failed = ! measure (file); busy = false; });
    }

    double reads (size_t hz) const override { return differs() ? other[(size_t) juce::jlimit (0, points - 1, juce::roundToInt (pen::across ((double) hz, (float) points - 1)))] : -999; }

    juce::String words() const override
    {
        if (keeps.contains (over)) return "Keep the average since Restart, to compare with";
        if (drops.contains (over)) return "Forget the kept one";
        const float tall = h - 18;
        if (over.x < 0 || over.y > tall) return {};
        const double hz = pen::hertzAt (over.x, w);
        const auto i = (size_t) juce::jlimit (0, points - 1, juce::roundToInt (over.x / w * (points - 1)));
        return pen::hertz (hz) + "   " + pen::note (hz) + "   " + (curves[0].level.size() == points ? pen::number (curves[0].level[i]) + " dB" : juce::String()) + (differs() ? "   " + juce::String (other[i] > 0.04f ? "+" : "") + pen::number (other[i]) + " dB against the kept one" : juce::String());
    }

private:
    std::pair<int, int> sides() const
    {
        static constexpr std::pair<int, int> all[] { { 0, -1 }, { 1, 2 }, { 3, 4 }, { 1, -1 }, { 2, -1 }, { 3, -1 }, { 4, -1 } };
        return all[get (specSide)];
    }
    static double hertz (size_t i) { return lowest * std::pow (topmost / lowest, (double) i / (points - 1)); }
    bool known() const { return mean.many() >= 15; }
    bool differs() const { return kept != nullptr && get (specDiffer) != 0 && known() && other.size() == points; }

    void gather (const Mean& from, double at, int side, std::vector<float>& to)
    {
        flat.set (points, lowest, topmost, at, Mean::size (at), 0);
        from.power (side, sums);
        flat.read (sums, to);
    }

    void compare (const std::vector<float>& with)
    {
        const float top = *std::max_element (average.begin(), average.end()), high = *std::max_element (with.begin(), with.end());
        weight.resize (points);
        float sum = 0, all = 0;
        for (size_t i = 0; i < points; ++i)
        {
            const float close = juce::jmin (average[i] - top, with[i] - high) + 3 * (float) std::log2 (hertz (i) / 100);
            weight[i] = average[i] > top - 80 && with[i] > high - 80 ? std::pow (10.0f, close / 20) : 0;
            if (hertz (i) < 40 || hertz (i) > 16000) continue;
            sum += weight[i] * (average[i] - with[i]);
            all += weight[i];
        }
        shift = all > 0 ? sum / all : 0;
        other.assign (points, 0);
        for (int i = 0; i < points; ++i)
        {
            float v = 0, n = 0;
            for (int k = juce::jmax (0, i - 4); k <= juce::jmin (points - 1, i + 4); ++k)
            {
                v += weight[(size_t) k] * (average[(size_t) k] - with[(size_t) k]);
                n += weight[(size_t) k];
            }
            other[(size_t) i] = n > 0 ? juce::jlimit (-24.0f, 24.0f, v / n - (get (specMatch) ? shift : 0)) : 0;
        }
    }

    void keep()
    {
        if (! known()) { note = 4; return; }
        auto k = std::make_shared<Kept>();
        k->name = "Kept";
        for (int side = 0; side < Mean::sides; ++side) gather (mean, rate, side, k->levels[(size_t) side]);
        p.hold (std::move (k));
        mean.clear();
        heard = 0;
        average.clear();
        other.clear();
    }

    bool measure (const juce::File& file)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        const std::unique_ptr<juce::AudioFormatReader> in (formats.createReaderFor (file));
        if (in == nullptr || in->sampleRate < 8000 || in->numChannels < 1) return false;
        const int n = Mean::size (in->sampleRate), wide = juce::jmin (2, (int) in->numChannels);
        juce::AudioBuffer<float> part (2, n);
        Shot look;
        look.set (n, 0);
        Mean whole;
        for (juce::int64 at = 0; at < in->lengthInSamples; at += n / 2)
        {
            if (quit) return true;
            part.clear();
            if (! in->read (part.getArrayOfWritePointers(), wide, at, (int) std::min<juce::int64> (n, in->lengthInSamples - at))) return false;
            if (wide == 1) part.copyFrom (1, 0, part, 0, 0, n);
            if (part.getMagnitude (0, n) < 1e-4f) continue;
            look.take (part.getReadPointer (0), part.getReadPointer (1));
            whole.add (look);
        }
        if (whole.many() == 0) return false;
        auto k = std::make_shared<Kept>();
        k->name = file.getFileNameWithoutExtension();
        Reader to;
        to.set (points, lowest, topmost, in->sampleRate, n, 0);
        std::vector<double> power;
        for (int side = 0; side < Mean::sides; ++side) { whole.power (side, power); to.read (power, k->levels[(size_t) side]); }
        p.hold (std::move (k));
        return true;
    }

    void controls (juce::Graphics& g, float W, float H, float line)
    {
        keeps = drops = {};
        if (W < 170 || H < 90) return;
        const auto pill = [&] (juce::Rectangle<float>& r, float right, const char* words)
        {
            r = { right - 40, 3, 40, 17 };
            const bool hot = r.contains (over);
            g.setColour (hot ? Skin::rim : Colour (0xff1a1e33));
            g.fillRoundedRectangle (r, 5);
            pen::text (g, words, r.getCentreX(), r.getCentreY(), 10.5f, hot ? Skin::ivory : pen::dim, Just::horizontallyCentred);
        };
        pill (keeps, W - 32, "Keep");
        if (kept != nullptr) pill (drops, W - 76, "Forget");
        float x = 8;
        const auto say = [&] (juce::String words, Colour ink)
        {
            const float room = W - (line < 20 ? 124.0f : 12.0f) - x;
            if (room < 30) return;
            const auto f = Skin::font (11);
            if (juce::GlyphArrangement::getStringWidth (f, words) > room) { while (words.length() > 3 && juce::GlyphArrangement::getStringWidth (f, words + "...") > room) words = words.dropLastCharacters (1); words = words.trim() + "..."; }
            pen::text (g, words, x, line, 11, ink);
            x += juce::GlyphArrangement::getStringWidth (f, words) + 14;
        };
        if (busy) return say ("Reading the file...", pen::dim);
        if (failed) say ("Could not read that file", Skin::glass (2));
        if (note > 0) say ("Play something first, then keep it", Skin::glass (0));
        if (average.size() == points && (kept != nullptr || get (specMean))) say ("Average", Skin::glass (3));
        if (differs()) say ("Difference", Skin::glass (0));
        if (kept != nullptr) say (kept->name, Skin::glass (2));
    }

    struct Curve { std::vector<float> level, hold; };
    Mean mean;
    Shot still;
    Reader flat;
    std::shared_ptr<const Kept> kept;
    std::vector<double> sums;
    std::vector<float> average, other, weight;
    juce::Rectangle<float> keeps, drops;
    double rate = 48000, note = 0;
    float shift = 0;
    int heard = 0;
    std::atomic<bool> wanted { false }, busy { false }, failed { false }, quit { false };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::ThreadPool pool { juce::ThreadPoolOptions{}.withThreadName ("Openwork spectrum").withNumberOfThreads (1).withDesiredThreadPriority (juce::Thread::Priority::low) };
    Shot shot;
    Reader reader;
    std::array<Curve, 2> curves;
    std::vector<double> powers;
    std::vector<float> fresh, apart;
    std::array<int, 4> last {};
};

class SpectrogramPane : public Pane
{
public:
    using Pane::Pane;
    static constexpr int columns = 900, rows = 768, shown = 384;
    void restart() override { std::fill (kept.begin(), kept.end(), -300.0f); stale = true; }
    void advance (double, const Sound& s) override
    {
        if (kept.empty()) { kept.assign ((size_t) columns * rows, -300.0f); stale = true; }
        const int size = get (gramSize);
        shot.set (size, 0);
        reader.set (rows, lowest, topmost, s.rate, size, 3);
        powers.resize ((size_t) size / 2 + 1);
        const double hop = get (gramTime) * s.rate / columns;
        due += s.fresh;
        int left = juce::jmin (24, (int) (due / hop));
        due = std::fmod (due, hop);
        for (; left > 0; --left)
        {
            const int back = (int) (due + (left - 1) * hop);
            shot.take (s.last (0, size + back), s.last (1, size + back));
            for (size_t k = 0; k + 1 < powers.size(); ++k) powers[k] = power (get (gramSide), shot.one[k], shot.two[k]);
            reader.read (powers, fresh);
            std::copy (fresh.begin(), fresh.end(), kept.begin() + head * rows);
            if (! stale && get (gramLook) == 0) paint (head);
            head = (head + 1) % columns;
        }
    }

    void draw (juce::Graphics& g, float W, float H, float s) override
    {
        if (kept.empty()) return;
        const std::array<int, 4> key { get (gramColour), get (gramZoom), get (gramRange), get (gramLook) };
        if (key != last) { last = key; stale = true; }
        const auto [low, high] = zoom();
        if (get (gramLook) == 1) return falls (g, W, H, s, low, high);
        if (! image.isValid()) image = juce::Image (juce::Image::RGB, columns, shown, true, juce::SoftwareImageType());
        if (stale) for (int c = 0; c < columns; ++c) paint (c);
        stale = false;
        const float tall = H, cut = W * (float) (columns - head) / columns;
        g.setOpacity (1);
        g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
        if (get (gramWay) != 0) return upright (g, W, H, low, high);
        const auto piece = [&] (int from, int many, float x, float wide) { if (many > 0) g.drawImageTransformed (image.getClippedImage ({ from, 0, many, shown }), juce::AffineTransform::scale (wide / (float) many, tall / shown).translated (x, 0)); };
        piece (head, columns - head, 0, cut);
        piece (0, head, cut, W - cut);
        float before = H + 20;
        for (double base : { 10.0, 100.0, 1000.0, 10000.0 })
            for (int m : { 1, 2, 5 })
            {
                const double hz = base * m;
                if (hz < low * 1.05 || hz > high * 0.95) continue;
                const float y = tall - pen::across (hz, tall, low, high);
                if (before - y < 16) continue;
                before = y;
                pen::text (g, hz < 1000 ? juce::String (juce::roundToInt (hz)) : juce::String (juce::roundToInt (hz / 1000)) + "k", 5, y, 10, Skin::ivory.withAlpha (0.75f));
                g.setColour (Skin::ivory.withAlpha (0.14f));
                g.fillRect (28.0f, y, W, 1.0f);
            }
        pen::text (g, juce::String (get (gramTime)) + " s", 40, H - 9, 10, Skin::ivory.withAlpha (0.7f));
        pen::text (g, "now", W - 5, H - 9, 10, Skin::ivory.withAlpha (0.7f), Just::right);
    }

    juce::String words() const override
    {
        if (over.x < 0 || get (gramLook) == 1) return {};
        const auto [low, high] = zoom();
        const int way = get (gramWay);
        const float tall = h - 16;
        if (way != 0 && over.y > tall) return {};
        const double hz = way == 0 ? pen::hertzAt (h - over.y, h, low, high) : pen::hertzAt (over.x, w, low, high);
        return pen::hertz (hz) + "   " + pen::note (hz) + "   " + pen::number (get (gramTime) * (way == 0 ? 1 - over.x / w : way == 1 ? over.y / tall : 1 - over.y / tall)) + " s ago";
    }

private:
    std::pair<double, double> zoom() const
    {
        static constexpr std::pair<double, double> all[] { { lowest, topmost }, { 20, 300 }, { 200, 4000 }, { 2000, topmost } };
        return all[get (gramZoom)];
    }

    static constexpr int byFrequency = 5;
    static juce::PixelARGB shade (int palette, double hz, float v) { return palette == byFrequency ? pen::rainbow (hz, v) : pen::heat (palette, v); }

    // Lows on the left, time going up or down

    void upright (juce::Graphics& g, float W, float H, double low, double high)
    {
        const float tall = H - 16, step = tall / columns;
        const bool up = get (gramWay) == 1;
        const auto piece = [&] (int from, int many, int before)
        {
            if (many < 1) return;
            const float start = (float) before * step;
            g.drawImageTransformed (image.getClippedImage ({ from, 0, many, shown }), juce::AffineTransform (0, -W / shown, W, up ? -step : step, 0, up ? tall - start : start));
        };
        {
            const juce::Graphics::ScopedSaveState keep (g);
            g.reduceClipRegion (juce::Rectangle<float> (W, tall).toNearestInt());
            piece (head, columns - head, 0);
            piece (0, head, columns - head);
        }
        float before = -100;
        for (double base : { 10.0, 100.0, 1000.0, 10000.0 })
            for (int m : { 1, 2, 5 })
            {
                const double hz = base * m;
                if (hz < low * 1.05 || hz > high * 0.95) continue;
                const float x = pen::across (hz, W, low, high);
                if (x - before < 30) continue;
                before = x;
                g.setColour (Skin::ivory.withAlpha (0.14f));
                g.fillRect (x, 0.0f, 1.0f, tall);
                pen::text (g, hz < 1000 ? juce::String (juce::roundToInt (hz)) : juce::String (juce::roundToInt (hz / 1000)) + "k", x, H - 8, 10, pen::soft, Just::horizontallyCentred);
            }
        pen::text (g, "now", W - 5, up ? 9 : tall - 9, 10, Skin::ivory.withAlpha (0.7f), Just::right);
        pen::text (g, juce::String (get (gramTime)) + " s", W - 5, up ? tall - 9 : 9, 10, Skin::ivory.withAlpha (0.7f), Just::right);
    }

    float strength (int column, float part) const
    {
        const auto [low, high] = zoom();
        const double hz = low * std::pow (high / low, (double) part), at = std::log (hz / lowest) / std::log (topmost / lowest) * (rows - 1);
        const int i = juce::jlimit (0, rows - 2, (int) at);
        const float t = (float) at - (float) i, *v = kept.data() + column * rows + i;
        return 1 + (v[0] + t * (v[1] - v[0]) + 6) / (float) get (gramRange);
    }

    void paint (int column)
    {
        if (! image.isValid()) return;
        const int palette = get (gramColour);
        const juce::Image::BitmapData to (image, column, 0, 1, shown, juce::Image::BitmapData::writeOnly);
        const auto [low, high] = zoom();
        const double from = std::log (low / lowest) / std::log (topmost / lowest) * (rows - 1), step = std::log (high / low) / std::log (topmost / lowest) * (rows - 1) / (shown - 1);
        const float *v = kept.data() + column * rows, range = (float) get (gramRange);
        for (int y = 0; y < shown; ++y)
        {
            const double at = from + step * (shown - 1 - y);
            const int i = juce::jlimit (0, rows - 2, (int) at);
            const float t = (float) at - (float) i;
            const auto c = shade (palette, lowest * std::pow (topmost / lowest, at / (rows - 1)), 1 + (v[i] + t * (v[i + 1] - v[i]) + 6) / range);
            auto* q = to.getPixelPointer (0, y);
            reinterpret_cast<juce::PixelRGB*> (q)->setARGB (255, c.getRed(), c.getGreen(), c.getBlue());
        }
    }

    // Ridges from front to back. Each column remembers how high it is filled

    void falls (juce::Graphics& g, float W, float H, float s, double low, double high)
    {
        const int wide = juce::jlimit (60, 1200, (int) (W * s)), tall = juce::jlimit (40, 900, (int) ((H - 16) * s)), layers = 90;
        if (ridge.getWidth() != wide || ridge.getHeight() != tall) ridge = juce::Image (juce::Image::RGB, wide, tall, true, juce::SoftwareImageType());
        ridge.clear (ridge.getBounds(), Colour (0xff080911));
        {
            const juce::Image::BitmapData to (ridge, juce::Image::BitmapData::readWrite);
            std::vector<int> filled ((size_t) wide, tall);
            const int palette = get (gramColour);
            for (int l = 0; l < layers; ++l)
            {
                const float back = (float) l / (layers - 1), narrow = 1 - 0.3f * back, base = (float) tall * (1 - 0.56f * back) - 2, rise = (float) tall * 0.42f * (1 - 0.35f * back), dark = 1 - 0.75f * back;
                const int column = (head - 1 - l * columns / 3 / layers + 2 * columns) % columns, x0 = (int) ((float) wide * (1 - narrow) / 2), x1 = wide - x0;
                for (int x = x0; x < x1; ++x)
                {
                    const float v = juce::jlimit (0.0f, 1.0f, strength (column, (float) (x - x0) / (float) (x1 - x0)));
                    const int top = juce::jmax (0, (int) (base - v * rise)), floor = filled[(size_t) x];
                    if (top >= floor) continue;
                    const auto c = shade (palette, low * std::pow (high / low, (double) (x - x0) / (x1 - x0)), 0.12f + 0.88f * v);
                    for (int y = top; y < floor; ++y)
                    {
                        const float lit = dark * (y < top + 2 ? 1.0f : 0.32f * juce::jmax (0.0f, 1 - (float) (y - top) / rise));
                        reinterpret_cast<juce::PixelRGB*> (to.getPixelPointer (x, y))->setARGB (255, (juce::uint8) (8 + (float) c.getRed() * lit * 0.96f), (juce::uint8) (9 + (float) c.getGreen() * lit * 0.96f), (juce::uint8) (17 + (float) c.getBlue() * lit * 0.93f));
                    }
                    filled[(size_t) x] = top;
                }
            }
        }
        g.setOpacity (1);
        g.drawImage (ridge, { 0, 0, W, H - 16 });
        pen::grid (g, W, 0, low, high);
        float before = -100;
        for (double hz : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
        {
            if (hz < low * 1.05 || hz > high * 0.95) continue;
            const float x = pen::across (hz, W, low, high);
            if (x - before < 30) continue;
            before = x;
            pen::text (g, hz < 1000 ? juce::String (juce::roundToInt (hz)) : juce::String (juce::roundToInt (hz / 1000)) + "k", x, H - 8, 10, pen::soft, Just::horizontallyCentred);
        }
    }

    Shot shot;
    Reader reader;
    std::vector<double> powers;
    std::vector<float> kept, fresh;
    juce::Image image, ridge;
    std::array<int, 4> last { -1, -1, -1, -1 };
    double due = 0;
    int head = 0;
    bool stale = true;
};

class TunerPane : public Pane
{
public:
    using Pane::Pane;
    void restart() override { hz = 0; }
    void advance (double passed, const Sound& s) override
    {
        since += passed;
        old += passed;
        if (since < 0.05) return;
        since = 0;
        pitch.prepare (s.rate);
        const int n = pitch.length();
        x.resize ((size_t) n);
        const float *l = s.last (0, n), *r = s.last (1, n);
        for (int i = 0; i < n; ++i) x[(size_t) i] = mix (get (tuneSide), l[i], r[i]);
        const auto found = s.quiet > 0.2 ? Pitch::Note {} : pitch.find (x.data());
        const double aim = target();
        double now = found.clear > 0.8 ? found.hz : 0;
        if (aim > 0 && (now <= 0 || std::abs (1200 * std::log2 (now / aim)) > 100) && s.quiet < 0.2)
        {
            const double near = pitch.near (x.data(), aim);
            if (near > 0 && std::abs (1200 * std::log2 (near / aim)) < 60 && pitch.strength (x.data(), near) > 0.001) now = near;
        }
        if (now <= 0) return;
        hz = old < 0.4 && std::abs (1200 * std::log2 (now / hz)) < 40 ? hz * std::pow (now / hz, 0.35) : now;
        old = 0;
    }

    double target() const { return get (tuneWay) == 1 ? get (tuneA) / 100.0 * std::pow (2.0, (get (tuneNote) - 69) / 12.0) : get (tuneWay) == 2 ? get (tuneHz) / 100.0 : 0; }
    double reads (size_t) const override { return old < 1 ? hz : 0; }

    void draw (juce::Graphics& g, float W, float H, float) override
    {
        const float s = juce::jmin (W / 300, H / 210), cx = W / 2, cy = H / 2 - 4 * s;
        const double a4 = get (tuneA) / 100.0, aim = target();
        const bool live = hz > 0 && old < 1, any = hz > 0 && old < 6;
        const double n = any ? 69 + 12 * std::log2 (hz / a4) : 69, near = std::round (n), cents = ! any ? 0 : aim > 0 ? 1200 * std::log2 (hz / aim) : (n - near) * 100;
        const bool good = live && std::abs (cents) < 3;
        const auto ink = live ? Skin::ivory : pen::soft;
        if (get (tuneWay) == 2) pen::text (g, juce::String (aim, 2) + " Hz", cx, cy - 34 * s, 38 * s, ink, Just::horizontallyCentred, Skin::light);
        else if (any || aim > 0)
        {
            const auto name = juce::MidiMessage::getMidiNoteName (aim > 0 ? get (tuneNote) : (int) near, true, true, 4);
            const auto letter = name.trimCharactersAtEnd ("0123456789-");
            pen::text (g, letter, cx - 6 * s, cy - 38 * s, 84 * s, ink, Just::horizontallyCentred, Skin::light);
            pen::text (g, name.substring (letter.length()), cx + (letter.length() > 1 ? 52 : 34) * s, cy - 14 * s, 24 * s, pen::dim);
        }
        else pen::text (g, "Play one note", cx, cy - 30 * s, 20 * s, pen::soft, Just::horizontallyCentred, Skin::light);
        for (int i = -50; i <= 50; i += 5)
        {
            const float x0 = cx + (float) i * 2.5f * s;
            g.setColour (i == 0 ? Skin::glass (3) : pen::soft.withAlpha (i % 25 == 0 ? 0.9f : 0.5f));
            g.fillRect (x0 - 0.8f * s, cy + 34 * s, 1.6f * s, (i % 25 == 0 ? 16.0f : 8.0f) * s);
        }
        for (int i : { -50, 0, 50 }) pen::text (g, (i > 0 ? "+" : "") + pen::number (i, 0), cx + (float) i * 2.5f * s, cy + 58 * s, 10 * s, pen::soft, Just::horizontallyCentred);
        if (! any) return pen::text (g, "A = " + juce::String (a4, a4 == std::round (a4) ? 0 : 2) + " Hz", cx, cy + 94 * s, 12 * s, pen::soft, Just::horizontallyCentred);
        const float x0 = cx + (float) juce::jlimit (-54.0, 54.0, cents) * 2.5f * s;
        juce::Path arrow;
        arrow.addTriangle (x0, cy + 32 * s, x0 - 7 * s, cy + 18 * s, x0 + 7 * s, cy + 18 * s);
        g.setColour ((good ? Skin::glass (3) : Skin::glass (0)).withAlpha (live ? 1.0f : 0.35f));
        g.fillPath (arrow);
        pen::text (g, std::abs (cents) > 999 ? pen::number (cents / 100) + " semitones" : (cents > 0.05 ? "+" : "") + pen::number (cents) + " cents", cx, cy + 76 * s, 15 * s, good ? Skin::glass (3) : ink, Just::horizontallyCentred, Skin::bold);
        pen::text (g, juce::String (hz, 2) + " Hz" + (get (tuneWay) == 2 ? juce::String() : "     A = " + juce::String (a4, a4 == std::round (a4) ? 0 : 2) + " Hz"), cx, cy + 94 * s, 12 * s, pen::dim, Just::horizontallyCentred);
    }

private:
    Pitch pitch;
    std::vector<float> x;
    double hz = 0, old = 100, since = 0;
};

std::unique_ptr<Pane> tonePane (int kind, AnalyserProcessor& p)
{
    if (kind == spectrum) return std::make_unique<SpectrumPane> (p);
    if (kind == spectrogram) return std::make_unique<SpectrogramPane> (p);
    return std::make_unique<TunerPane> (p);
}
}
