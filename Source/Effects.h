#pragma once
#include <juce_dsp/juce_dsp.h>
#include "Params.h"
#include "DspCommon.h"

namespace ef
{
class FxChain
{
public:
    void prepare (double sampleRate, int blockSize);
    void reset();
    void process (juce::AudioBuffer<float>& buffer, const FxParams& p, double bpm);
    double tailSeconds() const { return 6.0; }

private:
    double sr = 44100.0;
    juce::dsp::Chorus<float> chorus;
    juce::dsp::Reverb reverb;
    juce::AudioBuffer<float> delayBuf, wet;
    int writePos = 0;
    juce::SmoothedValue<float> delaySamples, master;
    float fbStateL = 0, fbStateR = 0;
    // widener: decorrelated mid -> side (allpass cascade + high-pass), mono sum unchanged
    struct Allpass { std::vector<float> buf; int pos = 0; float g = 0.6f;
        float process (float x) { const float d = buf[(size_t) pos]; const float y = -g * x + d; buf[(size_t) pos] = x + g * y; if (++pos >= (int) buf.size()) pos = 0; return y; } };
    Allpass ap[3];
    Svf sideHp, sideHp2;
    juce::SmoothedValue<float> widthSm, chorusDepthSm, delayMixSm;
};
} // namespace ef
