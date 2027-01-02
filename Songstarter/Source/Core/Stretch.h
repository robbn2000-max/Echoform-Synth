#pragma once
#include "Common.h"

namespace st
{
// Tempo and pitch. Sustained material goes through Rubber Band's R3 engine; drums keep every stroke exactly as it was recorded and
// only the space between strokes is stretched.
struct StretchSpec
{
    double outSeconds = 0;                       // length of the result
    double outRate = 48000;
    float semitones = 0, formant = 0;            // formant: shift of the resonances in semitones, independent of the pitch
    bool keepFormants = false;                   // the resonances stay where they are when the pitch changes (voices, guitars)
    bool strokes = false;                        // drum mode
    bool varispeed = false;                      // drum mode: pitch like a record (shorter and higher)
    bool loop = true;                            // the end runs into the beginning without a seam
    std::vector<double> from, to;                // places that belong together (seconds before and after), rising: strokes, groove
};
Buffer stretch (const Buffer& in, double inRate, const StretchSpec&, const std::atomic<bool>* cancel = nullptr);

// Moves strokes towards a grid. times and result in seconds; strength 0..1; swing 0..1 delays every second step; grid: steps per quarter note
std::vector<double> groove (const std::vector<double>& times, double bpm, double lengthSeconds, float strength, float swing, int grid = 4);
} // namespace st
