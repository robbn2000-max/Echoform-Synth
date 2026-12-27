#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include "Params.h"
#include "DspCommon.h"
#include <vector>

namespace ef
{
struct ModState
{
    float bend = 0;        // -1..1
    float wheel = 0;       // 0..1
    float pressure = 0;    // 0..1
    double bpm = 120.0;
};

class SynthVoice
{
public:
    void prepare (double sampleRate);
    void start (int note, float velocity, float startPitch, bool retrigger, uint32_t seed);
    void glideTo (int note) { this->note = note; targetPitch = (float) note; }
    void release() { amp.noteOff(); mod.noteOff(); held = false; }
    void kill() { amp.reset(); mod.reset(); active = false; }
    bool isActive() const { return active; }

    // adds output into outL/outR[0..n); outR == nullptr renders a mono fold-down into outL
    void render (float* outL, float* outR, int n, const SynthParams& p, const ModState& m);

    int note = 60;
    bool held = false, sustained = false;
    uint64_t age = 0;
    float currentPitch = 60;

private:
    float renderWave (float t, float dt, float wave) const;

    double sr = 44100.0;
    bool active = false;
    float targetPitch = 60, velocity = 1;
    double phaseA = 0, phaseB = 0, phaseSub = 0;
    static constexpr int maxUnison = 7;
    double phaseU[maxUnison] {};
    float lfoPhase = 0, lfoValue = 0, lfoSh = 0, lfoTime = 0;
    float driftValue = 0, driftTarget = 0;
    float dropT = 0;                         // time since the note started (pitch drop)
    int burstPos = 0;                        // samples since the note started (hit series)
    int ctrlCounter = 0;
    float incA = 0, incB = 0, incSub = 0;
    Adsr amp, mod;
    Svf f1, f2, f1R, f2R;
    FastRandom rng;
    float lastB = 0;
    int levelA = 0, levelB = 0;
};

class SynthEngine
{
public:
    static constexpr int maxVoices = 16;
    void prepare (double sampleRate);
    void setParams (const SynthParams& p) { params = p; }
    void handleMidi (const juce::MidiMessage& m);
    void render (juce::AudioBuffer<float>& buffer, int start, int num);
    void allNotesOff();
    ModState mod;
    int activeVoiceCount() const;

    // Offline render of a single note (used by the sound matcher)
    static void renderNote (const SynthParams& p, int note, float velocity, int holdSamples,
                            int totalSamples, double sampleRate, float* out);

private:
    void noteOn (int note, float vel);
    void noteOff (int note);
    SynthVoice* findVoiceFor (int note);

    SynthParams params;
    SynthVoice voices[maxVoices];
    std::vector<int> heldNotes;
    double sr = 44100.0;
    uint64_t ageCounter = 0;
    float lastPitch = -1;
    bool sustainPedal = false;
    std::vector<float> scratch, scratchR;
    juce::SmoothedValue<float> gain;
    uint32_t seedCounter = 1;
};
} // namespace ef
