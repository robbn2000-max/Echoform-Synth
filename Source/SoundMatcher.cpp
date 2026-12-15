#include "SoundMatcher.h"
#include "SynthEngine.h"
#include <thread>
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

std::vector<float> prepareMono (const juce::AudioBuffer<float>& in, double sr, double maxSeconds)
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
    std::vector<float> out (m.begin() + (long) a, m.begin() + (long) b);
    for (auto& v : out) v /= peak;
    return out;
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
        const int firstStart = std::min (n - 1, (int) ((peakI * ft + 0.012f) * sr));
        const int lastStart = std::min (n - frameLen, (int) (std::min (a.holdTime + 0.3f, 4.0f) * sr));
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
        // vote in quarter-tone bins, a frame also supports its neighbours
        float bestVote = 0; float bestMidi = 0;
        for (auto& cand : frames)
        {
            const float mc = 69.0f + 12.0f * std::log2 (cand.f / 440.0f);
            float vote = 0;
            for (auto& o : frames)
                if (std::abs (69.0f + 12.0f * std::log2 (o.f / 440.0f) - mc) < 0.35f) vote += o.w;
            if (vote > bestVote) { bestVote = vote; bestMidi = mc; }
        }
        float bestConf = 0; double sumW = 0, sumM = 0;
        for (auto& o : frames)
        {
            const float mo = 69.0f + 12.0f * std::log2 (o.f / 440.0f);
            if (std::abs (mo - bestMidi) < 0.35f) { sumW += o.w; sumM += o.w * mo; bestConf = std::max (bestConf, o.conf); }
        }
        a.pitchConfidence = bestConf;
        const bool dominant = totalW > 0 && bestVote >= 0.35f * totalW;
        a.pitched = ! frames.empty() && dominant && bestConf > 0.8f && sumW > 0;
        if (a.pitched)
        {
            const float midi = (float) (sumM / sumW);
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
    std::vector<float> target;
    double sr = analysisRate;
    SoundAnalysis analysis;
    std::map<juce::String, float> base;
    std::vector<Gene> genes;
    int quality = 1, note = 60, hold = 0;
    float targetRms = 0, targetMax = 0, loudMax = 0;
    std::vector<float> tMel, tLoud, frameW;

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
        const int n = (int) target.size();
        w.render.resize ((size_t) n);
        SynthEngine::renderNote (p, note, 0.8f, hold, n, sr, w.render.data());
        double e = 0; for (auto v : w.render) e += (double) v * v;
        const float rms = (float) std::sqrt (e / std::max (1, n));
        if (! std::isfinite (rms) || rms < 1e-6f) return 10.0f;
        const float gain = std::min (1000.0f, targetRms / rms);
        w.spec->compute (w.render.data(), n, gain, w.mel, w.loud);
        const float floorDb = targetMax - 80.0f, loudFloor = loudMax - 60.0f;
        double specSum = 0, envSum = 0, wSum = 0;
        const size_t frames = tLoud.size();
        for (size_t f = 0; f < frames; ++f)
        {
            double d = 0;
            for (int b = 0; b < Spectro::bands; ++b)
            {
                const size_t k = f * Spectro::bands + (size_t) b;
                d += std::abs (std::max (tMel[k], floorDb) - std::max (w.mel[k], floorDb));
            }
            specSum += frameW[f] * d / Spectro::bands;
            wSum += frameW[f];
            envSum += std::abs (std::max (tLoud[f], loudFloor) - std::max (w.loud[f], loudFloor));
        }
        const float spec = (float) (specSum / std::max (1e-9, wSum)) / 20.0f;
        const float env  = (float) (envSum / std::max<size_t> (1, frames)) / 20.0f;
        // a pitch envelope that stays on (mod sustain > 0) shifts the note permanently: the patch
        // would no longer play the pitch of the key it is triggered with. Penalise it.
        const float sustainedShift = std::abs (p.pitchEnv * std::abs (p.pitchEnv) * 48.0f * p.modS);
        return spec + 0.5f * env + 0.25f * std::max (0.0f, sustainedShift - 0.1f);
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
                          const std::map<juce::String, float>& currentValues, int quality)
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
    I.analysis = analysis; I.base = currentValues; I.quality = quality;
    I.resynthTable = nullptr; I.resynthBase.clear();
    I.note = analysis.pitched ? analysis.midiNote : 60;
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

// ---------------------------------------------------------------- resynthesis wavetable
// Single cycles are cut out of the reference along its whole length and stored as wavetable
// frames. The modulation envelope (instant attack, exponential decay) then scans the table
// from the first to the last cycle in exactly the original timing; amplitude stays in the frames.
static float modEnvToTime (float p, float modD) { return -modD / 4.6f * std::log (std::max (p, 1.0e-4f)); }

static Wavetable::Ptr buildResynthTable (const std::vector<float>& x, double sr, const SoundAnalysis& A,
                                         float modD, int K)
{
    const int n = (int) x.size();
    const int W = Wavetable::size;
    std::vector<std::vector<float>> cycles ((size_t) K, std::vector<float> ((size_t) W, 0.0f));
    std::vector<float> prev;
    float lastF = A.f0;
    for (int f = K - 1; f >= 0; --f)
    {
        const float pos = (float) f / (float) (K - 1);
        const float t = std::max (0.002f, modEnvToTime (pos, modD));
        int s = (int) (t * sr);
        // local pitch (follows glides), fall back to the previous / global value
        float conf = 0;
        if (s + (int) (0.075 * sr) < n)
        {
            const float lf = detectPitch (x.data() + s, (int) (0.075 * sr), sr, conf);
            if (lf > 20 && conf > 0.6f && std::abs (std::log2 (lf / A.f0)) < 1.5f) lastF = lf;
        }
        const double P = sr / std::max (20.0f, lastF);
        if (s + 2.0 * P + 2 >= n) s = std::max (0, (int) (n - 2.0 * P - 3));
        if (s + 2.0 * P + 2 >= n) continue;                       // shorter than two periods: leave silent
        std::vector<float> c ((size_t) W);
        for (int i = 0; i < W; ++i)
        {
            float v = 0;
            for (int rep = 0; rep < 2; ++rep)
            {
                const double q = s + rep * P + (double) i * P / W;
                const int qi = (int) q; const float fr = (float) (q - qi);
                v += x[(size_t) qi] * (1 - fr) + x[(size_t) qi + 1] * fr;
            }
            c[(size_t) i] = 0.5f * v;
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
        I.resynthTable = buildResynthTable (I.target, I.sr, A, modD, K);
        I.resynthBase = I.base;
        auto& b = I.resynthBase;
        b["oscAType"] = 1; b["oscATable"] = (float) customWavetableIndex(); b["oscAWarpMode"] = 0; b["oscAWarp"] = 0;
        b["oscAWave"] = 0; b["waveEnv"] = 1; b["modA"] = 0.001f; b["modS"] = 0; b["modD"] = modD; b["modR"] = modD * 1.5f;
        b["oscMix"] = 0; b["fmAmount"] = 0; b["fmEnv"] = 0; b["mixEnv"] = 0; b["oscBNoise"] = 0; b["subLevel"] = 0;
        b["lfoPitch"] = 0; b["lfoFilter"] = 0; b["lfoAmp"] = 0; b["pitchEnv"] = 0; b["oscANoise"] = 0;
        b["fltMode"] = 0; b["cutoff"] = 20000; b["reso"] = 0; b["fltEnv"] = 0; b["fltDrive"] = 0;
        b["ampA"] = 0.001f; b["ampD"] = 10.0f; b["ampS"] = 1.0f; b["ampR"] = std::max (0.05f, A.release);
        resynthSeed = I.fromValues (b);
        for (const char* id : { "ampA", "ampD", "ampS", "ampR", "oscANoise", "cutoff", "reso", "fltEnv", "fltDrive", "modD" })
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
        auto measure = [&] (const MatchCandidate& c, int note, float refF, bool& ok)
        {
            ok = false;
            const ValueGetter get = [&c] (const char* id) { auto it = c.values.find (id); if (it != c.values.end()) return it->second; auto* d = findDef (id); return d ? d->def : 0.0f; };
            // render like the plugin will play it: 44.1 kHz, the user's velocity response, slight drift
            auto p = makeSynthParams (get);
            p.drift = 0.05f; p.glide = 0; p.lfoSync = false; p.voiceMode = 0; p.lfoDelay = 0; p.level = 0;
            if (c.table != nullptr && p.oscAType == 1 && p.oscATable == customWavetableIndex()) p.tableA = c.table.get();
            const double rsr = 44100.0;
            std::vector<float> r ((size_t) ((double) I.target.size() / I.sr * rsr));
            SynthEngine::renderNote (p, note, 0.9f, (int) (I.hold / I.sr * rsr), (int) r.size(), rsr, r.data());
            float pk = 0; for (auto v : r) pk = std::max (pk, std::abs (v));
            if (pk < 1e-6f) return 0.0f;
            for (auto& v : r) v /= pk;
            const auto ra = analyseSound (r, rsr);
            if (! ra.pitched) return 0.0f;
            ok = true;
            return 1200.0f * std::log2 (ra.f0 / refF);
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
        if (out.empty()) return;          // nothing verifiable (e.g. very noisy): keep the plain results
        bestScoreValue = out.front().score;
        { std::lock_guard<std::mutex> l (resultLock); resultList = std::move (out); }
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
    progressValue = 1.0f;
}
} // namespace ef

namespace ef
{
// Independent yardstick (used by tests/benchmarks): full-band comparison at 44.1 kHz,
// both sounds level-matched, first 2 s. Same distance as the matcher, so 100 = identical.
int compareSounds (const std::vector<float>& ref, double refSr, const std::vector<float>& test, double testSr)
{
    const double sr = 44100.0;
    auto a = resampleTo (ref, refSr, sr), b = resampleTo (test, testSr, sr);
    const size_t n = std::min (a.size(), (size_t) (sr * 2.0));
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
