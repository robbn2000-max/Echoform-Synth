#pragma once
#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>

namespace ef
{
// Band-limited, mip-mapped wavetable (frames x octave levels x 2048 samples)
class Wavetable : public juce::ReferenceCountedObject
{
public:
    using Ptr = juce::ReferenceCountedObjectPtr<Wavetable>;
    static constexpr int size = 2048, levels = 10, stride = size + 1;

    // frames: single cycles of any length (resampled to 2048)
    static Ptr fromCycles (const std::vector<std::vector<float>>& cycles, const juce::String& name, bool normalise = true);
    // arbitrary audio: either 2048-sample frames (Serum/Vital style) or a sound that gets sliced into cycles
    static Ptr fromAudio (const float* data, int len, double sampleRate, const juce::String& name);

    int numFrames() const { return frames; }
    std::vector<std::vector<float>> rawFrames() const { return raw; }
    juce::String name;

    static inline int levelFor (float inc)
    {
        const float h = inc * 2.0f * 1024.0f;
        if (h <= 1.0f) return 0;
        return std::min (levels - 1, (int) std::ceil (std::log2 (h)));
    }
    // the two neighbouring frames for a position: the same for every voice of a unison stack, so found once per sample
    struct Row { const float* a; const float* b; float mix; };
    inline Row row (float position, int level) const
    {
        const float fp = std::clamp (position, 0.0f, 1.0f) * (float) (frames - 1);
        const int f0 = (int) fp; const int f1 = std::min (frames - 1, f0 + 1);
        return { &data[(size_t) ((f0 * levels + level) * stride)], &data[(size_t) ((f1 * levels + level) * stride)], fp - (float) f0 };
    }
    static inline float read (const Row& r, float phase)
    {
        const float x = phase * (float) size;
        const int i = std::min (size - 1, (int) x); const float fr = x - (float) i;
        const float va = r.a[i] + (r.a[i + 1] - r.a[i]) * fr;
        const float vb = r.b[i] + (r.b[i + 1] - r.b[i]) * fr;
        return va + (vb - va) * r.mix;
    }
    inline float lookup (float phase, float position, int level) const { return read (row (position, level), phase); }

private:
    int frames = 1;
    std::vector<float> data;
    std::vector<std::vector<float>> raw;
};

const juce::StringArray& wavetableNames();       // built-ins + "Eigene (importiert)"
int customWavetableIndex();
const Wavetable* builtinWavetable (int index);    // thread-safe after initBuiltinWavetables()
void initBuiltinWavetables();
// the Analog-Morph oscillator (sine > triangle > saw > square > narrow pulse) as a band-limited table: same shapes and
// level as the formulas, but clean up to the top octave without oversampling
const Wavetable* analogMorphTable();
float warpPhase (float t, int mode, float amount);
} // namespace ef
