#pragma once
#include <juce_dsp/juce_dsp.h>
#include "Params.h"
#include "DspCommon.h"
#include "FxModules.h"

namespace ef
{
class FxChain
{
public:
    void prepare (double sampleRate, int blockSize);
    void reset();
    // songPpq: position in the song while it plays (keeps the tremolo on the grid), otherwise negative.
    // around: sound that joins behind the effects and in front of limiter and master (modules set to run dry)
    void process (juce::AudioBuffer<float>& buffer, const FxParams& p, double bpm, double songPpq = -1.0, const juce::AudioBuffer<float>* around = nullptr);
    float gainReduction() const { return comp.shown.load (std::memory_order_relaxed); }
    // nothing is ringing any more: process() may be left out as long as the input is silent
    bool isIdle() const { return idle; }

private:
    double sr = 44100.0;
    juce::dsp::Chorus<float> chorus;
    juce::dsp::Reverb reverb;
    juce::dsp::ProcessSpec spec { 44100.0, 512, 2 };
    juce::AudioBuffer<float> delayBuf, wet;
    int writePos = 0;
    int written = 0;                         // valid samples in the delay line; what is older belongs to an earlier use of the delay
    bool idle = true, snap = true, reverbOn = false;
    int silentRun = 0;
    juce::SmoothedValue<float> delaySamples, master;
    float fbStateL = 0, fbStateR = 0;
    // widener: decorrelated mid -> side (allpass cascade + high-pass), mono sum unchanged
    struct Allpass { std::vector<float> buf; int pos = 0; float g = 0.6f;
        float process (float x) { const float d = buf[(size_t) pos]; const float y = -g * x + d; buf[(size_t) pos] = x + g * y; if (++pos >= (int) buf.size()) pos = 0; return y; } };
    Allpass ap[3];
    Svf sideHp, sideHp2;
    juce::SmoothedValue<float> widthSm, chorusDepthSm, delayMixSm;
    // rack modules
    void insertsBefore (float* l, float* r, int n, const FxParams& p);
    void insertsAfter (float* l, float* r, int n, const FxParams& p, double bpm, double songPpq);
    void resetModules();
    ClearWidener clear; int widthModeNow = -1;
    Gate gate; Compressor comp; TransientShaper trans; AmpSim amp; Equaliser eq; Phaser phaser; Flanger flanger; RingMod ring; Tremolo trem; LoFi lofi; RoomReverb room; Limiter lim;
    bool was[12] {};                         // which modules ran in the last block: one that comes back starts clean
    bool begin (int slot, bool on) { const bool fresh = on && ! was[slot]; was[slot] = on; return fresh; }
    float tapeWow = 0, telHp[2] {};
};
} // namespace ef
