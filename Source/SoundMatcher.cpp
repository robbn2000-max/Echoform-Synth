#include "SoundMatcher.h"
#include "SynthEngine.h"
#include <thread>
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
    const int W = std::min (n / 2, 2048);
    const int maxLag = std::min (W - 1, (int) (sr / 35.0));
    const int minLag = std::max (2, (int) (sr / 2500.0));
    if (W < 256 || maxLag <= minLag + 2) return 0;
    std::vector<float> d ((size_t) maxLag + 2, 0.0f), cmnd ((size_t) maxLag + 2, 1.0f);
    for (int tau = 1; tau <= maxLag; ++tau)
    {
        double s = 0;
        for (int j = 0; j < W; ++j) { const float df = x[j] - x[j + tau]; s += df * df; }
        d[(size_t) tau] = (float) s;
    }
    double running = 0;
    for (int tau = 1; tau <= maxLag; ++tau)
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
    if (best <= minLag || best >= maxLag) return 0;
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

    // ---- pitch: several probes after the attack, take the most confident
    float bestConf = 0, bestF = 0;
    for (float rel : { 0.15f, 0.3f, 0.5f })
    {
        const int start = (int) ((peakI * ft + 0.03f + rel * std::max (0.05f, a.holdTime - peakI * ft)) * sr);
        if (start + 4200 >= n) continue;
        float conf = 0;
        const float f = detectPitch (x.data() + start, std::min (n - start, 4200), sr, conf);
        if (f > 0 && conf > bestConf) { bestConf = conf; bestF = f; }
    }
    if (bestF == 0 && n > 1200)
    {
        float conf = 0; bestF = detectPitch (x.data(), std::min (n, 4200), sr, conf); bestConf = conf;
    }
    a.pitchConfidence = bestConf;
    a.pitched = bestF > 25 && bestConf > 0.8f;
    if (a.pitched)
    {
        a.f0 = bestF;
        const float midi = 69.0f + 12.0f * std::log2 (bestF / 440.0f);
        a.midiNote = juce::jlimit (12, 120, (int) std::round (midi));
        a.cents = (midi - (float) a.midiNote) * 100.0f;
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
        const double lo = hzToMel (40.0), hi = hzToMel (std::min (10000.0, sr * 0.45));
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

    float lossFor (const std::map<juce::String, float>& values, Worker& w) const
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
                          const std::map<juce::String, float>& currentValues, int quality)
{
    cancel();
    auto& I = *impl;
    I.target = resampleTo (mono, sampleRate, analysisRate);
    if (I.target.size() > (size_t) (analysisRate * 3.0)) I.target.resize ((size_t) (analysisRate * 3.0));
    I.analysis = analysis; I.base = currentValues; I.quality = quality;
    I.note = analysis.pitched ? analysis.midiNote : 60;
    I.base["oscAOct"] = 0; I.base["oscASemi"] = 0; I.base["oscAFine"] = analysis.pitched ? analysis.cents : 0.0f;
    I.hold = std::min ((int) I.target.size(), std::max (64, (int) (analysis.holdTime * analysisRate)));
    I.genes.clear();
    for (auto& d : paramDefs()) if (d.searchable) I.genes.push_back ({ &d, rangeFor (d) });

    // target features
    double e = 0; for (auto v : I.target) e += (double) v * v;
    I.targetRms = (float) std::sqrt (e / std::max<size_t> (1, I.target.size()));
    Spectro sp (analysisRate);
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
    Impl::Worker w; w.spec = std::make_unique<Spectro> (analysisRate);
    return impl->lossFor (values, w);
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
    for (auto& w : workers) w.spec = std::make_unique<Spectro> (analysisRate);

    struct Ind { std::vector<float> g; float sigma = 0.15f; float loss = 1e9f; };
    auto evalBatch = [&] (std::vector<Ind>& pop, size_t from)
    {
        std::atomic<size_t> next { from };
        std::vector<std::thread> ts;
        for (int t = 0; t < nThreads; ++t)
            ts.emplace_back ([&, t]
            {
                for (size_t i; (i = next.fetch_add (1)) < pop.size();)
                {
                    if (threadShouldExit()) return;
                    pop[i].loss = I.lossFor (I.toValues (pop[i].g), workers[(size_t) t]);
                }
            });
        for (auto& t : ts) t.join();
    };

    auto idx = [&] (const char* id) { for (int i = 0; i < D; ++i) if (juce::String (I.genes[(size_t) i].def->id) == id) return i; return -1; };

    // ---- heuristic seed from analysis
    auto seedVals = I.base;
    const auto& A = I.analysis;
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

    const int lambda = 24;
    const int budget = I.quality == 0 ? 1500 : (I.quality == 1 ? 6000 : 16000);
    const int refinePasses = I.quality == 0 ? 1 : (I.quality == 1 ? 2 : 3);
    const int initPop = 48;
    const int totalWork = initPop + budget + refinePasses * D * 2;
    int done = 0;

    std::vector<Ind> archive; archive.reserve ((size_t) totalWork + 64);
    std::vector<Ind> pop ((size_t) initPop);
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
    evalBatch (pop, 0); done += initPop;
    for (auto& p : pop) archive.push_back (p);

    auto publish = [&]
    {
        std::vector<const Ind*> sorted; sorted.reserve (archive.size());
        for (auto& a : archive) sorted.push_back (&a);
        std::sort (sorted.begin(), sorted.end(), [] (auto* a, auto* b) { return a->loss < b->loss; });
        std::vector<MatchCandidate> out;
        std::vector<const Ind*> picked;
        for (auto* s : sorted)
        {
            if (picked.size() >= 4) break;
            bool distinct = true;
            for (auto* p : picked)
            {
                float d = 0; for (int i = 0; i < D; ++i) d += std::abs (s->g[(size_t) i] - p->g[(size_t) i]);
                if (d / D < 0.06f) { distinct = false; break; }
            }
            if (! distinct) continue;
            picked.push_back (s);
            MatchCandidate c; c.values = I.toValues (s->g); c.loss = s->loss; c.score = lossToScore (s->loss);
            out.push_back (std::move (c));
        }
        if (! out.empty()) bestScoreValue = out.front().score;
        { std::lock_guard<std::mutex> l (resultLock); resultList = std::move (out); }
        ++version;
    };
    publish();

    // ---- separable CMA-ES with restarts
    const int mu = lambda / 2;
    std::vector<double> w ((size_t) mu);
    double wSum = 0; for (int i = 0; i < mu; ++i) { w[(size_t) i] = std::log (mu + 0.5) - std::log (i + 1.0); wSum += w[(size_t) i]; }
    double w2 = 0; for (auto& x : w) { x /= wSum; w2 += x * x; }
    const double mueff = 1.0 / w2, Dn = D;
    const double cc = 4.0 / (Dn + 4.0), cs = (mueff + 2.0) / (Dn + mueff + 3.0);
    const double c1 = 2.0 / ((Dn + 1.3) * (Dn + 1.3) + mueff) * (Dn + 2.0) / 3.0;
    const double cmu = std::min (1.0 - c1, 2.0 * (mueff - 2.0 + 1.0 / mueff) / ((Dn + 2.0) * (Dn + 2.0) + mueff) * (Dn + 2.0) / 3.0);
    const double damps = 1.0 + 2.0 * std::max (0.0, std::sqrt ((mueff - 1.0) / (Dn + 1.0)) - 1.0) + cs;
    const double chiN = std::sqrt (Dn) * (1.0 - 1.0 / (4.0 * Dn) + 1.0 / (21.0 * Dn * Dn));

    int restart = 0;
    while (done < initPop + budget && ! threadShouldExit())
    {
        // start point: best so far on first run, otherwise a random elite or a fresh random genome
        std::vector<float> start;
        {
            std::vector<const Ind*> sorted; for (auto& a : archive) sorted.push_back (&a);
            std::sort (sorted.begin(), sorted.end(), [] (auto* a, auto* b) { return a->loss < b->loss; });
            if (restart == 0) start = sorted[0]->g;
            else if (restart % 3 == 2) start = randomGenome();
            else start = sorted[std::min (sorted.size() - 1, (size_t) (rng() % 8))]->g;
        }
        std::vector<double> m (start.begin(), start.end()), C ((size_t) D, 1.0), pc ((size_t) D, 0.0), ps ((size_t) D, 0.0);
        double sigma = restart == 0 ? 0.15 : 0.25;
        float bestRun = 1e9f; int stall = 0;
        for (int gen = 0; done < initPop + budget && ! threadShouldExit(); ++gen)
        {
            std::vector<Ind> off ((size_t) lambda);
            std::vector<std::vector<double>> ys ((size_t) lambda, std::vector<double> ((size_t) D));
            for (int k = 0; k < lambda; ++k)
            {
                off[(size_t) k].g.resize ((size_t) D);
                for (int i = 0; i < D; ++i)
                {
                    const double x = juce::jlimit (0.0, 1.0, m[(size_t) i] + sigma * std::sqrt (C[(size_t) i]) * gauss (rng));
                    off[(size_t) k].g[(size_t) i] = (float) x;
                    ys[(size_t) k][(size_t) i] = (x - m[(size_t) i]) / sigma;
                }
            }
            evalBatch (off, 0); done += lambda;
            std::vector<int> order ((size_t) lambda);
            for (int k = 0; k < lambda; ++k) order[(size_t) k] = k;
            std::sort (order.begin(), order.end(), [&] (int a, int b) { return off[(size_t) a].loss < off[(size_t) b].loss; });
            for (auto& o : off) archive.push_back (o);

            std::vector<double> yw ((size_t) D, 0.0);
            for (int j = 0; j < mu; ++j)
                for (int i = 0; i < D; ++i) yw[(size_t) i] += w[(size_t) j] * ys[(size_t) order[(size_t) j]][(size_t) i];
            double psNorm = 0;
            for (int i = 0; i < D; ++i)
            {
                m[(size_t) i] = juce::jlimit (0.0, 1.0, m[(size_t) i] + sigma * yw[(size_t) i]);
                ps[(size_t) i] = (1 - cs) * ps[(size_t) i] + std::sqrt (cs * (2 - cs) * mueff) * yw[(size_t) i] / std::sqrt (C[(size_t) i]);
                psNorm += ps[(size_t) i] * ps[(size_t) i];
            }
            psNorm = std::sqrt (psNorm);
            const bool hsig = psNorm / std::sqrt (1.0 - std::pow (1.0 - cs, 2.0 * (gen + 1))) / chiN < 1.4 + 2.0 / (Dn + 1.0);
            for (int i = 0; i < D; ++i)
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

    // ---- local refinement of the best individual (coordinate search)
    if (! threadShouldExit())
    {
        auto best = *std::min_element (archive.begin(), archive.end(), [] (auto& a, auto& b) { return a.loss < b.loss; });
        float step = 0.06f;
        for (int pass = 0; pass < refinePasses && ! threadShouldExit(); ++pass, step *= 0.5f)
        {
            std::vector<Ind> trial;
            for (int i = 0; i < D; ++i)
                for (float sgn : { -1.0f, 1.0f })
                {
                    Ind t = best; t.g[(size_t) i] = juce::jlimit (0.0f, 1.0f, t.g[(size_t) i] + sgn * step);
                    trial.push_back (std::move (t));
                }
            evalBatch (trial, 0); done += (int) trial.size();
            // apply all improving moves greedily, then verify
            Ind combined = best;
            for (int i = 0; i < D; ++i)
            {
                const auto& lo = trial[(size_t) i * 2]; const auto& hi = trial[(size_t) i * 2 + 1];
                const auto& b = lo.loss < hi.loss ? lo : hi;
                if (b.loss < best.loss) combined.g[(size_t) i] = b.g[(size_t) i];
            }
            std::vector<Ind> one { combined };
            evalBatch (one, 0);
            for (auto& t : trial) archive.push_back (t);
            archive.push_back (one[0]);
            for (auto& t : trial) if (t.loss < best.loss) best = t;
            if (one[0].loss < best.loss) best = one[0];
            progressValue = (float) done / (float) totalWork;
        }
    }
    publish();
    progressValue = 1.0f;
}
} // namespace ef
