#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace ef
{
// Painted miniature for each sound world of the preset library. `t` is the time in seconds and `energy`
// (0..1) follows hover and output level, so the same painter serves the still and the moving picture.
namespace WorldArt
{
    juce::Colour accent (int world);                                                        // -1 = all worlds
    void paint (juce::Graphics&, juce::Rectangle<float> r, int world, float t, float energy);
}
}
