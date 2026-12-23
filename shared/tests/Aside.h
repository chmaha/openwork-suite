#pragma once
#include "Store.h"

struct Aside
{
    Aside() : place (juce::File::createTempFile ("openwork-settings")) { store::root() = place; }
    ~Aside() { place.deleteRecursively(); }
    juce::File place;
};
