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
    void prepareStrings();                   // memory for the "Saite" oscillators (once, not while playing)
    void start (int note, float velocity, float startPitch, bool retrigger, uint32_t seed);
    void fadeOut (float ms) { fading = std::exp (-1.0f / (0.001f * ms * (float) sr)); held = false; }   // gone quickly, without a click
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
    int burstGap = 1, burstLen = 0; bool burstNew = true;   // fixed at the note start, a series cannot restart in a held note
    int burstPos = 0;                        // samples since the note started (hit series)
    int ctrlCounter = 0;
    float incA = 0, incB = 0, incSub = 0;
    float syncCapA = 1, syncCapB = 1;       // highest sync amount that keeps the slave below Nyquist
    // control-rate values live across render calls and glide to their next value sample by sample:
    // a block boundary or a MIDI event in the middle of a note must not leave a mark in the sound
    struct Ramp
    {
        float v = 0, inc = 0;
        void to (float target, int steps, bool snap) { if (snap) { v = target; inc = 0; } else inc = (target - v) / (float) steps; }
        inline float next() { const float x = v; v += inc; return x; }
    };
    // FM, warping and drive create partials far above the audible range. Those stages run at four times the rate
    // and are filtered before they come back down, otherwise the surplus folds into the sound as inharmonic grit.
    struct Decimator
    {
        static constexpr int taps = 64;
        float hist[2 * taps] {}; int pos = 0;
        void clear() { std::fill (std::begin (hist), std::end (hist), 0.0f); pos = 0; }
        inline void push (float x) { hist[pos] = hist[pos + taps] = x; if (++pos == taps) pos = 0; }
        float read() const;
    };
    // Knob values themselves glide for a few milliseconds, so that automation, MIDI controllers and the wheel do
    // not step from block to block. At a note start they are exact, a static sound is not changed.
    struct Soft
    {
        float a = 0, v = 0;                  // two stages: neither the value nor its slope jumps
        float to (float target, float coef, bool snap) { if (snap) a = v = target; else { a += (target - a) * coef; v += (a - v) * coef; } return v; }
    };
    Soft kWaveA, kWaveB, kFm, kMix, kVib, kWheel, kBend, kFineA, kFineB, kWarpA, kWarpB, kNoiseA, kNoiseB, kSub, kDrive, kCut, kReso, kFltEnv, kTrem, kFade, kDetune, kVel;
    Ramp waveBR, warpAR, warpBR, noiseAR, noiseBR, subR, driveR;
    Decimator decL, decR;
    int over = 1;                            // 1 or 4, decided when a note starts
    Ramp waveR, mixR, fmR, tremR, velR;
    float uRatio[maxUnison] {}; float detuneShown = -1; int unisonShown = 0;
    bool fresh = true;                       // no control tick since the voice started from silence
    float lfoSmooth = 0;
    float dcL = 0, dcR = 0;                  // DC blocker (FM and asymmetric tables carry an offset)
    float drvPrevL = 0, drvPrevR = 0;        // last drive input (antiderivative anti-aliasing)
    // plucked string: a delay line as long as one period with losses in the loop, picked with a short burst of noise.
    // Two per oscillator, so that a doubled guitar (Unison > 1) really is played twice.
    struct StringLine
    {
        std::vector<float> b; int w = 0, burst = 0, wait = 0; float lp = 0, ex = 0, ex2 = 0, click = 0; FastRandom rng;
        void pluck (uint32_t seed, int delay) { std::fill (b.begin(), b.end(), 0.0f); w = 0; lp = ex = ex2 = 0; click = 1; burst = -1; wait = delay; rng.seed (seed); }
        inline float at (int d) const { return b[(size_t) ((w - d) & ((int) b.size() - 1))]; }
        inline float read (float d) const { const int k = (int) d; const float f = d - (float) k; return at (k) + (at (k + 1) - at (k)) * f; }
        float tick (float period, float loss, float a, float exCoef, float level, float pick, float pickup, float clickAmt);
    };
    StringLine str[2][2]; bool plucked = false; float strPeriod[2][2] {}, strLoss[2] { 1, 1 }, strDamp[2] {}, strEx[2] { 0.5f, 0.5f }, strPick[2] {}, strPickup[2] {}, strLevel[2] {};
    float fading = 0, fadeGain = 1;          // fast fade-out in progress when fading > 0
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
    void fadeAll (float ms) { heldNotes.clear(); sustainPedal = false; for (auto& v : voices) if (v.isActive()) v.fadeOut (ms); }
    void killAll() { allNotesOff(); for (auto& v : voices) v.kill(); }     // silent at once (after a fade by the caller)
    ModState mod;
    int activeVoiceCount() const;
    bool isIdle() const { for (auto& v : voices) if (v.isActive()) return false; return true; }
    void settle();                                         // while idle: levels jump instead of gliding into the next note
    void restart() { seedCounter = 1; if (isIdle()) lastPitch = -1; }     // playback starts: same random phases, no glide from an old song position

    // Offline render of a single note (used by the sound matcher)
    static void renderNote (const SynthParams& p, int note, float velocity, int holdSamples,
                            int totalSamples, double sampleRate, float* out);

private:
    void noteOn (int note, float vel);
    void noteOff (int note);
    SynthVoice* findVoiceFor (int note);

    ChannelGate gate;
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
