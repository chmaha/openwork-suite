#pragma once
#include "Canvas.h"
#include "Pane.h"

// Sight for Sore Ears by chmaha, first written as a JSFX plugin. GPL 3

namespace openwork::analyser
{
struct Sight
{
    static constexpr std::array<const char*, 25> scenes { "Plasma", "Lava Lamp", "Nebula", "Kaleidoscope", "Tunnel", "Starfield", "Ridgelines", "Aurora", "Fireworks", "Silk", "Phosphor", "Stained Glass", "Julia", "Cymatics", "Skyline", "Chroma Wheel", "Live Score", "Constellations", "Bloom", "Digital Rain", "Slime", "Galaxy", "Synthwave", "Plasma Globe", "Harmonograph" };
    static constexpr std::array<const char*, 12> palettes { "Neon", "Sunset", "Ocean", "Acid", "Ember", "Aurora", "Candy", "Forest", "Moonlight", "Vaporwave", "Gold", "Electric" };
};

// What the scenes know about the music

class Ears
{
public:
    void listen (const Sound&, double passed, float sensitive, float speedy, bool pitches);
    float band (float m) const { return between (bands, m); }
    float fine (float m) const { return between (thin, m); }
    int loudest() const { return (int) (std::max_element (bands.begin(), bands.end()) - bands.begin()); }

    static constexpr int notes = 88, lowest = 21;
    std::array<float, 16> bands {}, soft {};
    std::array<float, 64> thin {};
    std::array<float, notes> keys {};
    std::array<float, 12> chroma {};
    float dt = 0.016f, sens = 0.5f, speed = 0.5f;
    double now = 100;
    float bass = 0, lowMid = 0, highMid = 0, treble = 0, mid = 0, loud = 0, centre = 0.4f, width = 0;
    float kick = 0, snap = 0;
    struct Hits { double at = -1000; int count = 0; float strength = 0; } kicks, snaps, onsets;
    bool calm = true;
    float slowBass = 0, slowMid = 0, slowTreble = 0, slowLoud = 0, slowKick = 0, energy = 0;
    float bright = 0, slowBright = 0, richBright = 0, flash = 0, slowFlash = 0;
    float time = 0, road = 0, even = 0, hue = 0, colour = 0, turn = 0, steer = 0, climb = 0;
    int note = 60;
    float height = 0.4f;

private:
    template <size_t N> static float between (const std::array<float, N>& v, float m)
    {
        const float p = juce::jlimit (0.0f, 1.0f, m) * ((float) N - 1.001f);
        const auto i = (size_t) p;
        return v[i] + (v[i + 1] - v[i]) * (p - (float) i);
    }
    void move();
    void pitch (const Sound&);
    void set (double rate);
    void chase (float& v, float to, float seconds) const { v += (to - v) * (1 - std::exp (-dt / seconds)); }
    void glide (float& v, float& between, float to, float seconds) const { chase (between, to, seconds); chase (v, between, seconds); }
    double rate = 0;
    int size = 2048, deep = 8192;
    openwork::Fft fft, large;
    std::vector<double> window, wide;
    std::vector<Complex> work;
    std::array<int, 17> edges {};
    std::array<int, 65> thinEdges {};
    std::array<int, notes + 1> keyEdges {};
    std::array<float, 16> top {}, average {}, before {}, softBefore {};
    float bassAverage = -100, highAverage = -100, flow = 0, flowSpread = 1, reference = -50, thinTop = 0.35f;
    std::array<float, 10> half {};
    float centreAverage = 0.4f;
    int candidate = 60;
    double candidateAt = 0;
};

std::unique_ptr<Pane> sightPane (AnalyserProcessor&);
}
