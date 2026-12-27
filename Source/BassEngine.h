#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include "Params.h"
#include "DspCommon.h"
#include "SamplerEngine.h"
#include "SynthEngine.h"

namespace ef
{
// per-sample (smoothed) values of the continuous bass controls, so automation glides instead of stepping
struct BassMod
{
    const float* lfo = nullptr; float* kickEnv = nullptr;   // kickEnv: how loud the kick is right now (a library bass ducks with it)
    const float *shape = nullptr, *drive = nullptr, *subShape = nullptr, *subLevel = nullptr, *smpLevel = nullptr,
                *cutoff = nullptr, *move = nullptr, *width = nullptr, *detune = nullptr;
};

class BassVoice
{
public:
    void prepare (double sampleRate) { sr = sampleRate; }
    void start (int note, float vel, float fromPitch, const BassParams& p, uint32_t seed);
    void glideTo (int n) { note = n; targetPitch = (float) n; }
    // A key let go before the offset has run out must still end the note: the envelope only starts after the offset,
    // so the release is kept and applied once the body has played for the same time the key was held.
    void release() { held = false; if (t <= delaySamples) { if (releaseAt < 0) releaseAt = t + delaySamples; } else amp.noteOff(); }
    void quickFade (float ms) { fading = std::exp (-1.0f / (0.001f * ms * (float) sr)); held = false; }
    void kill() { amp.reset(); active = false; kickActive = false; }
    bool isActive() const { return active; }
    void render (float* l, float* r, int n, const BassParams& p, const SampleData* kickSample, float* kickOutL, float* kickOutR, float bendSemis = 0,
                 const SampleData* bassSample = nullptr, const BassMod* mod = nullptr);

    int note = 36; bool held = false, sustained = false; uint64_t age = 0; float currentPitch = 36;

private:
    double sr = 44100.0;
    bool active = false, kickActive = false;
    float targetPitch = 36, velocity = 1;
    double ph[4] {}, subPh = 0, kickPh = 0, kickPos = 0, layerPh = 0, smpPos = 0;
    float fading = 0, fadeGain = 1;
    int t = 0, kickT = 0, delaySamples = 0, releaseAt = -1;
    float movePh = 0, crushHold = 0; int crushCount = 0;
    float distPrevL = 0, distPrevR = 0;      // last shaper input per side (antiderivative anti-aliasing)
    Adsr amp;
    Svf fl, fr;
    FastRandom rng;
};

class BassEngine
{
public:
    static constexpr int maxVoices = 8;
    void prepare (double sampleRate);
    void setParams (const BassParams& p) { params = p; if (p.lib) mapLibrary(); }
    // a bass from the library as sound source: the patch plays in a synth engine of its own, and the controls of the
    // Bass-Labor take the place of the matching ones in the patch
    void setLibraryPatch (const SynthParams& p) { libPatch = p; mapLibrary(); }
    void fadeAll (float ms) { held.clear(); sustainPedal = false; lib.fadeAll (ms); for (auto& v : voices) if (v.isActive()) v.quickFade (ms); }
    void setKickSample (SampleData::Ptr s) { for (auto& v : voices) v.kill(); kickSample = std::move (s); }
    void setBassSample (SampleData::Ptr s) { for (auto& v : voices) v.kill(); bassSample = std::move (s); }
    void handleMidi (const juce::MidiMessage& m);
    // kickOut: separate buffer for the kick (own output in the host); otherwise it is mixed into buffer
    void render (juce::AudioBuffer<float>& buffer, int start, int num, juce::AudioBuffer<float>* kickOut = nullptr);
    void allNotesOff();
    void killAll() { allNotesOff(); lib.killAll(); lateTail = 0; for (auto& v : voices) v.kill(); }     // silent at once (after a fade by the caller)
    int activeVoiceCount() const;
    bool isIdle() const { for (auto& v : voices) if (v.isActive()) return false; return lib.isIdle() && lateTail == 0 && std::abs (dcYL) + std::abs (dcYR) < 1.0e-6f; }
    void settle();                                          // while idle: controls jump instead of gliding into the next note
    void skip (int num);                                    // idle block: only the free-running wobble moves on
    void restart() { seed = 11; lib.restart(); if (isIdle()) lastPitch = -1; }
    // the tempo-synced wobble belongs to the bar, not to the moment playback was started
    void setTempo (double bpm) { params.bpm = bpm; }
    void syncToSong (double ppq);

    // Offline render of one note (for tests)
    static void renderNote (const BassParams& p, int note, int hold, int total, double sr, float* l, float* r, const SampleData* bassSample = nullptr);

private:
    double wobbleHz() const;
    void mapLibrary();
    SynthEngine lib; SynthParams libPatch, libNow; juce::AudioBuffer<float> libBuf; std::vector<float> lateL, lateR, kickEnv; int latePos = 0, lateTail = 0;
    float libHold[2] {}, libPrev[2] {}; int libCount[2] {};
    BassParams params;
    BassVoice voices[maxVoices];
    SampleData::Ptr kickSample, bassSample;
    std::vector<int> held;
    ChannelGate gate;
    double lfoPhase = 0;
    float compEnv = 0;
    float monoLpL = 0, monoLpR = 0, monoLpL2 = 0, monoLpR2 = 0;
    float dcXL = 0, dcXR = 0, dcYL = 0, dcYR = 0;
    double sr = 44100.0;
    uint64_t ageCounter = 0; uint32_t seed = 11;
    float lastPitch = -1, bend = 0; bool sustainPedal = false;
    juce::AudioBuffer<float> scratch;
    juce::SmoothedValue<float> gain, kickGain;
    enum { smShape, smDrive, smSubShape, smSubLevel, smSmpLevel, smMove, smWidth, smDetune, smComp, numSm };
    juce::SmoothedValue<float> sm[numSm];
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> smCutoff;
    bool smoothInit = false;
};
} // namespace ef
