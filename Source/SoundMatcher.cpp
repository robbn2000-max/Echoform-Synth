#include "SoundMatcher.h"
#include "SynthEngine.h"
#include "DspCommon.h"
#include <thread>
#include <algorithm>
#include <iostream>
#include <random>
#include <unordered_map>

namespace ef
{
// =============================================================== helpers
static float meanOf (const std::vector<float>& v, size_t a, size_t b)
{
    double s = 0; b = std::min (b, v.size()); if (b <= a) return 0;
    for (size_t i = a; i < b; ++i) s += v[i];
    return (float) (s / (double) (b - a));
}

float detectPitch (const float* x, int n, double sr, float& confidence)
{
    confidence = 0;
    // range 25 Hz (deep 808s) .. 4 kHz; window ~30 ms but never longer than the data allows
    const int maxLagWanted = (int) (sr / 25.0);
    const int minLag = std::max (2, (int) (sr / 4000.0));
    const int W = std::min ((int) (0.03 * sr), n - std::min (maxLagWanted, n / 2) - 2);
    const int maxLag = std::min (maxLagWanted, n - W - 2);
    if (W < 200 || maxLag <= minLag + 2) return 0;
    std::vector<float> d ((size_t) maxLag + 2, 0.0f), cmnd ((size_t) maxLag + 2, 1.0f);
    for (int tau = 1; tau <= maxLag + 1; ++tau)
    {
        double s = 0;
        for (int j = 0; j < W; ++j) { const float df = x[j] - x[j + tau]; s += df * df; }
        d[(size_t) tau] = (float) s;
    }
    double running = 0;
    for (int tau = 1; tau <= maxLag + 1; ++tau)
    {
        running += d[(size_t) tau];
        cmnd[(size_t) tau] = running > 0 ? (float) (d[(size_t) tau] * tau / running) : 1.0f;
    }
    int best = -1;
    for (int tau = minLag; tau < maxLag; ++tau)
        if (cmnd[(size_t) tau] < 0.15f)
        {
            while (tau + 1 < maxLag && cmnd[(size_t) tau + 1] < cmnd[(size_t) tau]) ++tau;
            best = tau; break;
        }
    if (best < 0)
    {
        float m = 1e9f;
        for (int tau = minLag; tau < maxLag; ++tau) if (cmnd[(size_t) tau] < m) { m = cmnd[(size_t) tau]; best = tau; }
    }
    if (best <= minLag || best > maxLag) return 0;
    confidence = juce::jlimit (0.0f, 1.0f, 1.0f - cmnd[(size_t) best]);
    const float a = cmnd[(size_t) best - 1], b = cmnd[(size_t) best], c = cmnd[(size_t) best + 1];
    const float denom = a - 2 * b + c;
    const float shift = std::abs (denom) > 1e-9f ? 0.5f * (a - c) / denom : 0.0f;
    return (float) (sr / (best + juce::jlimit (-1.0f, 1.0f, shift)));
}

std::vector<float> prepareMono (const juce::AudioBuffer<float>& in, double sr, double maxSeconds, size_t* startOut)
{
    const int n = in.getNumSamples();
    std::vector<float> m ((size_t) n, 0.0f);
    for (int c = 0; c < in.getNumChannels(); ++c)
    {
        auto* d = in.getReadPointer (c);
        for (int i = 0; i < n; ++i) m[(size_t) i] += d[i] / (float) in.getNumChannels();
    }
    float peak = 0; for (auto v : m) peak = std::max (peak, std::abs (v));
    if (peak <= 1e-6f) return {};
    const float thr = peak * 0.003f;
    size_t a = 0; while (a < m.size() && std::abs (m[a]) < thr) ++a;
    size_t b = m.size(); while (b > a && std::abs (m[b - 1]) < thr * 0.3f) --b;
    a = a > 32 ? a - 32 : 0;
    b = std::min (b, a + (size_t) (maxSeconds * sr));
    if (startOut != nullptr) *startOut = a;
    std::vector<float> out (m.begin() + (long) a, m.begin() + (long) b);
    for (auto& v : out) v /= peak;
    return out;
}

// YIN locks onto the common period of chords / overlapping notes (e.g. G3 + D4 -> G1). If the
// detected fundamental and its octave carry almost no energy, move up to the lowest strong partial.
static float correctSubharmonic (const float* x, int n, double sr, float f0)
{
    if (f0 <= 0 || n < 1024) return f0;
    const int order = n >= 16384 ? 14 : (n >= 8192 ? 13 : (n >= 4096 ? 12 : (n >= 2048 ? 11 : 10)));
    const int N = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> spec ((size_t) N / 2, 0.0f), buf ((size_t) N * 2);
    // average up to 6 windows spread over the sound
    const int count = juce::jlimit (1, 6, n / N);
    for (int c = 0; c < count; ++c)
    {
        const int st = count > 1 ? (int) ((int64_t) (n - N) * c / (count - 1)) : 0;
        std::fill (buf.begin(), buf.end(), 0.0f);
        for (int i = 0; i < N && st + i < n; ++i) buf[(size_t) i] = x[st + i] * (0.5f - 0.5f * std::cos (kTwoPi * i / (N - 1)));
        fft.performFrequencyOnlyForwardTransform (buf.data());
        for (int k = 0; k < N / 2; ++k) spec[(size_t) k] += buf[(size_t) k];
    }
    auto amp = [&] (float f)
    {
        const int a = std::max (1, (int) std::floor (f * 0.97f * N / sr)), b = std::min (N / 2 - 1, (int) std::ceil (f * 1.03f * N / sr));
        float m = 0; for (int k = a; k <= b; ++k) m = std::max (m, spec[(size_t) k]);
        return m;
    };
    float M = 0;
    for (int k = std::max (1, (int) (20.0 * N / sr)); k < std::min (N / 2, (int) (5000.0 * N / sr)); ++k) M = std::max (M, spec[(size_t) k]);
    if (M <= 0 || std::max (amp (f0), amp (2 * f0)) >= M * 0.06f) return f0;
    for (int k = 2; k <= 16; ++k)
        if (k * f0 < 4000.0f && amp (k * f0) >= M * 0.25f) return f0 * (float) k;
    return f0;
}

SoundAnalysis analyseSound (const std::vector<float>& x, double sr)
{
    SoundAnalysis a;
    const int n = (int) x.size();
    if (n < (int) (0.02 * sr)) return a;
    a.valid = true;
    a.duration = (float) (n / sr);

    // ---- amplitude envelope (5 ms frames)
    const int hop = std::max (1, (int) (0.005 * sr));
    std::vector<float> env;
    for (int i = 0; i + hop <= n; i += hop)
    {
        double s = 0; for (int j = 0; j < hop; ++j) s += x[(size_t) (i + j)] * x[(size_t) (i + j)];
        env.push_back ((float) std::sqrt (s / hop));
    }
    if (env.empty()) env.push_back (0);
    // smooth a little
    for (size_t i = 1; i < env.size(); ++i) env[i] = std::max (env[i], env[i - 1] * 0.93f);
    size_t peakI = 0; for (size_t i = 0; i < env.size(); ++i) if (env[i] > env[peakI]) peakI = i;
    const float peak = std::max (1e-6f, env[peakI]);
    const float ft = (float) hop / (float) sr;
    size_t t10 = 0; while (t10 < peakI && env[t10] < peak * 0.1f) ++t10;
    size_t t90 = t10; while (t90 < peakI && env[t90] < peak * 0.9f) ++t90;
    a.attack = juce::jlimit (0.001f, 8.0f, (float) (t90 - t10) * ft + 0.001f);
    size_t hold = env.size() - 1; while (hold > peakI && env[hold] < peak * 0.25f) --hold;
    a.holdTime = std::max (0.05f, (float) hold * ft);
    const size_t probe = peakI + (size_t) ((hold - peakI) * 0.7);
    const bool longEnough = (hold - peakI) * ft > 0.15f;
    a.sustain = longEnough ? juce::jlimit (0.0f, 1.0f, env[probe] / peak) : 0.0f;
    if (a.sustain < 0.12f) a.sustain = 0;
    const float decTarget = std::max (a.sustain * 1.05f, 0.05f) * peak;
    size_t dEnd = peakI; while (dEnd < env.size() - 1 && env[dEnd] > decTarget) ++dEnd;
    a.decay = juce::jlimit (0.01f, 12.0f, (float) (dEnd - peakI) * ft * (a.sustain > 0 ? 1.0f : 1.6f));
    size_t rEnd = hold; while (rEnd < env.size() - 1 && env[rEnd] > peak * 0.003f) ++rEnd;
    a.release = juce::jlimit (0.01f, 12.0f, (float) (rEnd - hold) * ft + 0.02f);

    // ---- pitch: track the whole sound (after the attack transient) and take the pitch that
    //      dominates in time x loudness. Glides into the note (808s), short one-shots and
    //      fading tails are handled; the result is the note the sound "sits" on.
    {
        const int frameLen = (int) (0.075 * sr);                 // 30 ms window + 40 ms lag (25 Hz)
        // from where the sound first gets loud (swelling pads/reeses peak late) to where it fades
        size_t loudFrom = 0; while (loudFrom < env.size() && env[loudFrom] < peak * 0.3f) ++loudFrom;
        size_t loudTo = env.size() - 1; while (loudTo > loudFrom && env[loudTo] < peak * 0.3f) --loudTo;
        const float tFrom = std::min ((float) loudFrom * ft + 0.02f, (float) peakI * ft + 0.012f);
        const float tTo = std::min (std::max ((float) loudTo * ft, a.holdTime + 0.3f), tFrom + 4.0f);
        const int firstStart = std::min (n - 1, (int) (tFrom * sr));
        const int lastStart = std::min (n - frameLen, (int) (tTo * sr));
        struct Fr { float f, conf, w; };
        std::vector<Fr> frames;
        if (lastStart >= firstStart)
        {
            const int count = juce::jlimit (1, 40, (lastStart - firstStart) / std::max (1, (int) (0.015 * sr)) + 1);
            for (int k = 0; k < count; ++k)
            {
                const int st = firstStart + (int) ((double) (lastStart - firstStart) * k / std::max (1, count - 1));
                float conf = 0;
                const float f = detectPitch (x.data() + st, std::min (n - st, frameLen), sr, conf);
                const size_t ei = std::min (env.size() - 1, (size_t) ((st + frameLen / 2) / hop));
                const float level = env[ei] / peak;
                if (f > 24 && conf > 0.75f && level > 0.08f) frames.push_back ({ f, conf, level * conf * conf });
            }
        }
        else if (n > 600)
        {
            float conf = 0; const float f = detectPitch (x.data(), n, sr, conf);
            if (f > 24 && conf > 0.75f) frames.push_back ({ f, conf, conf });
        }
        float totalW = 0; for (auto& fr : frames) totalW += fr.w;
        // vote per pitch class (octave errors of detuned/reese sounds split the votes otherwise),
        // then take the octave that carries most weight within the winning class
        auto midiOf = [] (float f) { return 69.0f + 12.0f * std::log2 (f / 440.0f); };
        auto classDist = [] (float m1, float m2) { float d = std::fmod (std::abs (m1 - m2), 12.0f); return std::min (d, 12.0f - d); };
        float bestVote = 0; float bestMidi = 0;
        for (auto& cand : frames)
        {
            const float mc = midiOf (cand.f);
            float vote = 0;
            for (auto& o : frames) if (classDist (midiOf (o.f), mc) < 0.35f) vote += o.w;
            if (vote > bestVote) { bestVote = vote; bestMidi = mc; }
        }
        {
            float bestOct = 0;
            for (auto& cand : frames)
            {
                const float mc = midiOf (cand.f);
                if (classDist (mc, bestMidi) >= 0.35f) continue;
                float w = 0; for (auto& o : frames) if (std::abs (midiOf (o.f) - mc) < 0.35f) w += o.w;
                if (w > bestOct) { bestOct = w; bestMidi = mc; }
            }
        }
        float bestConf = 0; double sumW = 0, sumM = 0;
        for (auto& o : frames)
        {
            const float mo = midiOf (o.f);
            if (std::abs (mo - bestMidi) < 0.35f) { sumW += o.w; sumM += o.w * mo; bestConf = std::max (bestConf, o.conf); }
        }
        a.pitchConfidence = bestConf;
        const bool dominant = totalW > 0 && bestVote >= 0.35f * totalW;
        a.pitched = ! frames.empty() && dominant && bestConf > 0.8f && sumW > 0;
        if (a.pitched)
        {
            float midi = (float) (sumM / sumW);
            // second pass, tighter: frames from the end of a pitch drop (808s) or a scoop sit a few
            // cents off and would pull the average; the steady part of the note decides
            {
                double w2 = 0, m2 = 0;
                for (auto& o : frames) { const float mo = midiOf (o.f); if (std::abs (mo - midi) < 0.12f) { w2 += o.w; m2 += o.w * mo; } }
                if (w2 > 0.3 * sumW) midi = (float) (m2 / w2);
            }
            const float hz = 440.0f * std::pow (2.0f, (midi - 69.0f) / 12.0f);
            const float fixedHz = correctSubharmonic (x.data(), n, sr, hz);
            if (fixedHz != hz) midi = 69.0f + 12.0f * std::log2 (fixedHz / 440.0f);
            a.f0 = 440.0f * std::pow (2.0f, (midi - 69.0f) / 12.0f);
            a.midiNote = juce::jlimit (12, 120, (int) std::round (midi));
            a.cents = (midi - (float) a.midiNote) * 100.0f;
        }
    }

    // ---- spectral features (FFT 2048)
    juce::dsp::FFT fft (11);
    const int N = 2048;
    std::vector<float> win ((size_t) N), buf ((size_t) N * 2), harm (12, 0.0f);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (kTwoPi * i / (N - 1));
    double cSum = 0, wSum = 0, flatSum = 0; int frames = 0;
    for (int s = 0; s + N <= n && frames < 40; s += N / 2, ++frames)
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        double e = 0;
        for (int i = 0; i < N; ++i) { buf[(size_t) i] = x[(size_t) (s + i)] * win[(size_t) i]; e += buf[(size_t) i] * buf[(size_t) i]; }
        fft.performFrequencyOnlyForwardTransform (buf.data());
        double num = 0, den = 0, logSum = 0, linSum = 0; int cnt = 0;
        for (int k = 1; k < N / 2; ++k)
        {
            const double f = k * sr / N, m = buf[(size_t) k];
            num += f * m; den += m;
            if (f > 100 && f < 8000) { const double pw = m * m + 1e-12; logSum += std::log (pw); linSum += pw; ++cnt; }
        }
        if (den > 0) { cSum += (num / den) * e; wSum += e; }
        if (cnt > 0) flatSum += std::exp (logSum / cnt) / (linSum / cnt) * e;
        if (a.pitched)
            for (int h = 1; h <= 10; ++h)
            {
                const int k = (int) std::round (h * a.f0 * N / sr);
                if (k + 2 >= N / 2) break;
                float m = 0; for (int q = k - 2; q <= k + 2; ++q) if (q > 0) m = std::max (m, buf[(size_t) q]);
                harm[(size_t) h] += (float) (m * e);
            }
    }
    if (wSum > 0) { a.centroid = (float) (cSum / wSum); a.noisiness = juce::jlimit (0.0f, 1.0f, (float) (flatSum / wSum)); }
    if (a.pitched && harm[1] > 0)
    {
        float upper = 0, odd = 0, even = 0;
        for (int h = 2; h <= 10; ++h) { upper += harm[(size_t) h]; (h % 2 ? odd : even) += harm[(size_t) h]; }
        a.harmonicRichness = upper / harm[1];
        a.oddEvenRatio = even > 0 ? odd / even : 10.0f;
    }
    return a;
}

// =================================================================== melodies / loops
std::vector<NoteEvent> transcribeNotes (const std::vector<float>& x, double sr)
{
    std::vector<NoteEvent> notes;
    if (x.size() < (size_t) (0.1 * sr)) return notes;
    // decimate to ~11 kHz for the pitch track (box filter is enough for f0 < 2 kHz)
    const int dec = std::max (1, (int) std::round (sr / 11025.0));
    const double dsr = sr / dec;
    std::vector<float> d (x.size() / (size_t) dec);
    for (size_t i = 0; i < d.size(); ++i) { float s = 0; for (int j = 0; j < dec; ++j) s += x[i * (size_t) dec + (size_t) j]; d[i] = s / (float) dec; }
    const int hop = std::max (1, (int) (0.01 * dsr)), frameLen = (int) (0.075 * dsr);
    const int nF = (int) d.size() / hop;
    std::vector<float> lvl ((size_t) nF, 0.0f), pm ((size_t) nF, -1.0f);
    float peak = 1e-9f;
    for (int f = 0; f < nF; ++f)
    {
        // level from the full-rate signal (20 ms window)
        const size_t a = (size_t) f * (size_t) hop * (size_t) dec, b = std::min (x.size(), a + (size_t) (0.02 * sr));
        double e = 0; for (size_t i = a; i < b; ++i) e += x[i] * x[i];
        lvl[(size_t) f] = (float) std::sqrt (e / std::max<size_t> (1, b - a));
        peak = std::max (peak, lvl[(size_t) f]);
    }
    for (int f = 0; f < nF; ++f)
    {
        if (lvl[(size_t) f] < peak * 0.04f) continue;
        const int st = f * hop;
        const int len = std::min ((int) d.size() - st, frameLen);
        if (len < frameLen / 2) continue;
        float conf = 0; const float hz = detectPitch (d.data() + st, len, dsr, conf);
        if (hz > 24 && conf > 0.7f) pm[(size_t) f] = 69.0f + 12.0f * std::log2 (hz / 440.0f);
    }
    // smooth: median of 5 (ignoring unpitched frames), fixes single-frame octave slips
    std::vector<float> ps (pm);
    for (int f = 0; f < nF; ++f)
    {
        float v[5]; int c = 0;
        for (int k = -2; k <= 2; ++k) { const int g = f + k; if (g >= 0 && g < nF && pm[(size_t) g] > 0) v[c++] = pm[(size_t) g]; }
        if (pm[(size_t) f] > 0 && c >= 3) { std::sort (v, v + c); ps[(size_t) f] = v[c / 2]; }
    }
    // onsets: level jumps (>= +5 dB within 30 ms) above -26 dB
    std::vector<bool> onset ((size_t) nF, false);
    int last = -100;
    for (int f = 3; f < nF; ++f)
    {
        const float before = std::min ({ lvl[(size_t) f - 3], lvl[(size_t) f - 2], lvl[(size_t) f - 1] });
        if (lvl[(size_t) f] > peak * 0.05f && lvl[(size_t) f] > before * 1.8f && f - last > 6) { onset[(size_t) f] = true; last = f; }
    }
    // segmentation
    auto close = [&] (int a, int b)
    {
        if (b - a < 6) return;                                   // < 60 ms
        std::vector<float> v; float vmax = 0;
        for (int f = a; f < b; ++f) { if (ps[(size_t) f] > 0) v.push_back (ps[(size_t) f]); vmax = std::max (vmax, lvl[(size_t) f]); }
        NoteEvent n; n.start = (double) a * hop / dsr; n.end = (double) b * hop / dsr;
        n.velocity = juce::jlimit (0.05f, 1.0f, std::sqrt (vmax / peak));
        if (v.size() >= (size_t) std::max (3, (b - a) / 3))
        {
            std::sort (v.begin(), v.end());
            float m = v[v.size() / 2];
            const size_t sa = (size_t) a * (size_t) hop * (size_t) dec, sb = std::min (x.size(), (size_t) b * (size_t) hop * (size_t) dec);
            const float hz = 440.0f * std::pow (2.0f, (m - 69.0f) / 12.0f);
            const float fixedHz = correctSubharmonic (x.data() + sa, (int) (sb - sa), sr, hz);
            if (fixedHz != hz) m = 69.0f + 12.0f * std::log2 (fixedHz / 440.0f);
            n.midi = juce::jlimit (0, 127, (int) std::round (m));
        }
        else n.midi = -1;
        notes.push_back (n);
    };
    int start = -1, quiet = 0, changeRun = 0; float cur = -1;
    for (int f = 0; f < nF; ++f)
    {
        const bool loud = lvl[(size_t) f] > peak * 0.03f;
        if (start < 0)
        {
            if (loud) { start = f; cur = ps[(size_t) f]; quiet = 0; changeRun = 0; }
            continue;
        }
        if (! loud) { if (++quiet >= 4) { close (start, f - quiet + 1); start = -1; } continue; }
        quiet = 0;
        if (onset[(size_t) f] && f - start >= 6) { close (start, f); start = f; cur = ps[(size_t) f]; changeRun = 0; continue; }
        const float p = ps[(size_t) f];
        if (p > 0 && cur <= 0) cur = p;
        if (p > 0 && cur > 0 && std::abs (p - cur) > 0.6f && std::abs (std::abs (p - cur) - 12.0f) > 0.6f)
        {
            if (++changeRun >= 4) { const int ns = f - changeRun + 1; close (start, ns); start = ns; cur = p; changeRun = 0; }
        }
        else changeRun = 0;
    }
    if (start >= 0) close (start, nF);
    return notes;
}

// the level-based onset can be up to ~30 ms late: walk back to where the attack really starts
static double refineOnset (const std::vector<float>& x, double sr, double t, double earliest)
{
    const int w = std::max (8, (int) (0.002 * sr));
    const long from = std::max ((long) (std::max (earliest, t - 0.045) * sr), 0L), to = std::min ((long) x.size() - w, (long) ((t + 0.03) * sr));
    if (to <= from + 4 * w) return t;
    std::vector<float> e;
    for (long i = from; i < to; i += w)
    {
        double q = 0; for (int j = 0; j < w; ++j) q += x[(size_t) (i + j)] * x[(size_t) (i + j)];
        e.push_back ((float) std::sqrt (q / w));
    }
    // steepest rise, then back to the last local minimum before it
    size_t best = 1; float rise = 0;
    for (size_t k = 1; k < e.size(); ++k) if (e[k] - e[k - 1] > rise) { rise = e[k] - e[k - 1]; best = k; }
    size_t k = best - 1;
    while (k > 0 && e[k - 1] <= e[k] * 1.02f) --k;
    return (double) (from + (long) k * w) / sr;
}

static std::vector<float> cutNote (const std::vector<float>& x, double sr, const std::vector<NoteEvent>& notes, size_t i)
{
    const double total = (double) x.size() / sr;
    const double nextStart = i + 1 < notes.size() ? notes[i + 1].start : total;
    const size_t a = (size_t) std::max (0.0, (notes[i].start - 0.002) * sr);
    const size_t b = std::min (x.size(), (size_t) (std::min (nextStart - 0.003, notes[i].start + 3.0) * sr));
    if (b <= a + (size_t) (0.05 * sr)) return {};
    std::vector<float> cut (x.begin() + (long) a, x.begin() + (long) b);
    const int fade = std::min ((int) cut.size() / 4, (int) (0.008 * sr));
    for (int k = 0; k < fade; ++k) cut[cut.size() - 1 - (size_t) k] *= (float) k / (float) fade;
    float pk = 0; for (auto v : cut) pk = std::max (pk, std::abs (v));
    if (pk > 0) for (auto& v : cut) v /= pk;
    return cut;
}

bool extractNoteFromLoop (std::vector<float>& mono, double sr, std::vector<NoteEvent>& notes, int& chosen, std::vector<NoteCut>* extras)
{
    chosen = -1;
    notes = transcribeNotes (mono, sr);
    const double total = (double) mono.size() / sr;
    if (total < 1.2 || notes.size() < 2) return false;
    // is this a melody/loop? several attacks, or clearly different pitches
    int attacks = 0, pitchedNotes = 0; std::vector<int> pitches;
    double pitchedTime = 0;
    for (size_t i = 0; i < notes.size(); ++i)
    {
        if (i > 0 && notes[i].start - notes[i - 1].end < 0.03 && notes[i].midi == notes[i - 1].midi && notes[i].midi >= 0) continue;
        ++attacks;
        if (notes[i].midi >= 0 && notes[i].end - notes[i].start > 0.1) { ++pitchedNotes; pitchedTime += notes[i].end - notes[i].start; if (std::find (pitches.begin(), pitches.end(), notes[i].midi) == pitches.end()) pitches.push_back (notes[i].midi); }
    }
    const bool loop = attacks >= 3 || (pitches.size() >= 2 && pitchedTime > 0.4 * total);
    if (! loop) return false;
    // exact note starts (also makes the MIDI export tighter)
    for (size_t i = 0; i < notes.size(); ++i)
        notes[i].start = refineOnset (mono, sr, notes[i].start, i > 0 ? notes[i - 1].start + 0.02 : 0.0);
    for (size_t i = 0; i + 1 < notes.size(); ++i) notes[i].end = std::min (notes[i].end, notes[i + 1].start);

    // most frequent pitch (by time) = the "home" note (the first note of a loop counts a bit more:
    // loops usually start on their root)
    std::map<int, double> timeOn;
    for (size_t i = 0; i < notes.size(); ++i) if (notes[i].midi >= 0) timeOn[notes[i].midi] += (notes[i].end - notes[i].start) * (i == 0 ? 1.25 : 1.0);
    int home = -1; double ht = 0; for (auto& [m, t] : timeOn) if (t > ht) { ht = t; home = m; }
    auto rmsAt = [&] (double t0, double t1)
    {
        const size_t a = (size_t) (juce::jlimit (0.0, total, t0) * sr), b = std::min (mono.size(), (size_t) (juce::jlimit (0.0, total, t1) * sr));
        double e = 0; for (size_t i = a; i < b; ++i) e += mono[i] * mono[i];
        return std::sqrt (e / (double) std::max<size_t> (1, b - a));
    };
    struct Cand { int i; double sc; int midi = -1; float conf = 0; };
    std::vector<Cand> cands;
    for (size_t i = 0; i < notes.size(); ++i)
    {
        const auto& n = notes[i];
        if (n.midi < 0) continue;
        const double nextStart = i + 1 < notes.size() ? notes[i + 1].start : total;
        const double len = std::min (2.5, nextStart - n.start);
        // a note that starts while the previous one still rings (or under reverb) makes a muddy one-shot
        const double bleed = n.start > 0.01 ? rmsAt (n.start - 0.03, n.start - 0.002) / std::max (1e-9, rmsAt (n.start, n.start + 0.1)) : 0.0;
        cands.push_back ({ (int) i, std::min (len, 1.5) * std::sqrt ((double) n.velocity) * (n.midi == home ? 1.6 : 1.0) / (1.0 + 3.0 * bleed) });
    }
    std::sort (cands.begin(), cands.end(), [] (const Cand& a, const Cand& b) { return a.sc > b.sc; });
    // verify the best ones with the full analysis: the cut must clearly sit on the transcribed note
    std::vector<Cand> verified;
    for (size_t k = 0; k < std::min<size_t> (16, cands.size()); ++k)
    {
        auto c = cands[k];
        auto cut = cutNote (mono, sr, notes, (size_t) c.i);
        if (cut.empty()) continue;
        const auto an = analyseSound (cut, sr);
        const int m = notes[(size_t) c.i].midi;
        if (! an.pitched) c.sc *= 0.3;
        else if (an.midiNote != m) c.sc *= (an.midiNote % 12 == m % 12 ? 0.6 : 0.3);
        c.sc *= 0.5 + 0.5 * an.pitchConfidence;
        c.midi = an.pitched && an.midiNote == m ? m : -1; c.conf = an.pitchConfidence;
        verified.push_back (c);
    }
    if (verified.empty()) return false;
    std::sort (verified.begin(), verified.end(), [] (const Cand& a, const Cand& b) { return a.sc > b.sc; });
    chosen = verified.front().i;
    // further clean notes at other pitches: the matcher checks the patch on them too, so the
    // one-shot also sounds right away from its root key
    // (measured on 29 loops: matching several notes at once did not make the one-shot or the
    //  replayed loop more similar, and it hurt bright plucks whose timbre changes with pitch;
    //  therefore only on request)
    if (extras != nullptr && juce::SystemStats::getEnvironmentVariable ("ECHOFORM_MULTINOTE", {}).isNotEmpty())
    {
        extras->clear();
        std::vector<int> used { notes[(size_t) chosen].midi };
        for (size_t k = 1; k < verified.size() && extras->size() < 2; ++k)
        {
            const auto& c = verified[k];
            if (c.midi < 0 || c.sc < 0.35 * verified.front().sc) continue;
            bool far = true; for (int u : used) if (std::abs (u - c.midi) < 3) far = false;
            if (! far || std::abs (c.midi - used.front()) > 24) continue;
            auto cut = cutNote (mono, sr, notes, (size_t) c.i);
            if (cut.size() < (size_t) (0.12 * sr)) continue;
            used.push_back (c.midi);
            extras->push_back ({ std::move (cut), c.midi });
        }
    }
    mono = cutNote (mono, sr, notes, (size_t) chosen);
    return ! mono.empty();
}

void measureStereo (const juce::AudioBuffer<float>& b, double sr, float& sideRatio, float& highShare)
{
    sideRatio = 0; highShare = 1;
    const int n = b.getNumSamples();
    if (n < 64) return;
    Svf h1, h2; h1.set (150.0f, 0.0f, (float) sr); h2.set (150.0f, 0.0f, (float) sr);
    double em = 0, es = 0, eh = 0;
    const bool st = b.getNumChannels() > 1;
    for (int i = 0; i < n; ++i)
    {
        const float l = b.getSample (0, i), r = st ? b.getSample (1, i) : l;
        const float m = 0.5f * (l + r), sd = 0.5f * (l - r);
        float lp, bp, hp, lp2, bp2, hp2;
        h1.process (m, lp, bp, hp); h2.process (hp, lp2, bp2, hp2);
        em += (double) m * m; es += (double) sd * sd; eh += (double) hp2 * hp2;
    }
    if (em <= 1e-12) return;
    sideRatio = (float) std::sqrt (es / em);
    highShare = (float) std::sqrt (eh / em);
}

double tempoFromName (const juce::String& name)
{
    auto toks = juce::StringArray::fromTokens (name.toLowerCase().replaceCharacters ("- .()", "_____"), "_", "");
    for (auto& t : toks)
        if (t.endsWith ("bpm")) { const double v = t.dropLastCharacters (3).getDoubleValue(); if (v >= 50 && v <= 220) return v; }
    for (int i = 0; i < toks.size(); ++i)
        if (toks[i] == "bpm" && i > 0) { const double v = toks[i - 1].getDoubleValue(); if (v >= 50 && v <= 220) return v; }
    for (auto& t : toks)
        if (t.containsOnly ("0123456789") && t.length() >= 2 && t.length() <= 3) { const double v = t.getDoubleValue(); if (v >= 60 && v <= 200) return v; }
    return 0;
}

juce::String SoundAnalysis::describe() const
{
    if (! valid) return T ("Keine verwertbaren Audiodaten.");
    juce::String s;
    if (pitched)
        s << T ("Tonhöhe: ") << juce::MidiMessage::getMidiNoteName (midiNote, true, true, 3)
          << " (" << juce::String (f0, 1) << " Hz, " << (cents >= 0 ? "+" : "") << juce::roundToInt (cents) << " ct)\n";
    else
        s << T ("Tonhöhe: keine eindeutige (geräuschhaft)\n");
    s << T ("Länge: ") << juce::String (duration, 2) << " s   Attack: " << juce::roundToInt (attack * 1000) << " ms\n";
    s << "Sustain: " << juce::roundToInt (sustain * 100) << " %   Release: " << juce::String (release, 2) << " s\n";
    s << T ("Helligkeit: ") << juce::roundToInt (centroid) << " Hz   " << T ("Geräuschanteil: ") << juce::roundToInt (noisiness * 100) << " %";
    return s;
}

// =============================================================== spectral distance
struct Spectro
{
    static constexpr int order = 10, N = 1 << order, hop = 256, bands = 40;
    juce::dsp::FFT fft { order };
    std::vector<float> win, buf;
    std::vector<std::vector<std::pair<int, float>>> mel;

    Spectro (double sr)
    {
        win.resize (N); buf.resize (N * 2);
        for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (kTwoPi * i / (N - 1));
        auto hzToMel = [] (double f) { return 2595.0 * std::log10 (1.0 + f / 700.0); };
        auto melToHz = [] (double m) { return 700.0 * (std::pow (10.0, m / 2595.0) - 1.0); };
        const double lo = hzToMel (40.0), hi = hzToMel (std::min (16000.0, sr * 0.45));
        std::vector<double> edges;
        for (int b = 0; b < bands + 2; ++b) edges.push_back (melToHz (lo + (hi - lo) * b / (bands + 1)));
        mel.resize (bands);
        for (int b = 0; b < bands; ++b)
        {
            for (int k = 1; k < N / 2; ++k)
            {
                const double f = k * sr / N;
                double w = 0;
                if (f > edges[(size_t) b] && f <= edges[(size_t) b + 1]) w = (f - edges[(size_t) b]) / (edges[(size_t) b + 1] - edges[(size_t) b]);
                else if (f > edges[(size_t) b + 1] && f < edges[(size_t) b + 2]) w = (edges[(size_t) b + 2] - f) / (edges[(size_t) b + 2] - edges[(size_t) b + 1]);
                if (w > 0) mel[(size_t) b].push_back ({ k, (float) w });
            }
            if (mel[(size_t) b].empty()) mel[(size_t) b].push_back ({ std::max (1, (int) std::round (edges[(size_t) b + 1] * N / sr)), 1.0f });
        }
    }

    // melDb: frames*bands, loud: frames
    void compute (const float* x, int n, float gain, std::vector<float>& melDb, std::vector<float>& loud)
    {
        const int frames = std::max (1, n / hop);
        melDb.assign ((size_t) frames * bands, -120.0f);
        loud.assign ((size_t) frames, -120.0f);
        for (int f = 0; f < frames; ++f)
        {
            const int s = f * hop - N / 2;
            double e = 0;
            for (int i = 0; i < N; ++i)
            {
                const int k = s + i;
                const float v = (k >= 0 && k < n) ? x[k] * gain : 0.0f;
                buf[(size_t) i] = v * win[(size_t) i];
                e += v * v;
            }
            std::fill (buf.begin() + N, buf.end(), 0.0f);
            loud[(size_t) f] = 10.0f * std::log10 ((float) (e / N) + 1e-10f);
            fft.performFrequencyOnlyForwardTransform (buf.data());
            for (int b = 0; b < bands; ++b)
            {
                double p = 0;
                for (auto& [k, w] : mel[(size_t) b]) p += (double) buf[(size_t) k] * buf[(size_t) k] * w;
                melDb[(size_t) f * bands + (size_t) b] = 10.0f * std::log10 ((float) p + 1e-10f);
            }
        }
    }
};

// =============================================================== matcher implementation
struct Gene { const ParamDef* def; juce::NormalisableRange<float> range; };

struct SoundMatcher::Impl
{
    std::vector<float> target, full;           // analysis-rate target, full-rate original
    double sr = analysisRate, fullSr = 44100.0;
    SoundAnalysis analysis;
    std::map<juce::String, float> base;
    std::vector<Gene> genes;
    int quality = 1, note = 60, hold = 0;
    float targetRms = 0, targetMax = 0, loudMax = 0;
    std::vector<float> tMel, tLoud, frameW;
    // further notes of a loop (other pitches): the patch must fit them too
    struct Extra { std::vector<float> x; int note = 60, hold = 0; float rms = 0, tMax = 0, lMax = 0; std::vector<float> mel, loud, frameW; };
    std::vector<Extra> extras;

    struct Worker { std::unique_ptr<Spectro> spec; std::vector<float> render, mel, loud; };

    std::map<juce::String, float> toValues (const std::vector<float>& g) const
    {
        auto v = base;
        for (size_t i = 0; i < genes.size(); ++i)
        {
            float real = genes[i].range.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, g[i]));
            real = genes[i].range.snapToLegalValue (real);
            v[genes[i].def->id] = real;
        }
        return v;
    }

    std::vector<float> fromValues (const std::map<juce::String, float>& v) const
    {
        std::vector<float> g (genes.size());
        for (size_t i = 0; i < genes.size(); ++i)
        {
            auto it = v.find (genes[i].def->id);
            const float real = it != v.end() ? it->second : genes[i].def->def;
            g[i] = genes[i].range.convertTo0to1 (juce::jlimit (genes[i].range.start, genes[i].range.end, real));
        }
        return g;
    }

    Wavetable::Ptr resynthTable;            // only for the resynthesis family
    std::map<juce::String, float> resynthBase;

    float lossFor (const std::map<juce::String, float>& values, Worker& w, const Wavetable* table = nullptr) const
    {
        const ValueGetter get = [&values] (const char* id)
        {
            auto it = values.find (id);
            if (it != values.end()) return it->second;
            auto* d = findDef (id); return d ? d->def : 0.0f;
        };
        auto p = makeSynthParams (get);
        p.drift = 0; p.glide = 0; p.velSens = 0; p.lfoSync = false; p.voiceMode = 0;
        p.lfoDelay = 0; p.level = 0;
        if (table != nullptr && p.oscAType == 1 && p.oscATable == customWavetableIndex()) p.tableA = table;
        float loss = noteLoss (p, w, target, note, hold, targetRms, tMel, tLoud, frameW, targetMax, loudMax);
        if (loss >= 10.0f) return loss;
        if (! extras.empty())
        {
            float sum = 0;
            for (auto& x : extras) sum += noteLoss (p, w, x.x, x.note, x.hold, x.rms, x.mel, x.loud, x.frameW, x.tMax, x.lMax);
            loss = (loss + 0.5f * sum) / (1.0f + 0.5f * (float) extras.size());
        }
        // a pitch envelope that stays on (mod sustain > 0) shifts the note permanently: the patch
        // would no longer play the pitch of the key it is triggered with. Penalise it.
        const float sustainedShift = std::abs (p.pitchEnv * std::abs (p.pitchEnv) * 48.0f * p.modS);
        return loss + 0.25f * std::max (0.0f, sustainedShift - 0.1f);
    }

    float noteLoss (const SynthParams& p, Worker& w, const std::vector<float>& tgt, int nt, int hd, float tRms,
                    const std::vector<float>& tm, const std::vector<float>& tl, const std::vector<float>& fw, float tMax, float lMax) const
    {
        const int n = (int) tgt.size();
        w.render.resize ((size_t) n);
        SynthEngine::renderNote (p, nt, 0.8f, hd, n, sr, w.render.data());
        double e = 0; for (auto v : w.render) e += (double) v * v;
        const float rms = (float) std::sqrt (e / std::max (1, n));
        if (! std::isfinite (rms) || rms < 1e-6f) return 10.0f;
        const float gain = std::min (1000.0f, tRms / rms);
        w.spec->compute (w.render.data(), n, gain, w.mel, w.loud);
        const float floorDb = tMax - 80.0f, loudFloor = lMax - 60.0f;
        double specSum = 0, envSum = 0, wSum = 0;
        const size_t frames = std::min (tl.size(), w.loud.size());
        for (size_t f = 0; f < frames; ++f)
        {
            double d = 0;
            for (int b = 0; b < Spectro::bands; ++b)
            {
                const size_t k = f * Spectro::bands + (size_t) b;
                d += std::abs (std::max (tm[k], floorDb) - std::max (w.mel[k], floorDb));
            }
            specSum += fw[f] * d / Spectro::bands;
            wSum += fw[f];
            envSum += std::abs (std::max (tl[f], loudFloor) - std::max (w.loud[f], loudFloor));
        }
        const float spec = (float) (specSum / std::max (1e-9, wSum)) / 20.0f;
        const float env  = (float) (envSum / std::max<size_t> (1, frames)) / 20.0f;
        return spec + 0.5f * env;
    }
};

SoundMatcher::SoundMatcher() : juce::Thread ("Echoform Sound Matcher"), impl (std::make_unique<Impl>()) {}
SoundMatcher::~SoundMatcher() { stopThread (8000); }

int SoundMatcher::lossToScore (float loss) { return juce::jlimit (0, 100, juce::roundToInt (100.0f * std::exp (-1.6f * loss))); }

void SoundMatcher::cancel() { signalThreadShouldExit(); stopThread (8000); }

std::vector<MatchCandidate> SoundMatcher::results() const
{
    std::lock_guard<std::mutex> l (resultLock); return resultList;
}

static std::vector<float> resampleTo (const std::vector<float>& x, double fromSr, double toSr)
{
    if (std::abs (fromSr - toSr) < 1.0) return x;
    std::vector<float> src = x;
    if (toSr < fromSr)
    {
        // anti-alias: 4 cascaded one-pole-pairs (cheap but adequate for analysis)
        juce::IIRFilter f1, f2;
        auto c = juce::IIRCoefficients::makeLowPass (fromSr, toSr * 0.45);
        f1.setCoefficients (c); f2.setCoefficients (c);
        f1.processSamples (src.data(), (int) src.size());
        f2.processSamples (src.data(), (int) src.size());
    }
    const double ratio = fromSr / toSr;
    const int outN = (int) (src.size() / ratio);
    std::vector<float> out ((size_t) std::max (0, outN));
    juce::LagrangeInterpolator li;
    li.process (ratio, src.data(), out.data(), outN, (int) src.size(), 0);
    return out;
}

void SoundMatcher::start (const std::vector<float>& mono, double sampleRate, const SoundAnalysis& analysis,
                          const std::map<juce::String, float>& currentValues, int quality, const std::vector<NoteCut>& extraNotes)
{
    cancel();
    auto& I = *impl;
    // short or bright/noisy sounds (hats, snares, claps, FX) are matched at full bandwidth,
    // long tonal sounds at half rate (cheaper, their energy sits below 10 kHz anyway)
    const bool wide = analysis.duration < 1.0f || analysis.centroid > 2500.0f || ! analysis.pitched;
    I.sr = wide ? 44100.0 : analysisRate;
    I.target = resampleTo (mono, sampleRate, I.sr);
    const double maxLen = wide ? 2.0 : 3.0;
    if (I.target.size() > (size_t) (I.sr * maxLen)) I.target.resize ((size_t) (I.sr * maxLen));
    I.full.assign (mono.begin(), mono.begin() + (long) std::min (mono.size(), (size_t) (sampleRate * maxLen)));
    I.fullSr = sampleRate;
    I.analysis = analysis; I.base = currentValues; I.quality = quality;
    I.resynthTable = nullptr; I.resynthBase.clear();
    I.note = analysis.pitched ? analysis.midiNote : 60;
    I.base["uniVoices"] = 1;                 // unison is not part of the search (pitch stays unambiguous)
    I.base["oscAOct"] = 0; I.base["oscASemi"] = 0; I.base["oscAFine"] = analysis.pitched ? analysis.cents : 0.0f;
    I.hold = std::min ((int) I.target.size(), std::max (64, (int) (analysis.holdTime * I.sr)));
    I.genes.clear();
    for (auto& d : paramDefs()) if (d.searchable) I.genes.push_back ({ &d, rangeFor (d) });

    // target features
    double e = 0; for (auto v : I.target) e += (double) v * v;
    I.targetRms = (float) std::sqrt (e / std::max<size_t> (1, I.target.size()));
    Spectro sp (I.sr);
    sp.compute (I.target.data(), (int) I.target.size(), 1.0f, I.tMel, I.tLoud);
    I.targetMax = *std::max_element (I.tMel.begin(), I.tMel.end());
    I.loudMax = *std::max_element (I.tLoud.begin(), I.tLoud.end());
    I.frameW.resize (I.tLoud.size());
    for (size_t f = 0; f < I.tLoud.size(); ++f)
        I.frameW[f] = 0.2f + 0.8f * juce::jlimit (0.0f, 1.0f, (I.tLoud[f] - (I.loudMax - 50.0f)) / 50.0f);

    I.extras.clear();
    if (analysis.pitched)
        for (auto& en : extraNotes)
        {
            Impl::Extra x;
            x.x = resampleTo (en.audio, sampleRate, I.sr);
            if (x.x.size() > (size_t) (I.sr * 1.5)) x.x.resize ((size_t) (I.sr * 1.5));
            if (x.x.size() < 2048) continue;
            const auto ea = analyseSound (en.audio, sampleRate);
            x.note = en.midi;
            x.hold = std::min ((int) x.x.size(), std::max (64, (int) (ea.holdTime * I.sr)));
            double ee = 0; for (auto v : x.x) ee += (double) v * v;
            x.rms = (float) std::sqrt (ee / (double) x.x.size());
            sp.compute (x.x.data(), (int) x.x.size(), 1.0f, x.mel, x.loud);
            x.tMax = *std::max_element (x.mel.begin(), x.mel.end());
            x.lMax = *std::max_element (x.loud.begin(), x.loud.end());
            x.frameW.resize (x.loud.size());
            for (size_t f = 0; f < x.loud.size(); ++f) x.frameW[f] = 0.2f + 0.8f * juce::jlimit (0.0f, 1.0f, (x.loud[f] - (x.lMax - 50.0f)) / 50.0f);
            I.extras.push_back (std::move (x));
        }

    progressValue = 0; bestScoreValue = 0;
    { std::lock_guard<std::mutex> l (resultLock); resultList.clear(); }
    ++version;
    startThread (juce::Thread::Priority::low);
}

float SoundMatcher::evaluate (const std::map<juce::String, float>& values)
{
    Impl::Worker w; w.spec = std::make_unique<Spectro> (impl->sr);
    return impl->lossFor (values, w);
}

// ---------------------------------------------------------------- 808 pitch drop
// Many 808s / kicks start several semitones above their note and fall within tens of ms: that
// "knock" carries much of the punch. The instantaneous pitch is read from the zero crossings of the
// low-passed reference and fitted with  semis(t) = amt * exp(-t / tau).
struct PitchDrop { float amt = 0, tau = 0.04f, curve = 1; std::vector<float> t, semis; };   // fitted curve + measured track
static PitchDrop fitPitchDrop (const std::vector<float>& x, double sr, float f0)
{
    PitchDrop res;
    if (f0 < 20.0f || f0 > 400.0f || x.size() < (size_t) (sr * 0.05)) return res;
    const int n = (int) std::min (x.size(), (size_t) (sr * 0.6));
    std::vector<float> y (x.begin(), x.begin() + n);
    juce::IIRFilter l1, l2;
    const auto lc = juce::IIRCoefficients::makeLowPass (sr, std::min (1500.0, (double) f0 * 9.0));
    l1.setCoefficients (lc); l2.setCoefficients (lc);
    l1.processSamples (y.data(), n); l2.processSamples (y.data(), n);
    double mean = 0; for (auto v : y) mean += v; mean /= n;
    for (auto& v : y) v -= (float) mean;
    std::vector<double> cross;
    for (int i = 1; i < n; ++i)
        if (y[(size_t) i - 1] < 0 && y[(size_t) i] >= 0)
            cross.push_back ((i - 1 + y[(size_t) i - 1] / (y[(size_t) i - 1] - y[(size_t) i])) / sr);
    std::vector<float> ts, ss;
    for (size_t k = 1; k < cross.size(); ++k)
    {
        const double per = cross[k] - cross[k - 1];
        if (per <= 0) continue;
        const float semis = 12.0f * std::log2 ((float) (1.0 / per) / f0);
        if (semis < -3.0f || semis > 30.0f) continue;
        ts.push_back ((float) (0.5 * (cross[k] + cross[k - 1]))); ss.push_back (semis);
    }
    if (ts.size() < 4) return res;
    double e0 = 0; for (auto v : ss) e0 += (double) v * v;
    double bestE = e0; PitchDrop best;
    for (float curve : { 1.0f, 1.5f, 2.0f, 2.5f, 3.0f, 4.0f })
        for (int k = 0; k < 48; ++k)
        {
            const float tau = 0.004f * std::pow (75.0f, (float) k / 47.0f);     // 4 ms .. 300 ms
            auto shape = [&] (float t) { return std::exp (-std::pow (t / tau, curve)); };
            double se = 0, ee = 0;
            for (size_t i = 0; i < ts.size(); ++i) { const double e = shape (ts[i]); se += ss[i] * e; ee += e * e; }
            if (ee <= 1e-9) continue;
            const float amt = (float) juce::jlimit (0.0, 24.0, se / ee);
            double err = 0;
            for (size_t i = 0; i < ts.size(); ++i) { const double r = ss[i] - amt * shape (ts[i]); err += std::min (r * r, 36.0); }
            if (err < bestE * 0.98) { bestE = err; best.amt = amt; best.tau = tau; best.curve = curve; }
        }
    if (best.amt >= 0.7f && bestE < 0.5 * e0) { res = best; res.t = ts; res.semis = ss; }
    return res;
}

// ---------------------------------------------------------------- resynthesis wavetable
// Single cycles are cut out of the reference along its whole length and stored as wavetable
// frames. The modulation envelope (instant attack, exponential decay) then scans the table
// from the first to the last cycle in exactly the original timing; amplitude stays in the frames.
static float modEnvToTime (float p, float modD) { return -modD / 4.6f * std::log (std::max (p, 1.0e-4f)); }

static Wavetable::Ptr buildResynthTable (const std::vector<float>& x, double sr, const SoundAnalysis& A,
                                         float modD, int K, PitchDrop drop = {})
{
    const int n = (int) x.size();
    const int W = Wavetable::size;
    std::vector<std::vector<float>> cycles ((size_t) K, std::vector<float> ((size_t) W, 0.0f));
    std::vector<float> prev;
    float lastF = A.f0;
    for (int f = K - 1; f >= 0; --f)
    {
        const float pos = (float) f / (float) (K - 1);
        // the first frame starts at the very beginning: it carries the click / knock of the attack
        const float t = f == 0 ? 0.0f : std::max (0.002f, modEnvToTime (pos, modD));
        int s = (int) (t * sr);
        // local pitch (follows glides), fall back to the previous / global value
        float conf = 0;
        if (s + (int) (0.075 * sr) < n)
        {
            const float lf = detectPitch (x.data() + s, (int) (0.075 * sr), sr, conf);
            if (lf > 20 && conf > 0.6f && std::abs (std::log2 (lf / A.f0)) < 1.5f) lastF = lf;
        }
        // during the pitch drop the cycles are cut at the falling pitch the synth will play there
        // (the measured pitch track, so every frame holds whole periods)
        if (drop.amt > 0 && t < 5.0f * drop.tau && ! drop.t.empty())
        {
            float semis = drop.semis.front();
            for (size_t k = 1; k < drop.t.size(); ++k)
                if (drop.t[k] >= t) { const float w = juce::jlimit (0.0f, 1.0f, (t - drop.t[k - 1]) / std::max (1e-4f, drop.t[k] - drop.t[k - 1])); semis = drop.semis[k - 1] + w * (drop.semis[k] - drop.semis[k - 1]); break; }
                else semis = drop.semis[k];
            if (t < drop.t.front()) semis = drop.semis.front();
            lastF = A.f0 * std::pow (2.0f, std::max (0.0f, semis) / 12.0f);
        }
        const double P = sr / std::max (20.0f, lastF);
        if (s + 2.0 * P + 2 >= n) s = std::max (0, (int) (n - 2.0 * P - 3));
        if (s + 2.0 * P + 2 >= n) continue;                       // shorter than two periods: leave silent
        std::vector<float> c ((size_t) W);
        for (int i = 0; i < W; ++i)
        {
            float v = 0;
            const int reps = t < 0.06f ? 1 : 2;        // early frames: one period only (the attack changes fast)
            for (int rep = 0; rep < reps; ++rep)
            {
                const double q = s + rep * P + (double) i * P / W;
                const int qi = (int) q; const float fr = (float) (q - qi);
                v += x[(size_t) qi] * (1 - fr) + x[(size_t) qi + 1] * fr;
            }
            c[(size_t) i] = v / (float) reps;
        }
        // align phase with the neighbouring frame so that crossfades between frames do not cancel
        if (! prev.empty())
        {
            auto corr = [&] (int sh) { double acc = 0; for (int i = 0; i < W; i += 2) acc += (double) prev[(size_t) i] * c[(size_t) ((i + sh) % W)]; return acc; };
            int best = 0; double bv = -1e30;
            for (int sh = 0; sh < W; sh += 8) { const double v = corr (sh); if (v > bv) { bv = v; best = sh; } }
            const int c0 = best;
            for (int sh = c0 - 8; sh <= c0 + 8; ++sh) { const int ss = (sh + W) % W; const double v = corr (ss); if (v > bv) { bv = v; best = ss; } }
            std::rotate (c.begin(), c.begin() + best, c.end());
        }
        prev = c;
        cycles[(size_t) f] = std::move (c);
    }
    return Wavetable::fromCycles (cycles, juce::String::fromUTF8 ("Resynthese"));
}

void SoundMatcher::run()
{
    auto& I = *impl;
    const int D = (int) I.genes.size();
    if (I.target.size() < 512 || D == 0) { progressValue = 1; return; }

    std::mt19937 rng (12345u + (unsigned) I.target.size());
    std::normal_distribution<float> gauss (0.0f, 1.0f);
    std::uniform_real_distribution<float> uni (0.0f, 1.0f);

    const int nThreads = juce::jlimit (1, 8, (int) std::thread::hardware_concurrency() - 1);
    std::vector<Impl::Worker> workers ((size_t) nThreads);
    for (auto& w : workers) w.spec = std::make_unique<Spectro> (I.sr);

    // family 0 = free synth patch, family 1 = resynthesis wavetable
    struct Ind { std::vector<float> g; float loss = 1e9f; int family = 0; };
    auto valuesOf = [&] (const Ind& ind)
    {
        auto v = ind.family == 1 ? I.resynthBase : I.base;
        for (size_t i = 0; i < I.genes.size(); ++i)
        {
            float real = I.genes[i].range.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, ind.g[i]));
            v[I.genes[i].def->id] = I.genes[i].range.snapToLegalValue (real);
        }
        return v;
    };
    auto evalBatch = [&] (std::vector<Ind>& pop)
    {
        std::atomic<size_t> next { 0 };
        std::vector<std::thread> ts;
        for (int t = 0; t < nThreads; ++t)
            ts.emplace_back ([&, t]
            {
                for (size_t i; (i = next.fetch_add (1)) < pop.size();)
                {
                    if (threadShouldExit()) return;
                    pop[i].loss = I.lossFor (valuesOf (pop[i]), workers[(size_t) t], pop[i].family == 1 ? I.resynthTable.get() : nullptr);
                }
            });
        for (auto& t : ts) t.join();
    };
    auto idx = [&] (const char* id) { for (int i = 0; i < D; ++i) if (juce::String (I.genes[(size_t) i].def->id) == id) return i; return -1; };

    const auto& A = I.analysis;
    // ---- 808 pitch drop: measured, not searched (both families get it)
    PitchDrop drop = A.pitched && juce::SystemStats::getEnvironmentVariable ("ECHOFORM_NODROP", {}).isEmpty() ? fitPitchDrop (I.full, I.fullSr, A.f0) : PitchDrop {};
    I.base["dropAmt"] = drop.amt; I.base["dropTime"] = drop.tau; I.base["dropCurve"] = drop.curve;
    if (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_DEBUG", {}).isNotEmpty())
        std::cerr << "pitch drop " << drop.amt << " st, tau " << drop.tau * 1000.0f << " ms, curve " << drop.curve << "\n";
    // ---- family 0 seed: heuristic from the analysis
    auto seedVals = I.base;
    seedVals["oscAWave"] = ! A.pitched ? 0.5f : (A.harmonicRichness < 0.06f ? 0.0f : (A.oddEvenRatio > 3.0f ? 0.75f : 0.5f));
    seedVals["oscANoise"] = A.pitched ? juce::jlimit (0.0f, 0.6f, (A.noisiness - 0.05f) * 2.0f) : 0.85f;
    seedVals["oscBNoise"] = 0; seedVals["oscMix"] = 0.0f; seedVals["subLevel"] = 0; seedVals["fmAmount"] = 0;
    seedVals["fmEnv"] = 0; seedVals["pitchEnv"] = 0; seedVals["waveEnv"] = 0; seedVals["mixEnv"] = 0;
    seedVals["fltMode"] = 0; seedVals["cutoff"] = juce::jlimit (150.0f, 18000.0f, A.centroid * 3.0f);
    seedVals["reso"] = 0.1f; seedVals["fltEnv"] = 0; seedVals["fltDrive"] = 0;
    seedVals["ampA"] = A.attack; seedVals["ampD"] = A.decay; seedVals["ampS"] = A.sustain; seedVals["ampR"] = A.release;
    seedVals["modA"] = A.attack; seedVals["modD"] = A.decay * 0.5f; seedVals["modS"] = 0; seedVals["modR"] = A.release;
    seedVals["lfoPitch"] = 0; seedVals["lfoFilter"] = 0; seedVals["lfoAmp"] = 0;
    const auto seedG = I.fromValues (seedVals);

    // ---- family 1: resynthesis (tonal sounds only)
    const bool tonal = A.pitched && A.pitchConfidence > 0.85f;   // (flatness is no use here: a pure 808 sine looks "flat" above 100 Hz)
    std::vector<float> resynthSeed;
    std::vector<int> resynthActive;
    if (tonal)
    {
        const float tEnd = (float) I.target.size() / (float) I.sr;
        const int K = 48;
        const float modD = juce::jlimit (0.02f, 14.0f, 4.6f * tEnd / std::log (2.0f * (K - 1)));
        // cycles are taken from the full-rate original: the table keeps the complete top end
        I.resynthTable = buildResynthTable (I.full, I.fullSr, A, modD, K, drop);
        I.resynthBase = I.base;
        auto& b = I.resynthBase;
        // keep the pitch drop only where it really recreates the sound better (a sample that was cut
        // in the middle of its drop, for example, does not follow the curve)
        auto decideDrop = [&] (std::map<juce::String, float> v)
        {
            if (drop.amt <= 0) return;
            Impl::Worker w; w.spec = std::make_unique<Spectro> (I.sr);
            const float withDrop = I.lossFor (v, w, I.resynthTable.get());
            auto plain = buildResynthTable (I.full, I.fullSr, A, modD, K);
            v["dropAmt"] = 0;
            const float without = I.lossFor (v, w, plain.get());
            if (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_DEBUG", {}).isNotEmpty())
                std::cerr << "drop decision: with " << withDrop << " without " << without << "\n";
            if (without < withDrop * 0.97f)
            {
                drop = {}; I.resynthTable = plain; I.base["dropAmt"] = 0; b["dropAmt"] = 0;
                seedVals["dropAmt"] = 0;
            }
        };
        b["oscAType"] = 1; b["oscATable"] = (float) customWavetableIndex(); b["oscAWarpMode"] = 0; b["oscAWarp"] = 0;
        b["oscAWave"] = 0; b["waveEnv"] = 1; b["modA"] = 0.001f; b["modS"] = 0; b["modD"] = modD; b["modR"] = modD * 1.5f;
        b["oscMix"] = 0; b["fmAmount"] = 0; b["fmEnv"] = 0; b["mixEnv"] = 0; b["oscBNoise"] = 0; b["subLevel"] = 0;
        b["lfoPitch"] = 0; b["lfoFilter"] = 0; b["lfoAmp"] = 0; b["pitchEnv"] = 0; b["oscANoise"] = 0;
        b["fltMode"] = 0; b["cutoff"] = 20000; b["reso"] = 0; b["fltEnv"] = 0; b["fltDrive"] = 0;
        b["ampA"] = 0.001f; b["ampD"] = 10.0f; b["ampS"] = 1.0f; b["ampR"] = std::max (0.05f, A.release);
        b["uniVoices"] = 1;
        decideDrop (b);
        resynthSeed = I.fromValues (b);
        // the frames carry the original attack: the amp attack stays minimal so the transient is not softened
        for (const char* id : { "ampD", "ampS", "ampR", "oscANoise", "cutoff", "reso", "fltEnv", "fltDrive", "modD" })
            if (int c = idx (id); c >= 0) resynthActive.push_back (c);
    }

    const int lambda = 24;
    const int budget = I.quality == 0 ? 1500 : (I.quality == 1 ? 6000 : 16000);
    const int refinePasses = I.quality == 0 ? 1 : (I.quality == 1 ? 2 : 3);
    const int initPop = 48;
    const int budget1 = tonal ? budget * 2 / 5 : 0;           // resynthesis needs fewer evaluations (12 dims)
    const int budget0 = budget - budget1;
    const int totalWork = initPop + budget + refinePasses * D * 2 + (tonal ? 16 + refinePasses * (int) resynthActive.size() * 2 : 0);
    int done = 0;

    std::vector<Ind> archive; archive.reserve ((size_t) totalWork + 64);
    const std::vector<int> centred { idx ("pitchEnv"), idx ("fmEnv"), idx ("waveEnv"), idx ("mixEnv"), idx ("fltEnv") };
    const std::vector<int> smallish { idx ("lfoPitch"), idx ("lfoFilter"), idx ("lfoAmp"), idx ("fmAmount"), idx ("subLevel"), idx ("oscBNoise"), idx ("fltDrive") };
    auto randomGenome = [&]
    {
        std::vector<float> g ((size_t) D);
        for (auto& v : g) v = uni (rng);
        for (int c : centred)  if (c >= 0) g[(size_t) c] = juce::jlimit (0.0f, 1.0f, 0.5f + gauss (rng) * 0.15f);
        for (int c : smallish) if (c >= 0) { const float u = uni (rng); g[(size_t) c] = u * u * u; }
        for (const char* id : { "ampA", "ampD", "ampS", "ampR" })
            if (int c = idx (id); c >= 0 && uni (rng) < 0.7f) g[(size_t) c] = juce::jlimit (0.0f, 1.0f, seedG[(size_t) c] + gauss (rng) * 0.08f);
        return g;
    };

    auto publish = [&]
    {
        std::vector<const Ind*> sorted; sorted.reserve (archive.size());
        for (auto& a : archive) sorted.push_back (&a);
        std::sort (sorted.begin(), sorted.end(), [] (auto* a, auto* b) { return a->loss < b->loss; });
        std::vector<MatchCandidate> out;
        std::vector<const Ind*> picked;
        int perFamily[2] = { 0, 0 };
        for (auto* s : sorted)
        {
            if (picked.size() >= 4) break;
            // keep at least one free synth patch among the variants (resynthesis may dominate)
            if (picked.size() == 3 && perFamily[0] == 0 && s->family == 1) continue;
            bool distinct = true;
            for (auto* p : picked)
            {
                if (p->family != s->family) continue;
                float d = 0; for (int i = 0; i < D; ++i) d += std::abs (s->g[(size_t) i] - p->g[(size_t) i]);
                if (d / D < 0.03f) { distinct = false; break; }
            }
            if (! distinct) continue;
            picked.push_back (s); ++perFamily[s->family];
            MatchCandidate c; c.values = valuesOf (*s); c.loss = s->loss; c.score = lossToScore (s->loss);
            if (s->family == 1) c.table = I.resynthTable;
            out.push_back (std::move (c));
        }
        if (! out.empty()) bestScoreValue = out.front().score;
        { std::lock_guard<std::mutex> l (resultLock); resultList = std::move (out); }
        ++version;
    };

    // ---- final tuning check: the finished patch must sound at the reference's pitch when the
    //      detected key is played (pitch envelopes or detuned oscillators can shift the perceived
    //      pitch without hurting the spectral distance much). Measure with the same analyser and
    //      cancel any residual offset with the fine tuning of both oscillators.
    auto tuneResults = [&]
    {
        if (! A.pitched) return;
        // measured pitch offset (cents) of a candidate played at key 'note' relative to 'refF'
        auto measureOne = [&] (const MatchCandidate& c, int note, float refF, bool& ok, bool shortNote)
        {
            ok = false;
            const ValueGetter get = [&c] (const char* id) { auto it = c.values.find (id); if (it != c.values.end()) return it->second; auto* d = findDef (id); return d ? d->def : 0.0f; };
            // render like the plugin will play it: 44.1 kHz, the user's velocity response, slight drift
            auto p = makeSynthParams (get);
            p.drift = 0.05f; p.glide = 0; p.lfoSync = false; p.voiceMode = 0; p.lfoDelay = 0; p.level = 0;
            if (c.table != nullptr && p.oscAType == 1 && p.oscATable == customWavetableIndex()) p.tableA = c.table.get();
            const double rsr = 44100.0;
            // full length of the reference, or a typical short key press (1 s)
            const double len = shortNote ? std::min (1.4, (double) I.target.size() / I.sr) : (double) I.target.size() / I.sr;
            const double hold = shortNote ? std::min (1.0, I.hold / I.sr) : I.hold / I.sr;
            std::vector<float> r ((size_t) (len * rsr));
            SynthEngine::renderNote (p, note, 0.9f, (int) (hold * rsr), (int) r.size(), rsr, r.data());
            float pk = 0; for (auto v : r) pk = std::max (pk, std::abs (v));
            if (pk < 1e-6f) return 0.0f;
            for (auto& v : r) v /= pk;
            const auto ra = analyseSound (r, rsr);
            if (! ra.pitched) return 0.0f;
            ok = true;
            return 1200.0f * std::log2 (ra.f0 / refF);
        };
        // detuned layers (reese) can read differently on short and long notes: tune to the middle
        // and drop patches whose pitch depends too much on the note length
        auto measure = [&] (const MatchCandidate& c, int note, float refF, bool& ok)
        {
            bool okL = false, okS = false;
            const float offL = measureOne (c, note, refF, okL, false);
            const float offS = (double) I.target.size() / I.sr > 1.6 ? measureOne (c, note, refF, okS, true) : (okS = okL, offL);
            ok = okL && okS && std::abs (offL - offS) < 12.0f;
            return 0.5f * (offL + offS);
        };
        // walk through the archive from the best result down: each candidate is tuned to the key;
        // candidates whose pitch is off by more than a semitone (octave jumps from sub oscillator,
        // detuned layers ...) are dropped, so the variants always play the right note
        std::vector<const Ind*> sorted; sorted.reserve (archive.size());
        for (auto& a : archive) sorted.push_back (&a);
        std::sort (sorted.begin(), sorted.end(), [] (auto* x, auto* y) { return x->loss < y->loss; });
        std::vector<MatchCandidate> out;
        std::vector<const Ind*> picked;
        int checked = 0;
        const float refPlus7 = A.f0 * std::pow (2.0f, 7.0f / 12.0f);
        // the best resynthesis result is always among the first ones checked
        for (size_t i = 0; i < sorted.size(); ++i)
            if (sorted[i]->family == 1) { if (i > 1) std::rotate (sorted.begin() + 1, sorted.begin() + (long) i, sorted.begin() + (long) i + 1); break; }
        std::vector<const Ind*> seen;
        for (auto* s : sorted)
        {
            if (out.size() >= 4 || checked >= 40 || threadShouldExit()) break;
            bool distinct = true;
            for (auto* q : seen)
            {
                if (q->family != s->family) continue;
                float d = 0; for (int i = 0; i < D; ++i) d += std::abs (s->g[(size_t) i] - q->g[(size_t) i]);
                if (d / D < 0.03f) { distinct = false; break; }
            }
            if (! distinct) continue;
            seen.push_back (s);
            ++checked;
            MatchCandidate c; c.values = valuesOf (*s); c.loss = s->loss; c.score = lossToScore (s->loss);
            if (s->family == 1) c.table = I.resynthTable;
            bool ok = false, good = false;
            for (int iter = 0; iter < 3; ++iter)
            {
                const float off = measure (c, I.note, A.f0, ok);
                if (! ok || std::abs (off) > 100.0f) { good = false; break; }
                if (std::abs (off) < 2.0f) { good = true; break; }
                c.values["oscAFine"] = juce::jlimit (-100.0f, 100.0f, c.values["oscAFine"] - off);
                c.values["oscBFine"] = juce::jlimit (-100.0f, 100.0f, c.values["oscBFine"] - off);
                good = std::abs (off) < 100.0f;
            }
            float off7 = 0;
            if (good)
            {
                off7 = measure (c, I.note + 7, refPlus7, ok);
                good = ok && std::abs (off7) < 30.0f;
            }
            if (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_DEBUG", {}).isNotEmpty())
                std::cerr << "tune cand fam " << s->family << " loss " << s->loss << " good " << good << " off7 " << off7 << "\n";
            if (! good) continue;
            picked.push_back (s);
            out.push_back (std::move (c));
        }
        if (out.empty())
        {
            // nothing measured cleanly (chords, reverb clouds ...): the resynthesis variants play the
            // key's pitch by construction (table cycles + fine tuning, no pitch modulation), so offer
            // those; only sounds without one keep the plain results
            std::vector<const Ind*> fam1;
            for (auto* sp : sorted)
            {
                if (sp->family != 1 || fam1.size() >= 4) continue;
                bool distinct = true;
                for (auto* q : fam1) { float d = 0; for (int i = 0; i < D; ++i) d += std::abs (sp->g[(size_t) i] - q->g[(size_t) i]); if (d / D < 0.03f) { distinct = false; break; } }
                if (! distinct) continue;
                fam1.push_back (sp);
                MatchCandidate c; c.values = valuesOf (*sp); c.loss = sp->loss; c.score = lossToScore (sp->loss); c.table = I.resynthTable;
                out.push_back (std::move (c));
            }
            if (out.empty()) return;
        }
        bestScoreValue = out.front().score;
        { std::lock_guard<std::mutex> l (resultLock); resultList = std::move (out); }
        ++version;
    };


    // ---- punch: the spectral loss is level-normalised and averages over frames, so the first
    //      30 ms (click, knock), the density (saturation) and the absolute level hardly count.
    //      Compare those directly with the reference and correct them on each result.
    struct Punch { float body = 0, hiEarly = 0, crest = 0; };
    auto punchOf = [&] (const std::vector<float>& y) -> Punch
    {
        Punch r;
        float pk = 0; for (auto v : y) pk = std::max (pk, std::abs (v));
        if (pk <= 1e-7f) return r;
        size_t i0 = 0; while (i0 < y.size() && std::abs (y[i0]) < pk * 0.01f) ++i0;
        const size_t nB = std::min (y.size() - i0, (size_t) (0.3 * I.sr)), nE = std::min (nB, (size_t) (0.03 * I.sr));
        if (nB < 32) return r;
        double e = 0; float bp = 0;
        for (size_t i = 0; i < nB; ++i) { e += (double) y[i0 + i] * y[i0 + i]; bp = std::max (bp, std::abs (y[i0 + i])); }
        r.body = (float) std::sqrt (e / (double) nB);
        std::vector<float> h (y.begin() + (long) i0, y.begin() + (long) (i0 + nE));
        juce::IIRFilter hp1, hp2; const auto hc = juce::IIRCoefficients::makeHighPass (I.sr, 150.0);
        hp1.setCoefficients (hc); hp2.setCoefficients (hc);
        hp1.processSamples (h.data(), (int) h.size()); hp2.processSamples (h.data(), (int) h.size());
        double eh = 0; for (auto v : h) eh += (double) v * v;
        r.hiEarly = (float) std::sqrt (eh / std::max<size_t> (1, h.size())) / std::max (1e-9f, r.body);
        r.crest = bp / std::max (1e-9f, r.body);
        return r;
    };
    auto renderCand = [&] (const MatchCandidate& c)
    {
        const ValueGetter get = [&c] (const char* id) { auto it = c.values.find (id); if (it != c.values.end()) return it->second; auto* d = findDef (id); return d ? d->def : 0.0f; };
        auto p = makeSynthParams (get);
        p.drift = 0; p.glide = 0; p.velSens = 0; p.lfoSync = false; p.voiceMode = 0; p.lfoDelay = 0; p.level = 0;
        if (c.table != nullptr && p.oscAType == 1 && p.oscATable == customWavetableIndex()) p.tableA = c.table.get();
        std::vector<float> r (I.target.size());
        SynthEngine::renderNote (p, I.note, 0.8f, I.hold, (int) r.size(), I.sr, r.data());
        return r;
    };
    // a long key press: hold well past the reference's end
    auto renderHeld = [&] (const MatchCandidate& c, double extraSecs)
    {
        const ValueGetter get = [&c] (const char* id) { auto it = c.values.find (id); if (it != c.values.end()) return it->second; auto* d = findDef (id); return d ? d->def : 0.0f; };
        auto p = makeSynthParams (get);
        p.drift = 0; p.glide = 0; p.velSens = 0; p.lfoSync = false; p.voiceMode = 0; p.lfoDelay = 0; p.level = 0;
        if (c.table != nullptr && p.oscAType == 1 && p.oscATable == customWavetableIndex()) p.tableA = c.table.get();
        const int n = (int) I.target.size() + (int) (extraSecs * I.sr);
        std::vector<float> r ((size_t) n);
        SynthEngine::renderNote (p, I.note, 0.8f, n, n, I.sr, r.data());
        return r;
    };
    auto rmsOf = [] (const std::vector<float>& v, size_t a, size_t b)
    {
        b = std::min (b, v.size()); if (b <= a) return 0.0f;
        double e = 0; for (size_t i = a; i < b; ++i) e += (double) v[i] * v[i];
        return (float) std::sqrt (e / (double) (b - a));
    };
    auto punchResults = [&]
    {
        auto res = results();
        if (res.empty()) return;
        const Punch ref = punchOf (I.target);
        if (ref.body <= 0) return;
        const bool dbg = juce::SystemStats::getEnvironmentVariable ("ECHOFORM_DEBUG", {}).isNotEmpty();
        Impl::Worker w; w.spec = std::make_unique<Spectro> (I.sr);
        const bool percussive = A.attack < 0.02f;
        for (auto& c : res)
        {
            if (threadShouldExit()) return;
            if (percussive && c.values.count ("ampA")) c.values["ampA"] = std::min (c.values["ampA"], std::max (0.001f, A.attack));
            auto lossOf = [&] (const MatchCandidate& m) { return I.lossFor (m.values, w, m.table.get()); };
            const float baseLoss = lossOf (c);
            auto cur = punchOf (renderCand (c));
            // 1. transient: open the filter until the first 30 ms carry the original's top end
            for (int it = 0; it < 8 && cur.hiEarly < ref.hiEarly * 0.84f && c.values["cutoff"] < 19000.0f; ++it)
            {
                auto t = c; t.values["cutoff"] = std::min (20000.0f, c.values["cutoff"] * 1.45f);
                if (c.values["fltEnv"] < 0) t.values["fltEnv"] = c.values["fltEnv"] * 0.7f;
                if (lossOf (t) > baseLoss * 1.08f + 0.01f) break;
                c = t; cur = punchOf (renderCand (c));
            }
            // 2. density: a dull filter rounds off clipped waveforms; open it while that brings the crest factor closer
            for (int it = 0; it < 6 && cur.crest > ref.crest * 1.1f && c.values["cutoff"] < 19000.0f; ++it)
            {
                auto t = c; t.values["cutoff"] = std::min (20000.0f, c.values["cutoff"] * 1.45f);
                const auto pt = punchOf (renderCand (t));
                if (pt.crest >= cur.crest * 0.99f || lossOf (t) > baseLoss * 1.08f + 0.01f) break;
                c = t; cur = pt;
            }
            //    then saturate until the crest factor matches (clipped / driven 808s)
            if (cur.crest > ref.crest * 1.1f)
            {
                float lo = c.values["fltDrive"], hi = 1.0f;
                MatchCandidate best = c; Punch bestP = cur;
                for (int it = 0; it < 7; ++it)
                {
                    auto t = c; t.values["fltDrive"] = 0.5f * (lo + hi);
                    const auto pt = punchOf (renderCand (t));
                    if (pt.crest > ref.crest) lo = t.values["fltDrive"]; else hi = t.values["fltDrive"];
                    if (std::abs (std::log (pt.crest / ref.crest)) < std::abs (std::log (bestP.crest / ref.crest)) && lossOf (t) <= baseLoss * 1.15f + 0.01f)
                        { best = t; bestP = pt; }
                }
                c = best; cur = bestP;
            }
            // 3. held notes must not swell or stay loud past the original's end: the sustained level may
            //    not exceed the level of the reference's last quarter (one-shots keep fading out)
            {
                const size_t n = I.target.size();
                const float refTail = rmsOf (I.target, n * 3 / 4, n);
                for (int it = 0; it < 4; ++it)
                {
                    const auto held = renderHeld (c, 3.0);
                    const float scale = cur.body > 0 ? ref.body / cur.body : 1.0f;    // compare at matched level
                    const float heldRms = rmsOf (held, n, held.size()) * scale;
                    const float tailRms = rmsOf (held, n * 3 / 4, n) * scale;
                    const float allowed = std::max (refTail, tailRms) * 1.25f;
                    if (heldRms <= allowed || heldRms <= 1e-6f) break;
                    const float k = juce::jlimit (0.05f, 0.9f, allowed / heldRms);
                    c.values["ampS"] = c.values["ampS"] * k;
                    if (dbg) std::cerr << "hold guard: held " << heldRms << " allowed " << allowed << " -> ampS " << c.values["ampS"] << "\n";
                }
            }
            // 4. level: the body (first 300 ms) as loud as the original (reference peak = 1); the peak of
            //    a long press is reported so the plugin can keep headroom (no clipping when held)
            c.levelDb = cur.body > 0 ? juce::Decibels::gainToDecibels (ref.body / cur.body) : 0.0f;
            {
                const auto held = renderHeld (c, 3.0);
                float pk = 0; for (auto v : held) pk = std::max (pk, std::abs (v));
                c.heldPeak = pk;
            }
            if (dbg) std::cerr << "punch: hi " << cur.hiEarly << "/" << ref.hiEarly << " crest " << cur.crest << "/" << ref.crest
                               << " cutoff " << c.values["cutoff"] << " drive " << c.values["fltDrive"] << " level " << c.levelDb << " dB\n";
        }
        { std::lock_guard<std::mutex> l (resultLock); resultList = std::move (res); }
        ++version;
    };

    // ---- initial population
    {
        std::vector<Ind> pop ((size_t) initPop);
        for (int k = 0; k < initPop; ++k)
        {
            auto& ind = pop[(size_t) k];
            if (k == 0) ind.g = seedG;
            else if (k < 10)
            {
                ind.g = seedG;
                for (auto& v : ind.g) if (uni (rng) < 0.3f) v = juce::jlimit (0.0f, 1.0f, v + gauss (rng) * 0.15f);
            }
            else ind.g = randomGenome();
        }
        if (tonal)
            for (int k = 0; k < 16; ++k)
            {
                Ind r; r.family = 1; r.g = resynthSeed;
                if (k > 0) for (int c : resynthActive) r.g[(size_t) c] = juce::jlimit (0.0f, 1.0f, r.g[(size_t) c] + gauss (rng) * 0.1f);
                pop.push_back (std::move (r));
            }
        evalBatch (pop); done += (int) pop.size();
        for (auto& p : pop) archive.push_back (p);
        publish();
    }

    // ---- separable CMA-ES with restarts on the active dimensions of one family
    auto cmaes = [&] (int family, const std::vector<int>& active, int evalBudget)
    {
        const int Da = (int) active.size();
        if (Da == 0) return;
        const int mu = lambda / 2;
        std::vector<double> w ((size_t) mu);
        double wSum = 0; for (int i = 0; i < mu; ++i) { w[(size_t) i] = std::log (mu + 0.5) - std::log (i + 1.0); wSum += w[(size_t) i]; }
        double w2 = 0; for (auto& x : w) { x /= wSum; w2 += x * x; }
        const double mueff = 1.0 / w2, Dn = Da;
        const double cc = 4.0 / (Dn + 4.0), cs = (mueff + 2.0) / (Dn + mueff + 3.0);
        const double c1 = 2.0 / ((Dn + 1.3) * (Dn + 1.3) + mueff) * (Dn + 2.0) / 3.0;
        const double cmu = std::min (1.0 - c1, 2.0 * (mueff - 2.0 + 1.0 / mueff) / ((Dn + 2.0) * (Dn + 2.0) + mueff) * (Dn + 2.0) / 3.0);
        const double damps = 1.0 + 2.0 * std::max (0.0, std::sqrt ((mueff - 1.0) / (Dn + 1.0)) - 1.0) + cs;
        const double chiN = std::sqrt (Dn) * (1.0 - 1.0 / (4.0 * Dn) + 1.0 / (21.0 * Dn * Dn));
        const int stopAt = done + evalBudget;
        int restart = 0;
        while (done < stopAt && ! threadShouldExit())
        {
            std::vector<const Ind*> sorted; for (auto& a : archive) if (a.family == family) sorted.push_back (&a);
            if (sorted.empty()) return;
            std::sort (sorted.begin(), sorted.end(), [] (auto* a, auto* b) { return a->loss < b->loss; });
            std::vector<float> full;
            if (restart == 0) full = sorted[0]->g;
            else if (family == 0 && restart % 3 == 2) full = randomGenome();
            else full = sorted[std::min (sorted.size() - 1, (size_t) (rng() % 8))]->g;
            std::vector<double> m ((size_t) Da), C ((size_t) Da, 1.0), pc ((size_t) Da, 0.0), ps ((size_t) Da, 0.0);
            for (int i = 0; i < Da; ++i) m[(size_t) i] = full[(size_t) active[(size_t) i]];
            double sigma = restart == 0 ? 0.15 : 0.25;
            float bestRun = 1e9f; int stall = 0;
            for (int gen = 0; done < stopAt && ! threadShouldExit(); ++gen)
            {
                std::vector<Ind> off ((size_t) lambda);
                std::vector<std::vector<double>> ys ((size_t) lambda, std::vector<double> ((size_t) Da));
                for (int k = 0; k < lambda; ++k)
                {
                    off[(size_t) k].g = full; off[(size_t) k].family = family;
                    for (int i = 0; i < Da; ++i)
                    {
                        const double x = juce::jlimit (0.0, 1.0, m[(size_t) i] + sigma * std::sqrt (C[(size_t) i]) * gauss (rng));
                        off[(size_t) k].g[(size_t) active[(size_t) i]] = (float) x;
                        ys[(size_t) k][(size_t) i] = (x - m[(size_t) i]) / sigma;
                    }
                }
                evalBatch (off); done += lambda;
                std::vector<int> order ((size_t) lambda);
                for (int k = 0; k < lambda; ++k) order[(size_t) k] = k;
                std::sort (order.begin(), order.end(), [&] (int a, int b) { return off[(size_t) a].loss < off[(size_t) b].loss; });
                for (auto& o : off) archive.push_back (o);

                std::vector<double> yw ((size_t) Da, 0.0);
                for (int j = 0; j < mu; ++j)
                    for (int i = 0; i < Da; ++i) yw[(size_t) i] += w[(size_t) j] * ys[(size_t) order[(size_t) j]][(size_t) i];
                double psNorm = 0;
                for (int i = 0; i < Da; ++i)
                {
                    m[(size_t) i] = juce::jlimit (0.0, 1.0, m[(size_t) i] + sigma * yw[(size_t) i]);
                    ps[(size_t) i] = (1 - cs) * ps[(size_t) i] + std::sqrt (cs * (2 - cs) * mueff) * yw[(size_t) i] / std::sqrt (C[(size_t) i]);
                    psNorm += ps[(size_t) i] * ps[(size_t) i];
                }
                psNorm = std::sqrt (psNorm);
                const bool hsig = psNorm / std::sqrt (1.0 - std::pow (1.0 - cs, 2.0 * (gen + 1))) / chiN < 1.4 + 2.0 / (Dn + 1.0);
                for (int i = 0; i < Da; ++i)
                {
                    pc[(size_t) i] = (1 - cc) * pc[(size_t) i] + (hsig ? std::sqrt (cc * (2 - cc) * mueff) * yw[(size_t) i] : 0.0);
                    double rankMu = 0;
                    for (int j = 0; j < mu; ++j) { const double y = ys[(size_t) order[(size_t) j]][(size_t) i]; rankMu += w[(size_t) j] * y * y; }
                    C[(size_t) i] = (1 - c1 - cmu) * C[(size_t) i] + c1 * (pc[(size_t) i] * pc[(size_t) i] + (hsig ? 0.0 : cc * (2 - cc) * C[(size_t) i])) + cmu * rankMu;
                    C[(size_t) i] = juce::jlimit (1e-6, 4.0, C[(size_t) i]);
                }
                sigma *= std::exp ((cs / damps) * (psNorm / chiN - 1.0));
                sigma = std::min (sigma, 0.5);

                const float genBest = off[(size_t) order[0]].loss;
                if (genBest < bestRun - 1e-4f) { bestRun = genBest; stall = 0; } else ++stall;
                progressValue = (float) done / (float) totalWork;
                if (gen % 4 == 3) publish();
                if (sigma < 0.004 || stall > 25) break;
            }
            ++restart;
        }
    };

    // ---- local refinement of the best individual of a family (coordinate search)
    auto refine = [&] (int family, const std::vector<int>& active)
    {
        const Ind* bp = nullptr;
        for (auto& a : archive) if (a.family == family && (bp == nullptr || a.loss < bp->loss)) bp = &a;
        if (bp == nullptr) return;
        Ind best = *bp;
        float step = 0.06f;
        for (int pass = 0; pass < refinePasses && ! threadShouldExit(); ++pass, step *= 0.5f)
        {
            std::vector<Ind> trial;
            for (int i : active)
                for (float sgn : { -1.0f, 1.0f })
                {
                    Ind t = best; t.g[(size_t) i] = juce::jlimit (0.0f, 1.0f, t.g[(size_t) i] + sgn * step);
                    trial.push_back (std::move (t));
                }
            evalBatch (trial); done += (int) trial.size();
            Ind combined = best;
            for (size_t k = 0; k < active.size(); ++k)
            {
                const auto& lo = trial[k * 2]; const auto& hi = trial[k * 2 + 1];
                const auto& b = lo.loss < hi.loss ? lo : hi;
                if (b.loss < best.loss) combined.g[(size_t) active[k]] = b.g[(size_t) active[k]];
            }
            std::vector<Ind> one { combined };
            evalBatch (one);
            for (auto& t : trial) archive.push_back (t);
            archive.push_back (one[0]);
            for (auto& t : trial) if (t.loss < best.loss) best = t;
            if (one[0].loss < best.loss) best = one[0];
            progressValue = (float) done / (float) totalWork;
        }
    };

    std::vector<int> allDims ((size_t) D);
    for (int i = 0; i < D; ++i) allDims[(size_t) i] = i;
    if (tonal) { cmaes (1, resynthActive, budget1); publish(); }
    cmaes (0, allDims, budget0);
    if (! threadShouldExit()) refine (0, allDims);
    if (tonal && ! threadShouldExit()) refine (1, resynthActive);
    publish();
    if (! threadShouldExit()) tuneResults();
    if (! threadShouldExit()) punchResults();
    progressValue = 1.0f;
}
} // namespace ef

namespace ef
{
// Independent yardstick (used by tests/benchmarks): full-band comparison at 44.1 kHz,
// both sounds level-matched, first 2 s. Same distance as the matcher, so 100 = identical.
int compareSounds (const std::vector<float>& ref, double refSr, const std::vector<float>& test, double testSr, double maxSecs)
{
    const double sr = 44100.0;
    auto a = resampleTo (ref, refSr, sr), b = resampleTo (test, testSr, sr);
    const size_t n = std::min (a.size(), (size_t) (sr * maxSecs));
    if (n < 512) return 0;
    a.resize (n); b.resize (n, 0.0f);
    auto rms = [] (const std::vector<float>& v) { double e = 0; for (auto x : v) e += (double) x * x; return (float) std::sqrt (e / std::max<size_t> (1, v.size())); };
    const float ra = rms (a), rb = rms (b);
    if (ra < 1e-7f || rb < 1e-7f) return 0;
    Spectro sp (sr);
    std::vector<float> ma, la, mb, lb;
    sp.compute (a.data(), (int) n, 1.0f, ma, la);
    sp.compute (b.data(), (int) n, ra / rb, mb, lb);
    const float tMax = *std::max_element (ma.begin(), ma.end()), lMax = *std::max_element (la.begin(), la.end());
    const float floorDb = tMax - 80.0f, loudFloor = lMax - 60.0f;
    double specSum = 0, envSum = 0, wSum = 0;
    for (size_t f = 0; f < la.size(); ++f)
    {
        const float w = 0.2f + 0.8f * juce::jlimit (0.0f, 1.0f, (la[f] - (lMax - 50.0f)) / 50.0f);
        double d = 0;
        for (int k = 0; k < Spectro::bands; ++k)
        {
            const size_t i = f * Spectro::bands + (size_t) k;
            d += std::abs (std::max (ma[i], floorDb) - std::max (mb[i], floorDb));
        }
        specSum += w * d / Spectro::bands; wSum += w;
        envSum += std::abs (std::max (la[f], loudFloor) - std::max (lb[f], loudFloor));
    }
    const float loss = (float) (specSum / std::max (1e-9, wSum)) / 20.0f + 0.5f * (float) (envSum / std::max<size_t> (1, la.size())) / 20.0f;
    return SoundMatcher::lossToScore (loss);
}
} // namespace ef
