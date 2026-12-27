#pragma once
#include "Plan.h"
#include <juce_core/juce_core.h>

namespace openwork::analyser
{
enum Set
{
    loudView, loudTime, loudSource, loudUnit, loudGoal, loudWide, loudMost, loudLive,
    trueTop, kScale, kEvery,
    vuZero, vuRise, vuFall, vuOne, vuDark,
    needleStyle, needleTest, needleSide, needleOne,
    bitWhen, bitSide, bitMore,
    specSide, specApart, specSize, specShape, specSlope, specHold, specFall, specRange, specMean, specDiffer, specMatch,
    gramLook, gramWay, gramZoom, gramTime, gramColour, gramRange, gramSize, gramSide,
    tuneWay, tuneA, tuneNote, tuneHz, tuneSide,
    gonioZoom, gonioDots, gonioColour, gonioGlow,
    phaseTime, phaseLow, phaseWorst,
    checkTime, checkLimit,
    corrBands, corrTime, corrNarrow,
    wheelBands, wheelGlow, wheelRange, wheelEven, wheelSize, wheelGain,
    fieldLook, fieldColour, fieldBands, fieldGlow, fieldRange, fieldEven, fieldSize,
    oscView, oscTime, oscScale, oscSync, oscHold,
    sightScene, sightPalette, sightGain, sightSpeed, sightFine, sightLook, sightNames, sightChange,
    settings
};

struct Option
{
    struct Item { juce::String name; int value; };
    Kind module = loud;
    const char* key = "";
    juce::String name;
    std::vector<Item> items;
    int start = 0;
    double low = 0, high = 0;
    juce::String unit;
    bool flag() const { return items.empty(); }
    bool typed() const { return high > low; }
};

const std::array<Option, settings>& options();
extern const char* const titles[modules];
}
