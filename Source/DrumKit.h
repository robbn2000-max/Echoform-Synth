#pragma once
#include <array>
#include <atomic>
#include <juce_audio_basics/juce_audio_basics.h>
#include "SamplerEngine.h"

namespace ef
{
// One pad of the drum sampler: a sound, the key that plays it and how it is played.
struct PadSettings
{
    int note = 36, choke = 0;               // choke 1..8: pads of one group cut each other off (open and closed hi-hat)
    float level = 0, pan = 0;               // dB, -1..1
    float tune = 0;                         // semitones
    float attack = 0, decay = 1;            // 0..1; decay 1 = the whole sample
    float start = 0, end = 1;
    float filter = 0;                       // below 0: low-pass closes, above 0: high-pass opens
    float drive = 0, vel = 0.7f;            // vel: how much the velocity changes the level
    bool reverse = false, gate = false;     // gate: stops with the key, otherwise the hit always plays to its end
    bool mute = false;
};

struct Pad
{
    PadSettings set;
    SampleData::Ptr smp;
    juce::String category, origin;          // for colour and label; origin: "Library", "Datei"
};

class DrumEngine
{
public:
    static constexpr int numPads = 64, padsPerBank = 16, numBanks = 4, maxVoices = 32;
    void prepare (double sampleRate);
    void setPad (int i, const PadSettings& s, SampleData::Ptr smp);        // audio thread
    void hit (int pad, float vel, bool held = false);
    void noteOn (int note, float vel);
    void noteOff (int note);
    void render (float* l, float* r, int n);
    void releaseAll();
    void killAll() { for (auto& v : voices) v.on = false; }
    void fadeAll (float ms);
    bool isIdle() const { for (auto& v : voices) if (v.on) return false; return true; }

    bool ready() const { for (auto& s : smp) if (s != nullptr && ! s->mipsReady.load (std::memory_order_acquire) && s->audio.getNumSamples() >= 64 && s->audio.getNumSamples() < (int) (s->sampleRate * 59.0)) return false; return true; }     // band-limited copies are there

    // for the screen
    std::array<std::atomic<uint32_t>, numPads> hits {};
    std::array<std::atomic<float>, numPads> level {}, position {};
private:
    struct Voice
    {
        bool on = false, held = false; int pad = 0; double pos = 0, inc = 1; int mip = 0; float gain = 1, gl = 1, gr = 1, env = 0, aInc = 1, dCoef = 1, fade = 1, fadeCoef = 1; Svf fl, fr; uint64_t age = 0;
    };
    Voice voices[maxVoices];
    std::array<PadSettings, numPads> set; std::array<SampleData::Ptr, numPads> smp;
    double sr = 44100.0; uint64_t ageCounter = 0;
};
} // namespace ef
