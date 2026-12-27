#pragma once
#include <functional>
#include <atomic>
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

    // Band-limited copies for playing the sample faster than recorded (transposed up, or recorded at a higher rate):
    // level k runs at 2^(-k/2) of the original rate and holds nothing above 90 % of its own Nyquist, so reading it at
    // most at its own speed cannot fold partials back. Built once when the sample is loaded.
    static constexpr int maxMips = 8;                    // half-octave steps: up to four octaves
    std::vector<juce::AudioBuffer<float>> mips;
    std::atomic<bool> mipsReady { false };               // built in the background; until then the original is read
    // compressed copy for projects and presets, made once: hosts ask for the state on every (auto-)save
    juce::CriticalSection flacLock; juce::MemoryBlock flac;
    void buildMips (const std::function<bool()>& shouldStop = {});
    // the copy to read for a playback speed (samples of the original per output sample) and its position scale
    inline int mipFor (double inc) const
    {
        if (inc <= 1.0001 || ! mipsReady.load (std::memory_order_acquire) || mips.empty()) return 0;
        return std::min ((int) mips.size(), (int) std::ceil (2.0 * std::log2 (inc) - 1.0e-6));
    }
    static inline double mipScale (int level) { return std::exp2 (-0.5 * level); }
    inline const float* mipData (int level, int ch) const { return level == 0 ? audio.getReadPointer (ch) : mips[(size_t) level - 1].getReadPointer (ch); }
    inline int mipLength (int level) const { return level == 0 ? audio.getNumSamples() : mips[(size_t) level - 1].getNumSamples(); }
};

class SamplerVoice
{
public:
    void prepare (double sampleRate);
    void start (int note, float vel, const SamplerParams& p, const SampleData& s, uint32_t seed);
    void release() { amp.noteOff(); held = false; }
    void quickFade (float ms) { fading = std::exp (-1.0f / (0.001f * ms * (float) sr)); held = false; }
    void kill() { amp.reset(); active = false; }
    bool isActive() const { return active; }
    void render (float* l, float* r, int n, const SamplerParams& p, const SampleData& s);
    float displayPosition() const { return displayPos.load(); }

    int note = 60; bool held = false, sustained = false; uint64_t age = 0;

private:
    // loop region in use; new loop points take over at the next pass through the loop (no jumps while automating)
    int loopA = 0, loopB = 0; bool loopLatched = false;
    struct Grain { bool on = false; double pos = 0, inc = 1; int age = 0, len = 1, mip = 0; float panL = 1, panR = 1; };
    void spawnGrain (const SamplerParams& p, const SampleData& s, double ratio, int s0, int s1);

    double sr = 44100.0, pos = 0, scanOffset = 0;
    bool active = false, finished = false;
    float velocity = 1, holdL = 0, holdR = 0, fadeOut = 1;
    int holdCounter = 0, untilNextGrain = 0;
    float crushSm = -1.0f, fading = 0, fadeGain = 1;
    Adsr amp;
    Svf fl, fr;
    FastRandom rng;
    static constexpr int maxGrains = 48;
    Grain grains[maxGrains];
    std::atomic<float> displayPos { -1.0f };
};

class DrumEngine;

class SamplerEngine
{
public:
    static constexpr int maxVoices = 16;
    SamplerEngine(); ~SamplerEngine();
    DrumEngine& pads() { return *kit; }
    const DrumEngine& pads() const { return *kit; }
    void fadeAll (float ms);
    void prepare (double sampleRate);
    void setParams (const SamplerParams& p) { params = p; }
    void setSample (SampleData::Ptr s);              // call from audio thread only (via processor swap)
    void handleMidi (const juce::MidiMessage& m);
    void render (juce::AudioBuffer<float>& buffer, int start, int num);
    void allNotesOff();
    void killAll();                                                        // silent at once (after a fade by the caller)
    bool isIdle() const;
    void settle();
    void restart() { seed = 7; }
    // positions (0..1) of active voices, for the UI
    void getPlayPositions (juce::Array<float>& out) const;

private:
    void targetGains (float& l, float& r) const;
    std::unique_ptr<DrumEngine> kit;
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
