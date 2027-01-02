#pragma once
#include "Model.h"

namespace st
{
// New rhythms for a drum recording, played with its own strokes: kicks in other places, other hi-hats, ghost notes, fills. Strokes that are
// added lie on top of the recording, which runs on beneath them, so nothing sounds chopped. Starts from the recording every time.
struct RhythmStyle { const char* name; int lane; };      // lane: 0 kick, 1 snare, 2 hi-hat, 3 any
const std::vector<RhythmStyle>& rhythmStyles();
bool rhythmFits (const Source&, Role, int style);
Pattern newRhythm (const Source&, Role, int style, float amount, juce::Random&);

// One idea that can be made calmer or denser. The same seed gives the same idea, so turning the density only adds or takes away strokes.
struct Groove { juce::int64 seed = 0; float density = 0.4f; int lanes = 7; };      // density 0.5: about as many strokes as the recording; lanes: bit 0 kick, 1 snare, 2 hi-hat may change
Pattern grooveOf (const Source&, Role, const Groove&);
} // namespace st
