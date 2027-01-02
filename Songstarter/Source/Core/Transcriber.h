#pragma once
#include "Common.h"

namespace st
{
struct Note { double start = 0, end = 0; int pitch = 60; float velocity = 0.8f; };     // seconds (or beats, where noted)

// Audio to MIDI. Polyphonic transcription with Spotify's Basic Pitch network (Apache 2.0); the network is computed here,
// without a machine-learning library, from the weights in Resources/basicpitch.bin.
class Transcriber
{
public:
    struct Options { float onset = 0.5f, frame = 0.3f; double minSeconds = 0.06; bool mono = false, loop = false; int lowest = 21, highest = 108; };
    struct Activations { int frames = 0; std::vector<float> note, onset, contour; std::vector<double> time; };   // 88, 88, 264 per frame

    static Activations analyse (const std::vector<float>& mono, double sr, const std::function<bool (float)>& progress = {});
    static std::vector<Note> notes (const Activations&, const Options&);
    static std::vector<Note> transcribe (const Buffer&, double sr, const Options&, const std::function<bool (float)>& progress = {});
    static constexpr double rate = 22050.0;
    static constexpr int window = 43844, framesPerWindow = 172, hop = 256;
    static void runWindow (const float* audio, float* note88, float* onset88, float* contour264);      // one window, for tests
};
} // namespace st
