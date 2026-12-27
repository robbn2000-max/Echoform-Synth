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
std::vector<float> prepareMono (const juce::AudioBuffer<float>& in, double sr, double maxSeconds, size_t* startOut = nullptr);
SoundAnalysis analyseSound (const std::vector<float>& mono, double sr);

// ------------------------------------------------------------ melodies / loops
struct NoteEvent { double start = 0, end = 0; int midi = 60; float velocity = 1; };

// Monophonic transcription (onsets + pitch track). Notes without a clear pitch get midi = -1.
std::vector<NoteEvent> transcribeNotes (const std::vector<float>& mono, double sr);

// If the audio is a loop/melody (several notes), cut out the best single note (with its tail)
// so the matcher recreates one note of the instrument. Returns true if something was cut;
// 'notes' receives the transcription (for the MIDI export), 'chosen' the index of the cut note,
// 'extras' up to two more clean notes at other pitches (same sample rate) for multi-note matching.
struct NoteCut { std::vector<float> audio; int midi = 60; };
bool extractNoteFromLoop (std::vector<float>& mono, double sr, std::vector<NoteEvent>& notes, int& chosen,
                          std::vector<NoteCut>* extras = nullptr);

// stereo image of a recording: side/mid level ratio and the share of the mid signal above 150 Hz
void measureStereo (const juce::AudioBuffer<float>& b, double sr, float& sideRatio, float& highShare);

// tempo hint from a file name ("..._140_...", "108bpm"); 0 if none
double tempoFromName (const juce::String& name);

// ------------------------------------------------------------ evolutionary patch matcher
struct MatchCandidate
{
    std::map<juce::String, float> values;   // real (denormalised) parameter values
    float loss = 1e9f;
    int score = 0;                          // 0..100 similarity
    Wavetable::Ptr table;                   // set for resynthesis results: becomes the custom wavetable
    float heldPeak = 0;                     // peak of a long press at level 0 dB (for headroom)
    float levelDb = 0;                      // gain that makes the patch as loud as the reference (peak-normalised), without velocity response
};

class SoundMatcher : private juce::Thread
{
public:
    SoundMatcher();
    ~SoundMatcher() override;

    // quality: 0 = schnell, 1 = normal, 2 = gruendlich
    void start (const std::vector<float>& mono, double sampleRate, const SoundAnalysis& analysis,
                const std::map<juce::String, float>& currentValues, int quality, const std::vector<NoteCut>& extraNotes = {});
    void cancel();
    bool running() const { return isThreadRunning(); }
    float progress() const { return progressValue.load(); }
    int bestScore() const { return bestScoreValue.load(); }
    std::vector<MatchCandidate> results() const;
    int resultsVersion() const { return version.load(); }

    static constexpr double analysisRate = 32000.0;   // long tonal sounds; mel bands reach 14 kHz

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
int compareSounds (const std::vector<float>& ref, double refSr, const std::vector<float>& test, double testSr, double maxSecs = 2.0);
} // namespace ef
