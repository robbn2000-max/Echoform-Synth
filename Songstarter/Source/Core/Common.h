#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <cmath>
#include <functional>
#include <memory>
#include <vector>

// Songstarter core: everything that can run without an editor or a host.
namespace st
{
using Buffer = juce::AudioBuffer<float>;
inline juce::String T (const char* s) { return juce::String::fromUTF8 (s); }
constexpr int kSlots = 16;

// A recording, immutable once it is shared between threads
struct Clip : public juce::ReferenceCountedObject
{
    using Ptr = juce::ReferenceCountedObjectPtr<Clip>;
    Buffer audio; double sr = 44100.0; juce::String name;
    Clip() = default;
    Clip (Buffer b, double rate, juce::String n = {}) : audio (std::move (b)), sr (rate), name (std::move (n)) {}
    int length() const { return audio.getNumSamples(); }
    double seconds() const { return length() / sr; }
};

std::vector<float> toMono (const Buffer&);
// band-limited resampling (Kaiser windowed sinc). speed = input samples per output sample; outLen < 0: as long as it takes
Buffer resample (const Buffer& in, double speed, int outLen = -1);
std::vector<float> resampleMono (const std::vector<float>& in, double speed);
inline float db (float gain) { return 20.0f * std::log10 (std::max (1.0e-9f, gain)); }
inline float gainOf (float decibels) { return std::pow (10.0f, decibels / 20.0f); }

// Short-time Fourier transform with a periodic Hann window and perfect reconstruction
class Stft
{
public:
    Stft (int order, int overlap);                                   // size 2^order, hop size/overlap
    int size, hop, bins, lead;
    int frames (int samples) const { return samples / hop + 2 * lead + 1; }
    int centre (int frame) const { return (frame - lead) * hop; }     // the sample a frame is centred on
    int frameAt (int sample) const { return sample / hop + lead; }
    void forward (const float* x, int n, int frame, std::complex<float>* out);
    void inverseAdd (std::complex<float>* spec, int frame, float* y, int n);   // adds into y (length n); the window sum is taken care of
private:
    juce::dsp::FFT fft; std::vector<float> win, tmp; float norm;
};
} // namespace st
