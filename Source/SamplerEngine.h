#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include "Params.h"
#include "DspCommon.h"
#include <atomic>

namespace ef
{
struct SampleData : public juce::ReferenceCountedObject
{
    using Ptr = juce::ReferenceCountedObjectPtr<SampleData>;
    juce::AudioBuffer<float> audio;   // always 2 channels
    double sampleRate = 44100.0;
    juce::String name, path;
    int detectedRoot = 60;
    bool pitched = false;
};

class SamplerVoice
{
public:
    void prepare (double sampleRate);
    void start (int note, float vel, const SamplerParams& p, const SampleData& s, uint32_t seed);
    void release() { amp.noteOff(); held = false; }
    void kill() { amp.reset(); active = false; }
    bool isActive() const { return active; }
    void render (float* l, float* r, int n, const SamplerParams& p, const SampleData& s);
    float displayPosition() const { return displayPos.load(); }

    int note = 60; bool held = false, sustained = false; uint64_t age = 0;

private:
    // loop region in use; new loop points take over at the next pass through the loop (no jumps while automating)
    int loopA = 0, loopB = 0; bool loopLatched = false;
    struct Grain { bool on = false; double pos = 0, inc = 1; int age = 0, len = 1; float panL = 1, panR = 1; };
    void spawnGrain (const SamplerParams& p, const SampleData& s, double ratio, int s0, int s1);

    double sr = 44100.0, pos = 0, scanOffset = 0;
    bool active = false, finished = false;
    float velocity = 1, holdL = 0, holdR = 0, fadeOut = 1;
    int holdCounter = 0, untilNextGrain = 0;
    float crushSm = -1.0f;
    Adsr amp;
    Svf fl, fr;
    FastRandom rng;
    static constexpr int maxGrains = 48;
    Grain grains[maxGrains];
    std::atomic<float> displayPos { -1.0f };
};

class SamplerEngine
{
public:
    static constexpr int maxVoices = 16;
    void prepare (double sampleRate);
    void setParams (const SamplerParams& p) { params = p; }
    void setSample (SampleData::Ptr s);              // call from audio thread only (via processor swap)
    void handleMidi (const juce::MidiMessage& m);
    void render (juce::AudioBuffer<float>& buffer, int start, int num);
    void allNotesOff();
    void killAll() { allNotesOff(); for (auto& v : voices) v.kill(); }     // silent at once (after a fade by the caller)
    // positions (0..1) of active voices, for the UI
    void getPlayPositions (juce::Array<float>& out) const;

private:
    SamplerParams params;
    SampleData::Ptr sample;
    SamplerVoice voices[maxVoices];
    double sr = 44100.0;
    uint64_t ageCounter = 0; uint32_t seed = 7;
    bool sustainPedal = false;
    ChannelGate gate;
    juce::AudioBuffer<float> scratch;
    juce::SmoothedValue<float> gainL, gainR;
};
} // namespace ef
