#pragma once
#include "Processor.h"
#include "Skin.h"

namespace openwork::analyser
{
// The last second or so of left and right, copied for the pictures

class Sound
{
public:
    static constexpr int room = 65536;
    void read (const AnalyserProcessor&);
    const float* last (int side, int samples) const { return data[(size_t) side].data() + end - samples; }
    float peak (int samples) const;
    double rate = 48000, quiet = 0;
    int fresh = 0;

private:
    std::array<std::vector<float>, 2> data { std::vector<float> ((size_t) room * 3), std::vector<float> ((size_t) room * 3) };
    int end = room, seen = -1;
};

float mix (int side, float l, float r);

// From the lines of a spectrum to points spread evenly over the octaves

class Reader
{
public:
    void set (int points, double low, double high, double rate, int size, double slope);
    void read (const std::vector<double>& power, std::vector<float>& level) const;

private:
    struct Point { int from, to; float part, lift; };
    std::vector<Point> all;
    std::array<double, 6> last {};
};

// A picture that glows and fades, one brightness for each pixel

class Glow
{
public:
    void size (int w, int h);
    void fade (float keep);
    void clear() { std::fill (light.begin(), light.end(), 0.0f); }
    void dot (float x, float y, float amount, float radius);
    void spark (float x, float y, float amount);
    void line (float x0, float y0, float x1, float y1, float amount);
    void draw (juce::Graphics&, juce::Rectangle<float>, juce::Colour);
    int w = 0, h = 0;

private:
    std::vector<float> light;
    juce::Image image;
};

class Pane
{
public:
    explicit Pane (AnalyserProcessor& a) : p (a) {}
    virtual ~Pane() = default;
    virtual void advance (double, const Sound&) {}
    virtual void draw (juce::Graphics&, float w, float h, float scale) = 0;
    virtual float least() const { return 24; }
    virtual void restart() {}
    virtual juce::String words() const { return {}; }
    virtual int button (juce::Point<float>) const { return -1; }
    virtual void press (int) {}
    struct Offer { juce::String name; int press; };
    virtual std::vector<Offer> offers() const { return {}; }
    virtual void hear (const juce::File&) {}
    virtual double reads (size_t = 0) const { return 0; }
    static float turn (int needleStyle, double above);
    juce::Point<float> over { -1, -1 };
    float w = 100, h = 100, scale = 1;

protected:
    int get (Set s) const { return p.get (s); }
    AnalyserProcessor& p;
};

std::unique_ptr<Pane> makePane (int kind, AnalyserProcessor&);
std::unique_ptr<Pane> levelPane (int kind, AnalyserProcessor&);
std::unique_ptr<Pane> tonePane (int kind, AnalyserProcessor&);
std::unique_ptr<Pane> stereoPane (int kind, AnalyserProcessor&);

namespace pen
{
inline const juce::Colour line (0xff23273f), hollow (0xff171a2c), soft (0xff6c7093), dim (0xffa3a6c0);
void text (juce::Graphics&, const juce::String&, float x, float y, float size, juce::Colour, juce::Justification = juce::Justification::left, Skin::Weight = Skin::medium);
juce::String number (double v, int places = 1);
juce::String hertz (double);
juce::String note (double hz, double a4 = 440);
float across (double hz, float w, double low = 20, double high = 22000);
double hertzAt (float x, float w, double low = 20, double high = 22000);
juce::PixelARGB heat (int palette, float v);
juce::Colour rainbow (double hz);
juce::PixelARGB rainbow (double hz, float v);
void grid (juce::Graphics&, float w, float h, double low = 20, double high = 22000);
}
}
