#pragma once
#include "Params.h"
#include <vector>
#include <cmath>

namespace ef
{
// Gain-reduction generator: follows an external sidechain signal or MIDI trigger notes
class Ducker
{
public:
    void prepare (double sampleRate) { sr = sampleRate; env = 0; gain = 1; trig = 0; hold = 0; }
    void reset() { env = 0; gain = 1; trig = 0; hold = 0; }

    // gains[n] receives the gain (0..1) to apply to the target
    void fromAudio (const float* const* sc, int channels, int n, const SidechainParams& p, float* gains)
    {
        // The level detector only bridges the gaps between two peaks of a bass note (hold, then a short fall); the release dial
        // alone decides how the sound comes back. Same time scale as the MIDI triggers: back to normal after "release" ms.
        const float att = coef (p.attackMs), rel = coef (p.releaseMs * 0.25f), fall = coef (8.0f);
        const int holdLen = (int) (0.016 * sr);
        for (int i = 0; i < n; ++i)
        {
            float x = 0;
            for (int c = 0; c < channels; ++c) x = std::max (x, std::abs (sc[c][i]));
            if (x >= env) { env = x; hold = holdLen; }
            else if (hold > 0) --hold;
            else env = x + (env - x) * fall;
            const float db = 20.0f * std::log10 (env + 1e-9f);
            const float over = std::clamp ((db - p.threshold) / 12.0f, 0.0f, 1.0f);
            const float target = 1.0f - p.amount * over;
            gain = target < gain ? target + (gain - target) * att : target + (gain - target) * rel;
            gains[i] = gain;
        }
    }

    // triggers: sample positions of trigger notes within this block
    void fromTriggers (const std::vector<int>& triggers, int n, const SidechainParams& p, float* gains)
    {
        const float rel = std::exp (-1.0f / std::max (1.0f, (float) (p.releaseMs * 0.001 * sr) / 4.0f));
        const float att = coef (p.attackMs);
        size_t k = 0;
        for (int i = 0; i < n; ++i)
        {
            while (k < triggers.size() && triggers[k] <= i) { trig = 1.0f; ++k; }
            const float target = 1.0f - p.amount * trig;
            gain = target < gain ? target + (gain - target) * att : target;
            trig *= rel;
            gains[i] = gain;
        }
    }

    float currentReduction() const { return 1.0f - gain; }

private:
    float coef (float ms) const { return std::exp (-1.0f / std::max (1.0f, (float) (ms * 0.001 * sr))); }
    double sr = 44100.0;
    float env = 0, gain = 1, trig = 0; int hold = 0;
};
} // namespace ef
