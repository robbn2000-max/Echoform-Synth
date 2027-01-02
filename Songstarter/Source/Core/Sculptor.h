#pragma once
#include "Transcriber.h"

namespace st
{
// Changes the character of sustained material from the inside. The recording is taken apart into tone, noise and attack; the tone can be
// handed over step by step to oscillators that play the notes found in the recording, with its loudness, tuning and movement.
// With everything at zero the recording comes back untouched.
struct SculptParams
{
    float rebuild = 0;          // 0 = recording ... 1 = oscillators
    int wave = 2;               // see waves()
    float character = 0.5f;     // 0 = the pure waveform ... 1 = the overtones of the recording
    int octave = 0;             // of the oscillators
    float unison = 0;           // detuned copies, stereo
    float sub = 0;              // sine one octave below the lowest note
    float bright = 0;           // -1..1
    float body = 0;             // resonances in semitones, pitch stays
    float noise = 0;            // -1..1: less or more of breath, bow, crackle
    float attack = 0;           // -1..1
    float smear = 0;            // 0..1: notes run into each other, up to a standing sound
    bool neutral() const { return rebuild < 0.001f && std::abs (bright) < 0.001f && std::abs (body) < 0.01f && std::abs (noise) < 0.001f && std::abs (attack) < 0.001f && smear < 0.001f && sub < 0.001f; }
    bool needsNotes() const { return rebuild >= 0.001f || sub >= 0.001f; }
    static juce::StringArray waves();
    bool operator== (const SculptParams& o) const { return rebuild == o.rebuild && wave == o.wave && character == o.character && octave == o.octave && unison == o.unison && sub == o.sub && bright == o.bright && body == o.body && noise == o.noise && attack == o.attack && smear == o.smear; }
};
// notes in seconds; loop: the end runs into the beginning
Buffer sculpt (const Buffer& in, double sr, const std::vector<Note>& notes, const SculptParams&, bool loop, bool lowMaterial = false, const std::atomic<bool>* cancel = nullptr);
} // namespace st
