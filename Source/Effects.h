#pragma once
#include <juce_dsp/juce_dsp.h>
#include "Params.h"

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
};
} // namespace ef
