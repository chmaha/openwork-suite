#include "Editor.h"

using openwork::Listen;
using openwork::meter::ranges;

openwork::eq::Target Tone::target() const
{
    const int t = processor.view ("target", 0);
    if (t < 0 && ! shelf.records.empty())
    {
        std::vector<Listen::Curve> all;
        for (const auto& r : shelf.records) all.push_back (r.curve);
        return openwork::eq::average (all);
    }
    return openwork::eq::like (openwork::eq::styles[(size_t) juce::jlimit (0, (int) openwork::eq::styles.size() - 1, t)]);
}

juce::String Tone::targetName() const
{
    const int t = processor.view ("target", 0);
    return t < 0 && ! shelf.records.empty() ? "my recordings (" + juce::String (shelf.records.size()) + ")" : juce::String (openwork::eq::styles[(size_t) juce::jlimit (0, (int) openwork::eq::styles.size() - 1, t)].name);
}

float Tone::apart (int range) const
{
    const auto t = target();
    const double shift = openwork::eq::offset (now.average, t, 100, 8000);
    double sum = 0;
    int count = 0;
    for (int i = 0; i < Listen::points; ++i)
        if (const double hz = Listen::hertz (i); hz >= ranges[(size_t) range].low && hz <= ranges[(size_t) range].high) { sum += now.average[(size_t) i] - shift - t.level[(size_t) i]; ++count; }
    return (float) (sum / juce::jmax (1, count));
}

float Tone::slack (int range) const
{
    const auto t = target();
    double sum = 0;
    int count = 0;
    for (int i = 0; i < Listen::points; ++i)
        if (const double hz = Listen::hertz (i); hz >= ranges[(size_t) range].low && hz <= ranges[(size_t) range].high) { sum += t.spread[(size_t) i]; ++count; }
    return (float) (sum / juce::jmax (1, count));
}

juce::String Tone::verdict() const
{
    if (shelf.working()) return "Reading your recordings";
    if (shelf.message.isNotEmpty()) return shelf.message;
    if (! now.ready) return {};
    juce::StringArray off;
    for (int i = 0; i < 3; ++i)
        if (const float v = apart (i); std::abs (v) > slack (i)) off.add (juce::String (ranges[(size_t) i].name) + (v > 0 ? ": more than usual." : ": less than usual."));
    if (now.images[0].correlation < 0.3f) off.add ("Bass is wide and may weaken in mono.");
    return off.isEmpty() ? "Bass, middle and highs are all inside the usual range." : off.joinIntoString (" ");
}

void Tone::refresh()
{
    if (processor.pictures() != now.number) { now = processor.picture(); repaint(); }
}

void Tone::paint (juce::Graphics& g)
{
    g.fillAll (Skin::night);
    auto area = getLocalBounds().toFloat();
    auto low = area.removeFromBottom (158);
    const bool mono = processor.view ("mono", 1) != 0;
    auto lost = mono ? area.removeFromBottom (78).withTrimmedTop (6) : juce::Rectangle<float>();
    area = area.withTrimmedTop (34);
    const float wide = area.getWidth() - 72, from = 40;
    const auto x = [&] (double hz) { return from + wide * (float) (std::log (hz / 20) / std::log (1000.0)); };
    const auto t = target();
    const int way = processor.view ("way", 0);
    const double shift = now.ready ? openwork::eq::offset (now.average, t, 100, 8000) : 0;
    const auto y = [&] (double v) { return juce::jmap ((float) juce::jlimit (-90.0, 60.0, v), -36.0f, 24.0f, area.getBottom() - 20, area.getY()); };
    g.setFont (Skin::font (12));
    for (int hz : { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 })
    {
        const bool edge = hz == 200 || hz == 2000;
        g.setColour (Skin::rim.withAlpha (edge ? 1.0f : 0.45f));
        g.fillRect (x (hz), area.getY(), 1.0f, area.getHeight() - 20);
        if (! lost.isEmpty()) g.fillRect (x (hz), lost.getY() + 18, 1.0f, lost.getHeight() - 22);
        if (edge) g.fillRect (x (hz), low.getY() + 10, 1.0f, low.getHeight() - 24);
        g.setColour (Skin::muted);
        g.drawText (hz < 1000 ? juce::String (hz) : juce::String (hz / 1000) + "k", juce::Rectangle<float> (40, 14).withCentre ({ x (hz), area.getBottom() - 10 }), juce::Justification::centred);
    }
    for (int v = 24; v >= -36; v -= 6)
    {
        g.setColour (Skin::rim.withAlpha (0.45f));
        g.fillRect (from, y (v), wide, 1.0f);
        g.setColour (Skin::muted);
        g.drawText (juce::String (v), juce::Rectangle<float> (2, y (v) - 8, 30, 16), juce::Justification::centredRight);
    }
    const auto inside = area.withTrimmedBottom (20).withLeft (from).withWidth (wide);
    juce::Path field;
    for (int i = 0; i < Listen::points; ++i)
    {
        const auto k = (size_t) i;
        const float px = x (Listen::hertz (i)), py = y (t.level[k] + t.spread[k]);
        i == 0 ? field.startNewSubPath (px, py) : field.lineTo (px, py);
    }
    for (int i = Listen::points - 1; i >= 0; --i) field.lineTo (x (Listen::hertz (i)), y (t.level[(size_t) i] - t.spread[(size_t) i]));
    field.closeSubPath();
    g.setColour (Skin::glass (3).withAlpha (0.2f));
    {
        const juce::Graphics::ScopedSaveState keep (g);
        g.reduceClipRegion (inside.toNearestInt());
        g.fillPath (field);
    }
    const auto line = [&] (const Listen::Curve& c, juce::Colour tint, float thick)
    {
        juce::Path p;
        for (int i = 0; i < Listen::points; ++i)
        {
            const float px = x (Listen::hertz (i)), py = y (c[(size_t) i] - shift);
            i == 0 ? p.startNewSubPath (px, py) : p.lineTo (px, py);
        }
        const juce::Graphics::ScopedSaveState keep (g);
        g.reduceClipRegion (inside.toNearestInt());
        g.setColour (tint);
        g.strokePath (p, juce::PathStrokeType (thick, juce::PathStrokeType::curved));
    };
    g.setFont (Skin::font (14));
    g.setColour (Skin::ivory);
    g.drawText (verdict(), juce::Rectangle<float> (from, 8, wide - 230, 20), juce::Justification::left);
    g.setColour (Skin::glass (3));
    g.setFont (Skin::font (12.5f));
    g.drawText ("Shaded: usual range", juce::Rectangle<float> (from + wide - 220, 8, 220, 20), juce::Justification::right);
    if (! now.ready)
    {
        g.setColour (Skin::muted);
        g.setFont (Skin::font (20, Skin::light));
        g.drawText (now.sounding ? "Listening" : "Play your music", area, juce::Justification::centred);
    }
    else
    {
        if (way == 1 && now.sounding) line (now.live, Skin::glass (4), 1.6f);
        if (way == 2) line (now.peak, Skin::glass (0), 1.6f);
        line (now.average, Skin::ivory, 2.4f);
        if (juce::Rectangle<float> (from, 0, wide, area.getBottom()).contains (hover))
        {
            const double hz = 20 * std::pow (1000.0, (hover.x - from) / wide);
            const auto k = (size_t) juce::jlimit (0, Listen::points - 1, juce::roundToInt (16.8 * std::log2 (hz / 20)));
            const float v = now.average[k] - (float) shift, off = v - t.level[k];
            g.setColour (Skin::ivory);
            g.fillEllipse (juce::Rectangle<float> (8, 8).withCentre ({ x (Listen::hertz ((int) k)), y (v) }));
            const auto tag = juce::Rectangle<float> (196, 24).withPosition (juce::jmin (hover.x + 12, from + wide - 200), juce::jmax (36.0f, hover.y - 32));
            g.setColour (Skin::raised);
            g.fillRoundedRectangle (tag, 5);
            g.setColour (Skin::ivory);
            g.setFont (Skin::font (13));
            g.drawText ((hz < 1000 ? juce::String (juce::roundToInt (hz)) + " Hz" : juce::String (hz / 1000, 2) + " kHz") + ",  " + (off > 0 ? "+" : "") + juce::String (off, 1) + " dB from middle", tag, juce::Justification::centred);
        }
    }
    if (mono)
    {
        const auto down = [&] (float v) { return juce::jmap (juce::jlimit (-60.0f, 0.0f, v), -12.0f, 0.0f, lost.getBottom() - 4, lost.getY() + 18); };
        const auto tint = Skin::glass (0);
        g.setFont (Skin::font (12));
        for (int v : { 0, -6, -12 })
        {
            g.setColour (Skin::rim.withAlpha (0.45f));
            g.fillRect (from, down ((float) v), wide, 1.0f);
            g.setColour (Skin::muted);
            g.drawText (juce::String (v), juce::Rectangle<float> (2, down ((float) v) - 8, 30, 16), juce::Justification::centredRight);
        }
        g.setColour (tint);
        g.drawText ("Lost in mono, dB.  Down to -3 is normal for wide sound", juce::Rectangle<float> (from + 6, lost.getY(), 420, 16), juce::Justification::left);
        if (now.ready)
        {
            juce::Path p;
            for (int i = 0; i < Listen::points; ++i)
            {
                const float px = x (Listen::hertz (i)), py = down (now.lost[(size_t) i]);
                i == 0 ? p.startNewSubPath (px, py) : p.lineTo (px, py);
            }
            const juce::Graphics::ScopedSaveState keep (g);
            g.reduceClipRegion (lost.withLeft (from).withWidth (wide).withTrimmedTop (16).toNearestInt());
            g.strokePath (p, juce::PathStrokeType (1.8f));
        }
    }

    // Ranges

    const double edges[] { 20, 200, 2000, 20000 };
    for (int i = 0; i < 3; ++i)
    {
        auto r = juce::Rectangle<float>::leftTopRightBottom (x (edges[i]) + 16, low.getY() + 14, x (edges[i + 1]) - 16, low.getBottom() - 12);
        const auto& image = now.images[(size_t) i];
        const float v = now.ready ? apart (i) : 0;
        const bool inside = std::abs (v) <= slack (i);
        auto head = r.removeFromTop (34);
        g.setColour (Skin::muted);
        g.setFont (Skin::font (15, Skin::medium));
        g.drawText (ranges[(size_t) i].name, head, juce::Justification::centredLeft);
        g.setColour (! now.ready ? Skin::faint : inside ? Skin::glass (3) : Skin::glass (0));
        g.setFont (Skin::font (28, Skin::medium));
        g.drawText (now.ready ? (v > 0.05f ? "+" : "") + juce::String (std::abs (v) < 0.05f ? 0.0f : v, 1) + " dB" : juce::String ("--"), head, juce::Justification::centredRight);
        const auto meter = [&] (const juce::String& name, const juce::String& text)
        {
            r.removeFromTop (8);
            auto words = r.removeFromTop (18);
            g.setFont (Skin::font (13));
            g.setColour (Skin::muted);
            g.drawText (name, words, juce::Justification::left);
            g.setColour (Skin::ivory);
            g.drawText (now.ready ? text : juce::String ("--"), words, juce::Justification::right);
            const auto b = r.removeFromTop (8);
            g.setColour (Skin::raised);
            g.fillRoundedRectangle (b, 4);
            return b;
        };
        auto b = meter ("Width", juce::String (juce::roundToInt (image.width * 100)) + " %");
        g.setColour (Skin::glass (4));
        if (now.ready) g.fillRoundedRectangle (b.withSizeKeepingCentre (juce::jmax (4.0f, b.getWidth() * image.width), 8), 4);
        b = meter ("Correlation", juce::String (image.correlation, 2));
        g.setColour (Skin::faint);
        g.fillRect (b.withSizeKeepingCentre (1, 12));
        g.setColour (image.correlation < 0 ? Skin::glass (2) : image.correlation < 0.3f && i == 0 ? Skin::glass (0) : Skin::glass (3));
        if (now.ready) g.fillRoundedRectangle (juce::Rectangle<float> (6, 14).withCentre ({ b.getX() + 3 + (b.getWidth() - 6) * (image.correlation + 1) / 2, b.getCentreY() }), 3);
    }
}
