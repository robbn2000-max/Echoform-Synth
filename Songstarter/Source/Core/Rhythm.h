#pragma once
#include "Model.h"

namespace st
{
// New rhythms for a drum recording, played with its own strokes: kicks in other places, other hi-hats, ghost notes, fills. Strokes that are
// added lie on top of the recording, which runs on beneath them, so nothing sounds chopped. Starts from the recording every time.
struct RhythmStyle { const char* name; int lane; };      // lane: 0 kick, 1 snare, 2 hi-hat, 3 any
const std::vector<RhythmStyle>& rhythmStyles();
bool rhythmFits (const Source&, Role, int style);
Pattern newRhythm (const Source&, Role, int style, float amount, juce::Random&);      // style -1: several at once, different every time
} // namespace st
