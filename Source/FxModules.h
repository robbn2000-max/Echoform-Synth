#pragma once
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <vector>
#include <atomic>
#include "Params.h"
#include "DspCommon.h"

// Building blocks of the effect rack (see FxChain in Effects.h). Every block starts from reset() in exactly the same
// state, so a repeated export is identical, and none of them asks for memory while playing.
namespace ef
{
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void reset() { z1 = z2 = 0; }
    inline float process (float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void set (double B0, double B1, double B2, double A0, double A1, double A2)
    {
        b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); b2 = (float) (B2 / A0); a1 = (float) (A1 / A0); a2 = (float) (A2 / A0);
    }
    static double w (double f, double sr) { return 6.283185307179586 * std::min (f, sr * 0.47) / sr; }
    void highPass (double f, double q, double sr) { const double o = w (f, sr), c = std::cos (o), al = std::sin (o) / (2 * q); set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al); }
    void lowPass (double f, double q, double sr)  { const double o = w (f, sr), c = std::cos (o), al = std::sin (o) / (2 * q); set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al); }
    void allPass (double f, double q, double sr)  { const double o = w (f, sr), c = std::cos (o), al = std::sin (o) / (2 * q); set (1 - al, -2 * c, 1 + al, 1 + al, -2 * c, 1 - al); }
    void peak (double f, double q, double db, double sr)
    {
        const double A = std::pow (10.0, db / 40.0), o = w (f, sr), c = std::cos (o), al = std::sin (o) / (2 * q);
        set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void shelf (bool high, double f, double db, double sr)
    {
        const double A = std::pow (10.0, db / 40.0), o = w (f, sr), c = std::cos (o), s2 = std::sin (o) * std::sqrt (2.0 * A), k = high ? -1.0 : 1.0;
        set (A * ((A + 1) - k * (A - 1) * c + s2), k * 2 * A * ((A - 1) - k * (A + 1) * c), A * ((A + 1) - k * (A - 1) * c - s2),
             (A + 1) + k * (A - 1) * c + s2, -k * 2 * ((A - 1) + k * (A + 1) * c), (A + 1) + k * (A - 1) * c - s2);
    }
};

inline float coefMs (float ms, double sr) { return std::exp (-1.0f / (0.001f * std::max (0.01f, ms) * (float) sr)); }

// ------------------------------------------------------------------------------------------------ stereo width
// Side signal from phase rotation alone: a chain of second-order allpasses turns the phase differently in every band
// and is over within two milliseconds. A chain of short delays (the "diffuse" mode) makes echoes, which on a hi-hat
// or snare sound like the walls of a small room.
struct ClearWidener
{
    Biquad ap[9]; Svf hp;
    void prepare (double sr)
    {
        for (int i = 0; i < 9; ++i) { const double f = 300.0 * std::exp2 (0.72 * i); if (f < sr * 0.42) ap[i].allPass (f, 0.9, sr); else ap[i].set (1, 0, 0, 1, 0, 0); }
        hp.set (150.0f, 0.3f, (float) sr);
    }
    void reset() { for (auto& a : ap) a.reset(); hp.reset(); }
    inline float process (float mid) { float d = mid; for (auto& a : ap) d = a.process (d); float l, b, h; hp.process (d, l, b, h); return h; }
};

// ------------------------------------------------------------------------------------------------ dynamics
struct Gate
{
    float env = 0, gain = 1; int hold = 0;
    void reset() { env = 0; gain = 1; hold = 0; }
    void process (float* l, float* r, int n, const FxParams& p, double sr)
    {
        const float thr = juce::Decibels::decibelsToGain (p.gateThr, -90.0f), rel = coefMs (p.gateRel, sr), att = coefMs (0.8f, sr), det = coefMs (12.0f, sr);
        for (int i = 0; i < n; ++i)
        {
            const float x = std::max (std::abs (l[i]), std::abs (r[i]));
            env = x > env ? x : x + (env - x) * det;
            if (env > thr) hold = (int) (0.02 * sr); else if (hold > 0) --hold;
            const float to = hold > 0 ? 1.0f : 0.0f;
            gain = to + (gain - to) * (to > gain ? att : rel);
            l[i] *= gain; r[i] *= gain;
        }
    }
};

struct Compressor
{
    float gr = 0, sq = 0; std::atomic<float> shown { 0.0f };
    void reset() { gr = 0; sq = 0; }
    void process (float* l, float* r, int n, const FxParams& p, double sr)
    {
        const float at = coefMs (p.compAtk, sr), re = coefMs (p.compRel, sr), slope = 1.0f - 1.0f / std::max (1.0f, p.compRatio), mk = juce::Decibels::decibelsToGain (p.compGain), det = coefMs (0.4f, sr);
        for (int i = 0; i < n; ++i)
        {
            const float x = std::max (std::abs (l[i]), std::abs (r[i]));
            sq = std::max (x, x + (sq - x) * det);
            const float over = 8.6858896f * std::log (sq + 1.0e-9f) - p.compThr, knee = 6.0f;
            const float want = over <= -knee * 0.5f ? 0.0f : slope * (over >= knee * 0.5f ? over : (over + knee * 0.5f) * (over + knee * 0.5f) / (2.0f * knee));
            gr = want + (gr - want) * (want > gr ? at : re);
            const float g = std::exp (-0.11512925f * gr) * mk;
            l[i] *= g; r[i] *= g;
        }
        shown.store (gr, std::memory_order_relaxed);
    }
};

struct TransientShaper
{
    float fast = 0, slow = 0, tailF = 0, tailS = 0, g = 1;
    void reset() { fast = slow = tailF = tailS = 0; g = 1; }
    void process (float* l, float* r, int n, const FxParams& p, double sr)
    {
        const float fa = coefMs (0.3f, sr), sa = coefMs (18.0f, sr), dr = coefMs (45.0f, sr), tf = coefMs (40.0f, sr), ts = coefMs (450.0f, sr), sm = coefMs (0.6f, sr);
        for (int i = 0; i < n; ++i)
        {
            const float x = std::max (std::abs (l[i]), std::abs (r[i]));
            fast = x + (fast - x) * (x > fast ? fa : dr); slow = x + (slow - x) * (x > slow ? sa : dr);
            tailF = x > tailF ? x : x + (tailF - x) * tf; tailS = x > tailS ? x : x + (tailS - x) * ts;
            const float a = juce::jlimit (0.0f, 3.0f, std::log2 ((fast + 1.0e-5f) / (slow + 1.0e-5f))), s = juce::jlimit (0.0f, 4.0f, std::log2 ((tailS + 1.0e-5f) / (tailF + 1.0e-5f)));
            const float to = std::exp2 ((p.trnAtk * a * 5.0f + p.trnSus * s * 5.0f) / 6.02f);
            g = to + (g - to) * sm;
            l[i] *= g; r[i] *= g;
        }
    }
};

struct Limiter
{
    float gain = 1;
    void reset() { gain = 1; }
    void process (float* l, float* r, int n, const FxParams& p, double sr)
    {
        const float in = juce::Decibels::decibelsToGain (p.limGain), top = juce::Decibels::decibelsToGain (p.limCeil), re = coefMs (90.0f, sr);
        for (int i = 0; i < n; ++i)
        {
            l[i] *= in; r[i] *= in;
            const float x = std::max (std::abs (l[i]), std::abs (r[i])), need = x > top ? top / x : 1.0f;
            gain = need < gain ? need : 1.0f + (gain - 1.0f) * re; gain = std::min (gain, need);
            l[i] *= gain; r[i] *= gain;
        }
    }
};

struct Equaliser
{
    Biquad cut[2], low[2], mid[2], high[2]; float seen[5] { -1, -1, -1, -1, -1 };
    void reset() { for (int c = 0; c < 2; ++c) { cut[c].reset(); low[c].reset(); mid[c].reset(); high[c].reset(); } }
    void process (float* l, float* r, int n, const FxParams& p, double sr)
    {
        const float now[5] { p.eqCut, p.eqLow, p.eqMidF, p.eqMid, p.eqHigh };
        if (! std::equal (now, now + 5, seen))
        {
            std::copy (now, now + 5, seen);
            for (int c = 0; c < 2; ++c) { cut[c].highPass (p.eqCut, 0.7071, sr); low[c].shelf (false, 140.0, p.eqLow, sr); mid[c].peak (p.eqMidF, 0.8, p.eqMid, sr); high[c].shelf (true, 5200.0, p.eqHigh, sr); }
        }
        float* d[2] { l, r };
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) { float x = d[c][i]; if (p.eqCut > 20.5f) x = cut[c].process (x); d[c][i] = high[c].process (mid[c].process (low[c].process (x))); }
    }
};

// ------------------------------------------------------------------------------------------------ amplifier and cabinet
// Pre-amp stages, tone controls and power amp at four times the sample rate, then a loudspeaker cabinet as a short
// minimum-phase impulse response. The responses are computed here (response curve, cone resonances, comb structure of
// a close microphone), slightly different for left and right.
class AmpSim
{
public:
    void prepare (double sampleRate, int maxBlock);
    void reset();
    void process (float* l, float* r, int n, const FxParams& p);
    static constexpr int numCabs = 6;
private:
    void setTone (const FxParams& p);
    double sr = 44100.0; int factor = 4, chunk = 256, taps = 768;
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    struct Side { Biquad tight, voice, mid2, low, mids, high, top; float hp1 = 0, hp2 = 0, lp1 = 0, dc = 0; };
    Side side[2];
    std::vector<float> ir[numCabs][2], hist[2]; int pos = 0, cabNow = -1;
    float seen[5] { -9, -9, -9, -9, -9 };
    juce::SmoothedValue<float> pre, out, mix;
    bool fresh = true;
};

// ------------------------------------------------------------------------------------------------ modulation
struct Phaser
{
    float ph = 0, z[2][6] {}, fb[2] {};
    void reset() { ph = 0; std::fill (&z[0][0], &z[0][0] + 12, 0.0f); fb[0] = fb[1] = 0; }
    void process (float* l, float* r, int n, const FxParams& p, double sr)
    {
        float* d[2] { l, r }; float a[2] {};
        for (int i = 0; i < n; ++i)
        {
            if ((i & 7) == 0)
                for (int c = 0; c < 2; ++c)
                {
                    const float s = 0.5f + 0.5f * std::sin (kTwoPi * (ph + 0.2f * (float) c)), f = 180.0f * std::exp2 (s * p.phsDepth * 4.6f + (1 - p.phsDepth) * 1.6f), t = std::tan (3.14159265f * std::min (f, (float) sr * 0.45f) / (float) sr);
                    a[c] = (t - 1) / (t + 1);
                }
            ph += p.phsRate / (float) sr; if (ph >= 1) ph -= 1;
            for (int c = 0; c < 2; ++c)
            {
                const float in = d[c][i]; float x = in + fb[c] * p.phsFb;
                for (auto& q : z[c]) { const float y = a[c] * x + q; q = x - a[c] * y; x = y; }
                fb[c] = fastTanh (x); d[c][i] = in + (x - in) * p.phsMix;
            }
        }
    }
};

struct ModLine      // short modulated delay for flanger and tape wobble
{
    std::vector<float> b[2]; int w = 0;
    void prepare (int len) { for (auto& x : b) x.assign ((size_t) juce::nextPowerOfTwo (len), 0.0f); w = 0; }
    void reset() { for (auto& x : b) std::fill (x.begin(), x.end(), 0.0f); w = 0; }
    inline float read (int c, float d) const
    {
        const int m = (int) b[c].size() - 1; const int k = (int) d; const float f = d - (float) k;
        auto at = [&] (int j) { return b[c][(size_t) ((w - j) & m)]; };
        const float xm = at (k - 1), x0 = at (k), x1 = at (k + 1), x2 = at (k + 2), cc = (x1 - xm) * 0.5f, v = x0 - x1, ww = cc + v, aa = ww + v + (x2 - x0) * 0.5f, bb = ww + aa;
        return ((aa * f - bb) * f + cc) * f + x0;
    }
    inline void push (float l, float r) { const int m = (int) b[0].size() - 1; w = (w + 1) & m; b[0][(size_t) w] = l; b[1][(size_t) w] = r; }
};

struct Flanger
{
    ModLine line; float ph = 0;
    void prepare (double sr) { line.prepare ((int) (sr * 0.012) + 8); }
    void reset() { line.reset(); ph = 0; }
    void process (float* l, float* r, int n, const FxParams& p, double sr)
    {
        for (int i = 0; i < n; ++i)
        {
            ph += p.flgRate / (float) sr; if (ph >= 1) ph -= 1;
            float o[2];
            for (int c = 0; c < 2; ++c)
            {
                const float s = 0.5f + 0.5f * std::sin (kTwoPi * (ph + 0.18f * (float) c));
                o[c] = line.read (c, 2.0f + (0.0004f + 0.0062f * s * p.flgDepth) * (float) sr);
            }
            line.push (fastTanh (l[i] + o[0] * p.flgFb), fastTanh (r[i] + o[1] * p.flgFb));
            l[i] = l[i] * (1 - 0.5f * p.flgMix) + o[0] * p.flgMix; r[i] = r[i] * (1 - 0.5f * p.flgMix) + o[1] * p.flgMix;
        }
    }
};

struct RingMod
{
    double ph = 0; float freq = 0;
    void reset() { ph = 0; freq = 0; }
    void process (float* l, float* r, int n, const FxParams& p, double sr)
    {
        if (freq <= 0) freq = p.rngFreq;
        for (int i = 0; i < n; ++i)
        {
            freq += (p.rngFreq - freq) * 0.002f; ph += freq / sr; if (ph >= 1) ph -= 1;
            const float m = 1 - p.rngMix + p.rngMix * 1.3f * std::sin (kTwoPi * (float) ph); l[i] *= m; r[i] *= m;
        }
    }
};

struct Tremolo
{
    double ph = 0; float gl = 1, gr = 1;
    void reset() { ph = 0; gl = gr = 1; }
    void process (float* l, float* r, int n, const FxParams& p, double sr, double bpm, double songPpq)
    {
        const double beats = divisionToBeats (p.trmDiv), hz = p.trmSync ? juce::jmax (20.0, bpm) / 60.0 / beats : (double) p.trmRate;
        if (p.trmSync && songPpq >= 0) { ph = songPpq / beats; ph -= std::floor (ph); }       // belongs to the bar, not to the moment it was switched on
        const float sm = coefMs (1.6f, sr);
        for (int i = 0; i < n; ++i)
        {
            const float x = (float) ph; float a = 1, b = 1;
            if (p.trmType == 0)      a = b = 1 - p.trmDepth * (0.5f - 0.5f * std::cos (kTwoPi * x));
            else if (p.trmType == 1) { const float s = std::sin (kTwoPi * x) * p.trmDepth; a = std::sqrt (1 - s); b = std::sqrt (1 + s); }
            else                     a = b = x < 0.5f ? 1.0f : 1 - p.trmDepth;
            gl = a + (gl - a) * sm; gr = b + (gr - b) * sm;
            l[i] *= gl; r[i] *= gr; ph += hz / sr; if (ph >= 1) ph -= 1;
        }
    }
};

// ------------------------------------------------------------------------------------------------ worn tape, dusty sampler
struct LoFi
{
    ModLine line; float ph1 = 0, ph2 = 0, lp[2] {}, held[2] {}, env = 0, hiss = 0, pop = 0; float count = 0; FastRandom rng;
    void prepare (double sr) { line.prepare ((int) (sr * 0.03) + 8); }
    void reset() { line.reset(); ph1 = ph2 = 0; lp[0] = lp[1] = held[0] = held[1] = env = hiss = pop = count = 0; rng.seed (0x51f15e); }
    void process (float* l, float* r, int n, const FxParams& p, double sr)
    {
        const float fsr = (float) sr, step = std::max (1.0f, fsr / (48000.0f * std::exp2 (-p.lofRate * 4.6f))), q = std::exp2 (15.0f - p.lofBits * 11.5f), rel = coefMs (260.0f, sr);
        const float lc = 1 - std::exp (-kTwoPi * 900.0f * std::exp2 (p.lofTone * 4.5f) / fsr); float* d[2] { l, r };
        const float base = 0.004f * fsr, wow = p.lofWow * p.lofWow;
        for (int i = 0; i < n; ++i)
        {
            line.push (l[i], r[i]);
            ph1 += 0.62f / fsr; if (ph1 >= 1) ph1 -= 1; ph2 += 6.3f / fsr; if (ph2 >= 1) ph2 -= 1;
            const float dl = wow > 0 ? base + wow * fsr * (0.0032f * (1 + std::sin (kTwoPi * ph1)) + 0.00016f * (1 + std::sin (kTwoPi * ph2))) : 1.0f;
            float x[2] { wow > 0 ? line.read (0, dl) : l[i], wow > 0 ? line.read (1, dl) : r[i] };
            const float lev = std::max (std::abs (x[0]), std::abs (x[1])); env = lev > env ? lev : lev + (env - lev) * rel;
            // dust and hiss follow the sound, so that a silent instance is silent and can fall asleep
            hiss += (rng.nextBi() - hiss) * 0.45f; if (rng.next01() < 14.0f / fsr) pop = rng.nextBi(); pop *= 0.86f;
            const float dirt = p.lofNoise * std::min (1.0f, env * 6.0f) * (0.035f * hiss + 0.16f * pop);
            count += 1; const bool take = count >= step; if (take) count -= step;
            for (int c = 0; c < 2; ++c)
            {
                if (take) held[c] = p.lofBits > 0.001f ? std::round ((x[c] + dirt) * q) / q : x[c] + dirt;
                lp[c] += (held[c] - lp[c]) * lc; d[c][i] = lp[c];
            }
        }
    }
};

// ------------------------------------------------------------------------------------------------ rooms
// Feedback delay network with eight lines. The kinds differ in line lengths, density, brightness, movement and in what
// happens inside the loop (spring: dispersion, shimmer: an octave up).
class RoomReverb
{
public:
    void prepare (double sampleRate);
    void reset();
    void process (float* l, float* r, int n, const FxParams& p, float dryGain, float wetGain);
private:
    struct Line { std::vector<float> b; int w = 0;
        inline float at (int d) const { return b[(size_t) ((w - d) & ((int) b.size() - 1))]; }
        inline float read (float d) const { const int k = (int) d; const float f = d - (float) k; const float a = at (k), c = at (k + 1); return a + (c - a) * f; }
        inline void push (float x) { w = (w + 1) & ((int) b.size() - 1); b[(size_t) w] = x; } };
    double sr = 44100.0;
    Line tank[8], diff[2][4], pre[2], spring, shift[2];
    float damp[8] {}, low[8] {}, ap[40] {}, shiftPh = 0, lfo = 0, hpL = 0, hpR = 0, springLp = 0; int typeNow = -1; float sizeNow = -1;
};
} // namespace ef
