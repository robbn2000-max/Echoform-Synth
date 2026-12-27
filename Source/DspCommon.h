#pragma once
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <juce_audio_basics/juce_audio_basics.h>

namespace ef
{
constexpr float kTwoPi = 6.283185307179586f;

struct FastRandom
{
    uint32_t s = 0x12345678u;
    void seed (uint32_t v) { s = v ? v : 0x9e3779b9u; }
    uint32_t nextU() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float next01() { return (float) (nextU() >> 8) * (1.0f / 16777216.0f); }
    float nextBi() { return next01() * 2.0f - 1.0f; }
};

inline float polyBlep (float t, float dt)
{
    if (t < dt)        { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}

inline float midiToHz (float note) { return 440.0f * std::exp2 ((note - 69.0f) / 12.0f); }

inline float fastTanh (float x)
{
    x = std::clamp (x, -4.5f, 4.5f);
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

// safety for ears and speakers: transparent up to 0.9, never above 1
inline float safetyClip (float s) { return std::abs (s) <= 0.9f ? s : std::copysign (0.9f + 0.1f * fastTanh ((std::abs (s) - 0.9f) * 10.0f), s); }

// Topology-preserving state variable filter (Zavalishin)
// MIDI channel filter that never strands a note: a note-off (and pedal-up / all-notes-off) still
// reaches the engine when the channel setting changed while the note was held.
struct ChannelGate
{
    int8_t onChannel[128] {};
    bool accept (const juce::MidiMessage& m, int channelSetting)
    {
        const int ch = m.getChannel();
        if (m.isNoteOn())
        {
            if (channelSetting > 0 && ch != channelSetting) return false;
            onChannel[m.getNoteNumber()] = (int8_t) ch; return true;
        }
        if (m.isNoteOff())
        {
            const int n = m.getNoteNumber();
            if (onChannel[n] == ch) { onChannel[n] = 0; return true; }
            return channelSetting <= 0 || ch == channelSetting;
        }
        if (m.isSustainPedalOff() || m.isAllNotesOff() || m.isAllSoundOff()) return true;
        return channelSetting <= 0 || ch == channelSetting;
    }
};

struct Svf
{
    float ic1 = 0, ic2 = 0, g = 0.1f, k = 1.4f, a1 = 0, a2 = 0, a3 = 0;
    void reset() { ic1 = ic2 = 0; }
    void set (float cutoff, float reso01, float sampleRate)
    {
        cutoff = std::clamp (cutoff, 16.0f, sampleRate * 0.46f);
        g = std::tan (3.14159265f * cutoff / sampleRate);
        k = 2.0f - 1.96f * std::clamp (reso01, 0.0f, 1.0f);
        a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    // returns lp, writes bp/hp
    inline void process (float x, float& lp, float& bp, float& hp)
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1; ic2 = 2.0f * v2 - ic2;
        lp = v2; bp = v1; hp = x - k * v1 - v2;
    }
};

struct Adsr
{
    enum Stage { Idle, Attack, Decay, Sustain, Release };
    Stage stage = Idle;
    float v = 0, aInc = 0.01f, dCoef = 0.999f, rCoef = 0.999f, s = 1;
    void set (float a, float d, float sus, float r, float sr)
    {
        aInc  = 1.0f / (std::max (a, 0.0005f) * sr);
        dCoef = std::exp (-4.6f / (std::max (d, 0.001f) * sr));
        rCoef = std::exp (-6.9f / (std::max (r, 0.001f) * sr));
        s = std::clamp (sus, 0.0f, 1.0f);
    }
    void noteOn()  { stage = Attack; }
    void noteOff() { if (stage != Idle) stage = Release; }
    void reset()   { stage = Idle; v = 0; }
    bool active() const { return stage != Idle; }
    inline float next()
    {
        switch (stage)
        {
            case Attack:  v += aInc; if (v >= 1.0f) { v = 1.0f; stage = Decay; } break;
            case Decay:   v = s + (v - s) * dCoef; if (std::abs (v - s) < 1.0e-4f) { v = s; stage = Sustain; } break;
            case Sustain: v = s; break;
            case Release: v *= rCoef; if (v < 1.0e-5f) { v = 0; stage = Idle; } break;
            case Idle:    break;
        }
        return v;
    }
};

// Hermite interpolated read
inline float hermite (const float* d, int len, double pos)
{
    const int i = (int) std::floor (pos);
    const float f = (float) (pos - i);
    auto at = [d, len] (int k) { return (k >= 0 && k < len) ? d[k] : 0.0f; };
    const float xm1 = at (i - 1), x0 = at (i), x1 = at (i + 1), x2 = at (i + 2);
    const float c = (x1 - xm1) * 0.5f;
    const float v = x0 - x1;
    const float w = c + v;
    const float a = w + v + (x2 - x0) * 0.5f;
    const float b = w + a;
    return ((a * f - b) * f + c) * f + x0;
}
} // namespace ef
