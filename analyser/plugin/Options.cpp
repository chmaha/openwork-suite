#include "Options.h"
#include "Sight.h"

namespace openwork::analyser
{
const char* const titles[modules] { "Loudness", "True Peak", "K-Meter", "VU Meter", "Needle Meter", "Bit Meter", "Spectrum", "Spectrogram", "Tuner", "Stereo Phase Scope", "Correlation Meter", "Mix Check", "Multiband Correlation", "Phase/Frequency Wheel", "Stereo/Frequency Scope", "Oscilloscope", "Sight for Sore Ears" };

static std::vector<Option::Item> list (std::initializer_list<const char*> names)
{
    std::vector<Option::Item> v;
    for (const auto* n : names) v.push_back ({ n, (int) v.size() });
    return v;
}

static std::vector<Option::Item> numbers (std::initializer_list<int> values, const juce::String& unit, double over = 1)
{
    std::vector<Option::Item> v;
    for (int n : values) v.push_back ({ juce::String (n / over).replace ("-", juce::String::charToString (0x2212)) + unit, n });
    return v;
}

static std::vector<Option::Item> span (int from, int to, const juce::String& unit)
{
    std::vector<Option::Item> v;
    for (int n = from; n <= to; ++n) v.push_back ({ juce::String (n).replace ("-", juce::String::charToString (0x2212)) + unit, n });
    return v;
}

static std::vector<Option::Item> notes()
{
    std::vector<Option::Item> v;
    for (int n = 21; n <= 108; ++n) v.push_back ({ juce::MidiMessage::getMidiNoteName (n, true, true, 4), n });
    return v;
}

static std::array<Option, settings> build()
{
    std::array<Option, settings> t;
    const auto sides = list ({ "Left and right together", "Left", "Right", "Middle", "Sides" });
    const auto octaves = numbers ({ 1, 3, 6, 12, 24 }, "");
    std::vector<Option::Item> bands { { "Every line", 0 } };
    for (const auto& o : octaves) bands.push_back ({ o.value == 1 ? juce::String ("Octaves") : "1/" + o.name + " octave", o.value });
    const std::vector<Option::Item> sizes { { "256, quickest", 256 }, { "512", 512 }, { "1024", 1024 }, { "2048", 2048 }, { "4096", 4096 }, { "8192", 8192 }, { "16384, exact in pitch", 16384 } };
    std::vector<Option::Item> gains { { "Automatic", 99 } };
    for (int g : { 0, 10, 20, 30, 40 }) gains.push_back ({ juce::String (g) + " dB", g });
    const auto glows = list ({ "Short", "Medium", "Long" });

    t[loudView] = { loud, "loud_view", "Show", { { "Moving graph", 1 }, { "Radar", 0 }, { "How often", 2 } }, 1 };
    t[loudTime] = { loud, "loud_time", "Time shown", numbers ({ 30, 60, 120, 240, 300, 600 }, " s"), 120 };
    t[loudSource] = { loud, "loud_source", "Picture follows", list ({ "Short-term", "Momentary" }), 0 };
    t[loudUnit] = { loud, "loud_unit", "Numbers in", list ({ "LUFS", "LU, distance from the reference" }), 0 };
    t[loudGoal] = { loud, "loud_goal", "Reference", numbers ({ -9, -12, -14, -16, -18, -20, -23, -24, -27 }, " LUFS"), -23 };
    t[loudWide] = { loud, "loud_wide", "Scale", list ({ "Narrow, 9 LU above the reference", "Wide, 18 LU above the reference" }), 1 };
    t[loudMost] = { loud, "loud_most", "Highest values and peaks", {}, 1 };
    t[loudLive] = { loud, "loud_live", "Dynamics, peak over loudness", {}, 1 };
    t[trueTop] = { truePeak, "true_top", "Limit", numbers ({ 0, -1, -2, -3, -6 }, " dB"), -1 };
    t[kScale] = { kMeter, "k_scale", "Scale", list ({ "K-12", "K-14", "K-20" }), 1 };
    t[kEvery] = { kMeter, "k_every", "Numbers", {}, 1 };
    t[vuZero] = { vu, "vu_zero", "0 VU at", span (-24, -6, " dBFS"), -18 };
    t[vuRise] = { vu, "vu_rise", "Needle rises", { { "Standard, 300 ms", 100 }, { "Twice as fast", 200 }, { "Half as fast", 50 }, { "A quarter as fast", 25 } }, 100 };
    t[vuFall] = { vu, "vu_fall", "Needle falls", { { "Standard, 300 ms", 100 }, { "Twice as fast", 200 }, { "Half as fast", 50 }, { "A quarter as fast", 25 } }, 100 };
    t[vuOne] = { vu, "vu_one", "Mono, one needle", {}, 0 };
    t[vuDark] = { vu, "vu_dark", "Dark scale", {}, 0 };
    t[needleStyle] = { needle, "needle_style", "Style", list ({ "BBC PPM", "EBU PPM", "DIN PPM", "Nordic PPM", "BBC M/S" }), 0 };
    t[needleTest] = { needle, "needle_test", "Reference level (TEST, 4 on the BBC scale, " + juce::String::charToString (0x2212) + "9 on the DIN scale)", span (-30, 0, " dBFS"), -18 };
    t[needleSide] = { needle, "needle_side", "Sides 20 dB louder (BBC M/S)", {}, 0 };
    t[needleOne] = { needle, "needle_one", "Both needles on one scale", {}, 0 };
    t[bitWhen] = { bits, "bit_when", "Show", list ({ "Now", "Since Restart" }), 0 };
    t[bitSide] = { bits, "bit_side", "Listen to", list ({ "Both", "Left", "Right" }), 0 };
    t[bitMore] = { bits, "bit_more", "More numbers", {}, 0 };
    t[specSide] = { spectrum, "spec_side", "Show", list ({ "Left and right together", "Left, and right as a line", "Middle, and sides as a line", "Left", "Right", "Middle", "Sides" }), 0 };
    t[specApart] = { spectrum, "spec_apart", "Difference between the two", {}, 0 };
    t[specSize] = { spectrum, "spec_size", "Size", numbers ({ 1024, 2048, 4096, 8192, 16384 }, ""), 8192 };
    t[specShape] = { spectrum, "spec_shape", "Window", list ({ "Hann", "Blackman-Harris", "Flat top" }), 0 };
    t[specSlope] = { spectrum, "spec_slope", "Slope", numbers ({ 0, 30, 45, 60 }, " dB/oct", 10), 45 };
    t[specHold] = { spectrum, "spec_hold", "Peaks", list ({ "Off", "Fall slowly", "Hold" }), 1 };
    t[specFall] = { spectrum, "spec_fall", "Movement", list ({ "Fast", "Medium", "Slow", "Very slow" }), 1 };
    t[specRange] = { spectrum, "spec_range", "Range", numbers ({ 48, 72, 90, 120 }, " dB"), 90 };
    t[specMean] = { spectrum, "spec_mean", "Average since Restart", {}, 0 };
    t[specDiffer] = { spectrum, "spec_differ", "Difference from the kept one", {}, 1 };
    t[specMatch] = { spectrum, "spec_match", "Kept one at the same level", {}, 1 };
    t[gramLook] = { spectrogram, "gram_look", "Show", list ({ "Scroll", "Waterfall" }), 0 };
    t[gramWay] = { spectrogram, "gram_way", "Direction", list ({ "Left to right", "Bottom to top", "Top to bottom" }), 0 };
    t[gramZoom] = { spectrogram, "gram_zoom", "Frequencies", list ({ "All", "Bass, 20 to 300 Hz", "Middle, 200 Hz to 4 kHz", "Highs, 2 to 22 kHz" }), 0 };
    t[gramTime] = { spectrogram, "gram_time", "Time shown", numbers ({ 3, 6, 12, 24, 60 }, " s"), 12 };
    t[gramColour] = { spectrogram, "gram_colour", "Colours", list ({ "Openwork", "Fire", "Ice", "Green", "Grey", "By frequency, red lows to blue highs" }), 0 };
    t[gramRange] = { spectrogram, "gram_range", "Range", numbers ({ 48, 72, 96, 120 }, " dB"), 72 };
    t[gramSize] = { spectrogram, "gram_size", "Size", { { "1024, exact in time", 1024 }, { "2048", 2048 }, { "4096", 4096 }, { "8192, exact in pitch", 8192 } }, 4096 };
    t[gramSide] = { spectrogram, "gram_side", "Listen to", sides, 0 };
    t[tuneWay] = { tuner, "tune_way", "Compare with", list ({ "Nearest note", "One note", "One frequency" }), 0 };
    t[tuneA] = { tuner, "tune_a", "Tuning of A", numbers ({ 41500, 43000, 43200, 43500, 43800, 43900, 44000, 44100, 44200, 44300, 44400, 44600, 46600 }, " Hz", 100), 44000, 220, 880, " Hz" };
    t[tuneNote] = { tuner, "tune_note", "The note", notes(), 69 };
    t[tuneHz] = { tuner, "tune_hz", "The frequency", numbers ({ 5000, 6000, 10000, 12000, 44000, 100000 }, " Hz", 100), 10000, 25, 5000, " Hz" };
    t[tuneSide] = { tuner, "tune_side", "Listen to", sides, 0 };
    t[gonioZoom] = { gonio, "gonio_zoom", "Zoom", { { "Automatic", 0 }, { "1", 1 }, { "2", 2 }, { "4", 4 }, { "8", 8 } }, 0 };
    t[gonioDots] = { gonio, "gonio_dots", "Draw", list ({ "Lines", "Dots" }), 0 };
    t[gonioColour] = { gonio, "gonio_colour", "Colour", list ({ "Violet", "Blue", "Cyan", "Green", "Amber", "Orange", "Red", "White" }), 0 };
    t[gonioGlow] = { gonio, "gonio_glow", "Afterglow", glows, 1 };
    t[phaseTime] = { phase, "phase_time", "Average over", numbers ({ 50, 100, 300, 500, 1000, 2000, 3000 }, " ms"), 300 };
    t[phaseLow] = { phase, "phase_low", "Listen to", list ({ "All frequencies", "Below 2 kHz, steadier" }), 0 };
    t[phaseWorst] = { phase, "phase_worst", "Mark the lowest since Restart", {}, 1 };
    t[checkTime] = { mixCheck, "check_time", "Average over", { { "0.3 s", 300 }, { "1 s", 1000 }, { "3 s", 3000 }, { "10 s", 10000 } }, 3000 };
    t[checkLimit] = { mixCheck, "check_limit", "Count peaks over", numbers ({ 0, -1, -2, -3 }, " dBTP"), 0 };
    t[corrBands] = { correlation, "corr_bands", "Bands", numbers ({ 4, 8, 16, 24, 32, 48, 64 }, ""), 32 };
    t[corrTime] = { correlation, "corr_time", "Average over", numbers ({ 50, 100, 250, 500, 1000, 2000, 3000 }, " ms"), 1000 };
    t[corrNarrow] = { correlation, "corr_narrow", "Bands are", { { "Side by side", 10 }, { "Narrower", 20 }, { "Wide", 5 } }, 10 };
    t[wheelBands] = { wheel, "wheel_bands", "Bands", bands, 0 };
    t[wheelGlow] = { wheel, "wheel_glow", "Afterglow", glows, 1 };
    t[wheelRange] = { wheel, "wheel_range", "Range", numbers ({ 36, 60, 90 }, " dB"), 60 };
    t[wheelEven] = { wheel, "wheel_even", "Louder highs, like the spectrum", {}, 0 };
    t[wheelSize] = { wheel, "wheel_size", "Size", sizes, 1024 };
    t[wheelGain] = { wheel, "wheel_gain", "Gain", gains, 20 };
    t[fieldLook] = { field, "field_look", "Draw", list ({ "Bars", "Cloud" }), 1 };
    t[fieldColour] = { field, "field_colour", "Colours", list ({ "Blue for quiet, red for loud", "By side", "Openwork", "Fire", "Ice", "Green", "Grey" }), 0 };
    t[fieldBands] = { field, "field_bands", "Bands", bands, 0 };
    t[fieldGlow] = { field, "field_glow", "Afterglow", glows, 1 };
    t[fieldRange] = { field, "field_range", "Range", numbers ({ 40, 60, 80, 100 }, " dB"), 80 };
    t[fieldEven] = { field, "field_even", "Louder highs, like the spectrum", {}, 0 };
    t[fieldSize] = { field, "field_size", "Size", sizes, 1024 };
    t[oscView] = { scope, "osc_view", "Show", list ({ "Left and right on one line", "One below the other", "XY, left across and right up" }), 0 };
    t[oscTime] = { scope, "osc_time", "Time across", numbers ({ 1, 2, 5, 10, 20, 50, 100 }, " ms"), 20 };
    t[oscScale] = { scope, "osc_scale", "Zoom", { { "Automatic", 0 }, { "1", 1 }, { "2", 2 }, { "4", 4 }, { "8", 8 }, { "16", 16 } }, 0 };
    t[oscSync] = { scope, "osc_sync", "Hold still on a rising wave", {}, 1 };
    t[oscHold] = { scope, "osc_hold", "Hold the picture", {}, 0 };
    t[sightScene] = { sight, "sight_scene", "Scene", {}, 0 };
    t[sightPalette] = { sight, "sight_palette", "Colours", {}, 0 };
    for (int i = 0; i < (int) Sight::scenes.size(); ++i)
    {
        const int k = i == 2 ? 16 : i == 16 ? 2 : i;
        t[sightScene].items.push_back ({ Sight::scenes[(size_t) k], k });
    }
    for (const auto* s : Sight::palettes) t[sightPalette].items.push_back ({ s, (int) t[sightPalette].items.size() });
    const std::vector<Option::Item> steps { { "Very low", 0 }, { "Low", 25 }, { "Normal", 50 }, { "High", 75 }, { "Very high", 100 } };
    t[sightGain] = { sight, "sight_gain", "Sensitivity", steps, 50 };
    t[sightSpeed] = { sight, "sight_speed", "Speed", steps, 50 };
    t[sightFine] = { sight, "sight_fine", "Detail", list ({ "Low", "Medium", "High", "Ultra" }), 1 };
    t[sightLook] = { sight, "sight_look", "Live Score look", list ({ "Smoke", "Paint" }), 0 };
    t[sightNames] = { sight, "sight_names", "Name the scene when it starts", {}, 1 };
    t[sightChange] = { sight, "sight_change", "Next scene by itself", { { "Never", 0 }, { "Every 30 s", 30 }, { "Every minute", 60 }, { "Every 3 minutes", 180 } }, 0 };
    return t;
}

const std::array<Option, settings>& options()
{
    static const auto t = build();
    return t;
}
}
