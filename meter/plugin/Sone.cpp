#include "Editor.h"

using openwork::meter::Heard;

static constexpr std::array<float, 25> edges { 20, 100, 200, 300, 400, 510, 630, 770, 920, 1080, 1270, 1480, 1720, 2000, 2320, 2700, 3150, 3700, 4400, 5300, 6400, 7700, 9500, 12000, 15500 };

static float bark (float hz)
{
    size_t i = 1;
    while (i + 1 < edges.size() && edges[i] < hz) ++i;
    return (float) i - 1 + (hz - edges[i - 1]) / (edges[i] - edges[i - 1]);
}

static float roof (float v)
{
    float top = 1;
    while (top < v) top *= 2;
    return top;
}

void Sones::refresh (double passed)
{
    openwork::hearing::Pattern pattern {};
    openwork::hearing::total (processor.heard.core(), &pattern);
    float most = 0;
    for (size_t b = 0; b < bars.size(); ++b)
    {
        float v = 0;
        for (size_t k = 0; k < 10; ++k) v += pattern[b * 10 + k] / 10;
        bars[b] += (v - bars[b]) * (float) (1 - std::exp (-passed / (v > bars[b] ? 0.03 : 0.25)));
        most = std::max (most, bars[b]);
    }
    const float wanted = roof (std::max (most * 1.1f, 0.5f));
    if (wanted > top || (still += passed) > 3) { top = wanted; still = 0; }
    if (wanted >= top) still = 0;
    repaint();
}

juce::String Sones::advice() const
{
    if (processor.hissing) return "Hold a sound level meter where you sit, then press Level and type what it shows. Set it to A or C, and slow.";
    if (processor.seat <= 0) return "Press Test sound first. It plays a soft noise at -20 dB, so start with the volume low and turn it up to where you listen.";
    return {};
}

void Sones::paint (juce::Graphics& g)
{
    g.fillAll (Skin::night);
    auto side = getLocalBounds().toFloat();
    auto field = side.removeFromLeft (side.getWidth() - 330);
    g.setColour (Skin::panel);
    g.fillRect (side);
    g.setColour (Skin::rim);
    g.fillRect (side.withWidth (1));
    const auto area = field.withTrimmedLeft (58).withTrimmedRight (24).withTrimmedTop (34).withTrimmedBottom (50);
    const auto text = advice();
    if (text.isNotEmpty())
    {
        g.setColour (Skin::muted);
        g.setFont (Skin::font (21, Skin::light));
        g.drawFittedText (text, area.toNearestInt().reduced (60, 20), juce::Justification::centred, 4, 1.0f);
    }
    else if (processor.view ("sones", 0) == 0) drawNow (g, area);
    else drawTime (g, area);

    auto r = side.reduced (22, 18);
    const float seat = processor.seat;
    const double now = processor.heard.now, loudest = processor.heard.loudest();
    const bool known = seat > 0, any = known && now > 0.02;
    const auto line = [&] (const juce::String& name, const juce::String& value, const char* unit, float size)
    {
        g.setColour (Skin::muted);
        g.setFont (Skin::font (13.5f));
        g.drawText (name, r.removeFromTop (18), juce::Justification::left);
        auto row = r.removeFromTop (size + 14);
        g.setColour (Skin::ivory);
        g.setFont (Skin::font (size, Skin::medium));
        g.drawText (value, row, juce::Justification::centredLeft);
        g.setColour (Skin::muted);
        g.setFont (Skin::font (13));
        g.drawText (unit, row, juce::Justification::centredRight);
        r.removeFromTop (6);
    };
    const auto sone = [] (double v) { return juce::String (v, v < 10 ? 2 : 1); };
    line ("Loudness", any ? sone (now) : "--", "sone", 52);
    line ("Loudest moments", known && loudest > 0 ? sone (loudest) : "--", "sone", 31);
    line ("As loud as a 1 kHz tone at", any ? juce::String (openwork::hearing::phon (now), 1) : "--", "dB", 31);
    line ("Test sound at your seat", known ? juce::String (seat, seat == std::round (seat) ? 0 : 1) : "--", "dB SPL", 31);
    g.setColour (Skin::muted);
    g.setFont (Skin::font (13));
    g.drawFittedText ("Twice the number sounds twice as loud. An estimate after the Zwicker method, ISO 532-1, for sound from the front. The loudest moments are passed 5 % of the time." + juce::String (processor.speakers().count > 2 ? " All speakers but the LFE are added up." : ""), r.removeFromBottom (90).toNearestInt(), juce::Justification::bottomLeft, 5, 1.0f);
}

void Sones::drawNow (juce::Graphics& g, juce::Rectangle<float> a) const
{
    g.setFont (Skin::font (12));
    for (int i = 0; i <= 4; ++i)
    {
        const float y = a.getBottom() - a.getHeight() * (float) i / 4;
        g.setColour (Skin::rim.withAlpha (0.45f));
        g.fillRect (a.getX(), y, a.getWidth(), 1.0f);
        g.setColour (Skin::muted);
        g.drawText (juce::String (top * (float) i / 4, top < 4 ? 2 : 1), juce::Rectangle<float> (4, y - 8, 46, 16), juce::Justification::centredRight);
    }
    g.drawText ("sone in each of the 24 bands of hearing", a.withY (6).withHeight (16), juce::Justification::left);
    const float wide = a.getWidth() / (float) bars.size();
    for (size_t b = 0; b < bars.size(); ++b)
    {
        const float tall = a.getHeight() * juce::jmin (1.0f, bars[b] / top);
        g.setColour (Skin::glass (b < 5 ? 0 : b < 16 ? 2 : 4).withAlpha (0.85f));
        if (tall > 0.5f) g.fillRoundedRectangle (a.getX() + wide * (float) b + 2, a.getBottom() - tall, wide - 4, tall, juce::jmin (4.0f, tall / 2));
    }
    g.setColour (Skin::muted);
    for (const auto& [hz, name] : { std::pair { 100.0f, "100" }, { 300.0f, "300" }, { 510.0f, "500" }, { 1000.0f, "1k" }, { 2000.0f, "2k" }, { 4000.0f, "4k" }, { 8000.0f, "8k" }, { 15500.0f, "15k" } })
        g.drawText (name, juce::Rectangle<float> (40, 16).withCentre ({ a.getX() + wide * bark (hz), a.getBottom() + 14 }), juce::Justification::centred);
    for (const auto& [from, to, name] : { std::tuple { 0, 5, "Bass" }, { 5, 16, "Middle" }, { 16, 24, "Highs" } })
        g.drawText (name, juce::Rectangle<float> (a.getX() + wide * (float) from, a.getBottom() + 26, wide * (float) (to - from), 16), juce::Justification::centred);
}

void Sones::drawTime (juce::Graphics& g, juce::Rectangle<float> a) const
{
    const auto& h = processor.heard;
    constexpr int shown = 600;
    const int end = h.written(), from = juce::jmax (0, end - shown);
    const float loudest = (float) h.loudest();
    float most = juce::jmax (1.0f, loudest);
    for (int i = from; i < end; ++i) most = juce::jmax (most, h.at (i));
    const float high = roof (most * 1.05f);
    const auto y = [&] (float v) { return a.getBottom() - a.getHeight() * v / high; };
    const auto x = [&] (int i) { return a.getRight() - a.getWidth() * (float) (end - 1 - i) / (float) (shown - 1); };
    g.setFont (Skin::font (12));
    for (int i = 0; i <= 4; ++i)
    {
        const float v = high * (float) i / 4;
        g.setColour (Skin::rim.withAlpha (0.45f));
        g.fillRect (a.getX(), y (v), a.getWidth(), 1.0f);
        g.setColour (Skin::muted);
        g.drawText (juce::String (v, high < 8 ? 2 : 0), juce::Rectangle<float> (4, y (v) - 8, 46, 16), juce::Justification::centredRight);
    }
    g.drawText ("sone, the last minute", a.withY (6).withHeight (16), juce::Justification::left);
    for (int s = 10; s < 60; s += 10) g.drawText ("-" + juce::String (60 - s) + " s", juce::Rectangle<float> (50, 16).withCentre ({ a.getX() + a.getWidth() * (float) s / 60, a.getBottom() + 16 }), juce::Justification::centred);
    if (end - from < 2) return;
    juce::Path line;
    line.startNewSubPath (x (from), y (h.at (from)));
    for (int i = from + 1; i < end; ++i) line.lineTo (x (i), y (h.at (i)));
    auto fill = line;
    fill.lineTo (x (end - 1), a.getBottom());
    fill.lineTo (x (from), a.getBottom());
    fill.closeSubPath();
    g.setColour (Skin::glass (4).withAlpha (0.2f));
    g.fillPath (fill);
    g.setColour (Skin::glass (4));
    g.strokePath (line, juce::PathStrokeType (2));
    if (loudest <= 0) return;
    const float dashes[] { 6, 5 };
    g.setColour (Skin::glass (0));
    g.drawDashedLine ({ a.getX(), y (loudest), a.getRight(), y (loudest) }, dashes, 2, 1.6f);
    g.drawText ("Loudest moments", a.withY (y (loudest) - 18).withHeight (16), juce::Justification::right);
}
