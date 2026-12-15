#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "Params.h"
#include "Wavetable.h"
#include <map>
#include <mutex>
#include <atomic>

namespace ef
{
// ------------------------------------------------------------ analysis of an imported sound
struct SoundAnalysis
{
    bool valid = false, pitched = false;
    float f0 = 0, pitchConfidence = 0, cents = 0;
    int midiNote = 60;
    float duration = 0, attack = 0.005f, decay = 0.3f, sustain = 1, release = 0.2f, holdTime = 0.5f;
    float centroid = 1000, noisiness = 0, harmonicRichness = 0, oddEvenRatio = 1;
    juce::String describe() const;
};

// Pitch detection (YIN). Returns f0 in Hz or 0 if unpitched.
float detectPitch (const float* x, int n, double sr, float& confidence);

// Mix to mono, trim silence, limit length
std::vector<float> prepareMono (const juce::AudioBuffer<float>& in, double sr, double maxSeconds);
SoundAnalysis analyseSound (const std::vector<float>& mono, double sr);

// ------------------------------------------------------------ evolutionary patch matcher
struct MatchCandidate
{
    std::map<juce::String, float> values;   // real (denormalised) parameter values
    float loss = 1e9f;
    int score = 0;                          // 0..100 similarity
    Wavetable::Ptr table;                   // set for resynthesis results: becomes the custom wavetable
};

class SoundMatcher : private juce::Thread
{
public:
    SoundMatcher();
    ~SoundMatcher() override;

    // quality: 0 = schnell, 1 = normal, 2 = gruendlich
    void start (const std::vector<float>& mono, double sampleRate, const SoundAnalysis& analysis,
                const std::map<juce::String, float>& currentValues, int quality);
    void cancel();
    bool running() const { return isThreadRunning(); }
    float progress() const { return progressValue.load(); }
    int bestScore() const { return bestScoreValue.load(); }
    std::vector<MatchCandidate> results() const;
    int resultsVersion() const { return version.load(); }

    static constexpr double analysisRate = 22050.0;

    // exposed for tests
    float evaluate (const std::map<juce::String, float>& values);
    static int lossToScore (float loss);

private:
    void run() override;

    struct Impl;
    std::unique_ptr<Impl> impl;
    std::atomic<float> progressValue { 0 };
    std::atomic<int> bestScoreValue { 0 }, version { 0 };
    mutable std::mutex resultLock;
    std::vector<MatchCandidate> resultList;
};

// Similarity 0..100 of two sounds at full bandwidth (independent of the matcher's settings)
int compareSounds (const std::vector<float>& ref, double refSr, const std::vector<float>& test, double testSr);
} // namespace ef
