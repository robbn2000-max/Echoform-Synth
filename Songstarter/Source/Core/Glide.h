#pragma once
#include "Sculptor.h"

namespace st
{
// One voice at a time (basses, melodies): the pitch is followed without a gap, glides and bends included. The recording is then read on a
// time axis on which that pitch stands still, so every period lines up with its neighbour and each overtone can be measured exactly,
// up to the top of the spectrum. What comes out is a wavetable per half period: with the overtones of the recording it is the recording.
struct GlideTrack
{
    double hop = 0.005; std::vector<float> f0;       // Hz every hop seconds
    float sure = 0;                                  // 0..1: how much of the sound has this one pitch
    int glides = 0;                                  // how often one held note slides into the next
};
GlideTrack trackGlide (const Buffer&, double sr, bool loop, const std::atomic<bool>* cancel = nullptr);

// false: this is not one voice, use the general way
bool sculptGlide (const Buffer& in, double sr, const SculptParams&, bool loop, const std::vector<double>& strokes, Buffer& out, const std::atomic<bool>* cancel = nullptr);
} // namespace st
