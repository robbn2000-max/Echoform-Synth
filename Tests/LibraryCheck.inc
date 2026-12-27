// Renders every preset of a factory library file through the whole plug-in and prints measurements.
// ECHOFORM_LIBCHECK=<factory.json | folder with .efpreset files>  [ECHOFORM_LIBSHARD=i/n]  [ECHOFORM_LIBWAV=<dir>]
// Output (TSV): index, name, category, peak dB (vel 1.0), loudness dB (loudest 50 ms, high-passed), rms dB of a 4 s hold,
//               peak dB of a 4 s hold, length s (-40 dB), centroid Hz, side/mid, pitch error ct, tail peak after release, features
#include <thread>

namespace libcheck
{
struct Audio { std::vector<float> l, r; };

static Audio play (EchoformProcessor& p, int note, float vel, double hold, double total, double sr)
{
    p.prepareToPlay (sr, 512);
    Audio a; juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
    for (int i = 0; i < 4; ++i) { m.clear(); b.clear(); p.processBlock (b, m); }     // smoothers settle, wavetable handover
    const int off = (int) (hold * sr), len = (int) (total * sr);
    for (int pos = 0; pos < len; pos += 512)
    {
        m.clear(); b.clear();
        if (pos == 0) m.addEvent (juce::MidiMessage::noteOn (1, note, vel), 0);
        if (off >= pos && off < pos + 512) m.addEvent (juce::MidiMessage::noteOff (1, note), off - pos);
        p.processBlock (b, m);
        a.l.insert (a.l.end(), b.getReadPointer (0), b.getReadPointer (0) + 512);
        a.r.insert (a.r.end(), b.getReadPointer (1), b.getReadPointer (1) + 512);
    }
    return a;
}

static float db (double x) { return (float) (20.0 * std::log10 (std::max (1e-6, x))); }

struct Measure { float peak, loud, holdRms, holdPeak, length, centroid, side, cents, tail; bool finite = true; std::vector<float> feat; };

static Measure measure (EchoformProcessor& p, int note, float hold, double sr, Audio* keep = nullptr)
{
    Measure r {};
    auto a = play (p, note, 0.8f, hold, std::min (8.0, hold + 3.0), sr);
    if (keep) *keep = a;
    const int n = (int) a.l.size();
    std::vector<float> mono ((size_t) n); double sS = 0, sM = 0;
    for (int i = 0; i < n; ++i)
    {
        const float l = a.l[(size_t) i], rr = a.r[(size_t) i];
        if (! std::isfinite (l) || ! std::isfinite (rr)) { r.finite = false; return r; }
        mono[(size_t) i] = 0.5f * (l + rr); sM += mono[(size_t) i] * mono[(size_t) i]; sS += 0.25 * (l - rr) * (l - rr);
    }
    r.side = (float) std::sqrt (sS / std::max (1e-12, sM));
    // loudness: 60 Hz high-pass (small weight for pure sub), +4 dB shelf above 1.5 kHz, loudest 50 ms
    juce::IIRFilter hp, sh; hp.setCoefficients (juce::IIRCoefficients::makeHighPass (sr, 45.0)); sh.setCoefficients (juce::IIRCoefficients::makeHighShelf (sr, 1500.0, 0.7, 1.58f));
    auto k = mono; hp.processSamples (k.data(), n); sh.processSamples (k.data(), n);
    const int win = (int) (sr * 0.05); double best = 0; std::vector<double> env;
    for (int i = 0; i + win <= n; i += win / 2) { double e = 0; for (int j = 0; j < win; ++j) e += k[(size_t) (i + j)] * k[(size_t) (i + j)]; env.push_back (std::sqrt (e / win)); best = std::max (best, env.back()); }
    r.loud = db (best);
    for (int i = (int) env.size(); --i >= 0;) if (env[(size_t) i] > best * 0.01) { r.length = (float) ((i + 1) * win / 2 / sr); break; }
    // spectrum over time: 6 log-spaced segments x 20 bands
    juce::dsp::FFT fft (11); const int N = 2048; std::vector<float> buf (N * 2);
    std::vector<double> avg (N / 2, 0.0);
    const double segT[7] = { 0, 0.03, 0.1, 0.25, 0.6, 1.3, 3.0 };
    r.feat.assign (120, 0.0f);
    for (int s = 0; s < 6; ++s)
    {
        std::vector<double> spec (N / 2, 0.0); int cnt = 0;
        const int from = (int) (segT[s] * sr), to = (int) (segT[s + 1] * sr);
        for (int i = from; i < to && i + N < n && cnt < 24; i += std::max (N / 2, (to - from) / 24), ++cnt)
        {
            for (int j = 0; j < N; ++j) buf[(size_t) j] = mono[(size_t) (i + j)] * (0.5f - 0.5f * std::cos (kTwoPi * j / N));
            std::fill (buf.begin() + N, buf.end(), 0.0f);
            fft.performFrequencyOnlyForwardTransform (buf.data());
            for (int j = 0; j < N / 2; ++j) { const double e = buf[(size_t) j] * buf[(size_t) j]; spec[(size_t) j] += e; avg[(size_t) j] += e; }
        }
        for (int b = 0; b < 20; ++b)
        {
            const double f0 = 30.0 * std::pow (600.0, b / 20.0), f1 = 30.0 * std::pow (600.0, (b + 1) / 20.0);
            double e = 0; const int k0 = std::max (1, (int) (f0 * N / sr)), k1 = std::max (k0 + 1, (int) (f1 * N / sr));
            for (int j = k0; j < std::min (k1, N / 2); ++j) e += spec[(size_t) j];
            r.feat[(size_t) (s * 20 + b)] = (float) (10.0 * std::log10 (1e-9 + e / std::max (1, cnt)));
        }
    }
    double num = 0, den = 0; for (int j = 1; j < N / 2; ++j) { num += std::sqrt (avg[(size_t) j]) * j * sr / N; den += std::sqrt (avg[(size_t) j]); }
    r.centroid = (float) (num / std::max (1e-9, den));
    {
        juce::AudioBuffer<float> mb (1, n); mb.copyFrom (0, 0, mono.data(), n);
        auto x = prepareMono (mb, sr, 2.0); r.cents = 9999;
        if (x.size() > 2048) { auto an = analyseSound (x, sr); if (an.pitched) r.cents = centsBetween (an.f0, noteHz (note)); }
    }
    // full velocity and a long hold: must neither clip nor swell
    auto h = play (p, note, 1.0f, 4.0, 5.0, sr);
    double pk = 0, pkEarly = 0, e = 0, tail = 0; const int hn = (int) h.l.size();
    for (int i = 0; i < hn; ++i)
    {
        const double v = std::max (std::abs (h.l[(size_t) i]), std::abs (h.r[(size_t) i]));
        if (! std::isfinite (v)) { r.finite = false; return r; }
        pk = std::max (pk, v); if (i < sr) pkEarly = std::max (pkEarly, v);
        if (i > sr && i < 4 * sr) e += 0.5 * (h.l[(size_t) i] * h.l[(size_t) i] + h.r[(size_t) i] * h.r[(size_t) i]);
        if (i > 4.8 * sr) tail = std::max (tail, v);
    }
    r.peak = db (pkEarly); r.holdPeak = db (pk); r.holdRms = db (std::sqrt (e / (3 * sr))); r.tail = db (tail);
    return r;
}

static void run (const juce::File& src)
{
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = 44100;
    std::vector<PresetInfo> list;
    if (src.isDirectory())
    {
        auto files = src.findChildFiles (juce::File::findFiles, true, "*.efpreset"); files.sort();
        for (auto& f : files) { PresetInfo p; if (PresetLibrary::readHeader (f, p)) list.push_back (p); }
    }
    else list = PresetLibrary::parseFactory (src.loadFileAsString());
    auto shard = juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_LIBSHARD", "0/1"), "/", "");
    const int si = shard[0].getIntValue(), sn = std::max (1, shard[1].getIntValue());
    const juce::File wav (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_LIBWAV", {}));
    if (wav != juce::File()) wav.createDirectory();
    EchoformProcessor p; p.setPlayConfigDetails (0, 2, sr, 512);
    for (int i = si; i < (int) list.size(); i += sn)
    {
        auto& pr = list[(size_t) i];
        if (! p.loadLibraryPreset (pr)) { std::cout << i << "\t" << pr.name << "\tLOADFAIL\n"; continue; }
        Audio a;
        const auto m = measure (p, pr.note, pr.hold, sr, &a);
        std::cout << i << "\t" << pr.name << "\t" << pr.category << "\t" << (m.finite ? 1 : 0) << "\t" << m.peak << "\t" << m.loud << "\t" << m.holdRms << "\t" << m.holdPeak
                  << "\t" << m.length << "\t" << m.centroid << "\t" << m.side << "\t" << m.cents << "\t" << m.tail << "\t";
        for (auto f : m.feat) std::cout << juce::roundToInt (f) << ",";
        std::cout << "\n";
        if (wav != juce::File())
        {
            juce::AudioBuffer<float> b (2, (int) a.l.size()); b.copyFrom (0, 0, a.l.data(), (int) a.l.size()); b.copyFrom (1, 0, a.r.data(), (int) a.r.size());
            writeWavStereo (wav.getChildFile (juce::File::createLegalFileName (juce::String (i).paddedLeft ('0', 4) + " " + pr.category + " - " + pr.name) + ".wav"), b, sr);
        }
    }
}
} // namespace libcheck
