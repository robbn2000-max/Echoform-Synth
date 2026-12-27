#include <set>
// Checks every automatable parameter through the full plug-in processor (the same path Cubase uses):
// 1. each parameter (and each option of a choice) audibly changes the output in a context where it should act,
// 2. extreme settings stay finite and within a sane level,
// 3. a set of parameters is measured against what the label promises (pitch, level, time, pan ...).

namespace sweep
{
constexpr double kSr = 48000.0;
constexpr int kBlock = 512;

struct Render { std::vector<float> l, r; };

// MIDI scenarios: (sample position, message)
using Events = std::vector<std::pair<int, juce::MidiMessage>>;

static Events noteScenario (int note = 60, float vel = 0.8f, double onSec = 0.0, double offSec = 0.6, int ch = 1)
{
    return { { (int) (onSec * kSr), juce::MidiMessage::noteOn (ch, note, vel) }, { (int) (offSec * kSr), juce::MidiMessage::noteOff (ch, note) } };
}

static juce::AudioBuffer<float> testSample()
{
    // 0.5 s, rich harmonic tone at 261.6 Hz (C3 = MIDI 60) with a decaying envelope and a click
    const int n = 24000;
    juce::AudioBuffer<float> b (2, n);
    for (int i = 0; i < n; ++i)
    {
        const float t = (float) i / 48000.0f, env = std::exp (-3.0f * t);
        float v = 0;
        for (int h = 1; h <= 8; ++h) v += std::sin (kTwoPi * 261.63f * h * t) / (float) h;
        v *= 0.35f * env;
        if (i < 200) v += 0.3f * (1.0f - i / 200.0f);
        b.setSample (0, i, v); b.setSample (1, i, v * (0.8f + 0.2f * std::sin (t * 20.0f)));
    }
    return b;
}

struct Context
{
    std::map<juce::String, float> values;
    Events events;
    double seconds = 1.2;
    bool sample = false;
    bool sidechainAudio = false;
    bool kickSample = false;
    bool bassSample = false;
};

static Render render (const Context& c)
{
    EchoformProcessor p;
    if (c.sample) { auto s = testSample(); p.loadSamplerBuffer (s, kSr, "Sweep", {}); }   // loading sets root/fine, so values come after
    if (c.kickSample || c.bassSample)
    {
        static const juce::File wav = []
        {
            auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("cell-sweep-kick.wav");
            juce::AudioBuffer<float> k (1, 12000);
            for (int i = 0; i < 12000; ++i) k.setSample (0, i, 0.8f * std::sin (kTwoPi * (60.0f + 200.0f * std::exp (-i / 900.0f)) * i / 48000.0f) * std::exp (-i / 4000.0f));
            writeWavStereo (f, k, 48000);
            return f;
        }();
        juce::String err;
        if (c.kickSample) p.loadKickFile (wav, err);
        if (c.bassSample)
        {
            static const juce::File bwav = []
            {
                auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("cell-sweep-bass.wav");
                auto s = testSample(); writeWavStereo (f, s, kSr); return f;
            }();
            p.loadBassSampleFile (bwav, err);
        }
    }
    for (auto& [k, v] : c.values) p.setParamValue (k, v);
    p.setPlayConfigDetails (0, 2, kSr, kBlock);
    if (c.sidechainAudio) p.getBus (true, 1)->enable (true);
    p.prepareToPlay (kSr, kBlock);
    const int total = (int) (c.seconds * kSr);
    Render out; out.l.reserve ((size_t) total); out.r.reserve ((size_t) total);
    juce::AudioBuffer<float> b (2, kBlock);
    for (int pos = 0; pos < total; pos += kBlock)
    {
        b.clear();
        if (c.sidechainAudio)
            for (int i = 0; i < kBlock; ++i)
            {
                const int k = pos + i;
                const float kick = (k % 24000) < 4000 ? 0.9f * std::sin (k * 0.02f) : 0.0f;   // 2 hits per second
                b.setSample (0, i, kick); b.setSample (1, i, kick);
            }
        juce::MidiBuffer midi;
        for (auto& [at, m] : c.events) if (at >= pos && at < pos + kBlock) midi.addEvent (m, at - pos);
        p.processBlock (b, midi);
        for (int i = 0; i < kBlock && pos + i < total; ++i) { out.l.push_back (b.getSample (0, i)); out.r.push_back (b.getSample (1, i)); }
    }
    p.releaseResources();
    return out;
}

// compact feature vector: log RMS envelope (40 ms frames), log band energies (24 bands) per third, stereo side ratio
static std::vector<float> features (const Render& r)
{
    std::vector<float> f;
    const int n = (int) r.l.size(), fr = (int) (0.04 * kSr);
    for (int s = 0; s + fr <= n; s += fr)
    {
        double e = 0; for (int i = s; i < s + fr; ++i) e += 0.5 * (r.l[(size_t) i] * r.l[(size_t) i] + r.r[(size_t) i] * r.r[(size_t) i]);
        f.push_back ((float) (10.0 * std::log10 (e / fr + 1e-10)) / 20.0f);
    }
    juce::dsp::FFT fft (11);
    const int N = 2048;
    for (int part = 0; part < 3; ++part)
    {
        std::vector<double> bands (24, 0.0);
        const int s0 = part * n / 3, s1 = (part + 1) * n / 3;
        for (int s = s0; s + N <= s1; s += N)
        {
            std::vector<float> buf ((size_t) N * 2, 0.0f);
            for (int i = 0; i < N; ++i) buf[(size_t) i] = 0.5f * (r.l[(size_t) (s + i)] + r.r[(size_t) (s + i)]) * (0.5f - 0.5f * std::cos (kTwoPi * i / N));
            fft.performFrequencyOnlyForwardTransform (buf.data());
            for (int k = 1; k < N / 2; ++k)
            {
                const double hz = k * kSr / N;
                const int band = juce::jlimit (0, 23, (int) (std::log2 (hz / 30.0) * 2.4));
                bands[(size_t) band] += buf[(size_t) k] * buf[(size_t) k];
            }
        }
        for (auto e : bands) f.push_back ((float) (10.0 * std::log10 (e + 1e-8)) / 20.0f);
    }
    double mid = 0, side = 0;
    for (int i = 0; i < n; ++i) { const double m = r.l[(size_t) i] + r.r[(size_t) i], sd = r.l[(size_t) i] - r.r[(size_t) i]; mid += m * m; side += sd * sd; }
    f.push_back ((float) (4.0 * std::sqrt (side / (mid + side + 1e-12))));
    return f;
}

static float distance (const std::vector<float>& a, const std::vector<float>& b)
{
    double d = 0; const size_t n = std::min (a.size(), b.size());
    for (size_t i = 0; i < n; ++i) d += std::abs (a[i] - b[i]);
    return (float) (d / std::max<size_t> (1, n));
}

static float peakOf (const Render& r)
{
    float pk = 0;
    for (size_t i = 0; i < r.l.size(); ++i)
    {
        if (! std::isfinite (r.l[i]) || ! std::isfinite (r.r[i])) return 1e9f;
        pk = std::max (pk, std::max (std::abs (r.l[i]), std::abs (r.r[i])));
    }
    return pk;
}

static float rms (const std::vector<float>& v, double from, double to)
{
    const int a = (int) (from * kSr), b = std::min ((int) v.size(), (int) (to * kSr));
    double e = 0; for (int i = a; i < b; ++i) e += v[(size_t) i] * v[(size_t) i];
    return (float) std::sqrt (e / std::max (1, b - a));
}

static float pitchOf (const Render& r, double from, double to)
{
    const int a = (int) (from * kSr), b = std::min ((int) r.l.size(), (int) (to * kSr));
    juce::AudioBuffer<float> mono (1, b - a);
    for (int i = a; i < b; ++i) mono.setSample (0, i - a, 0.5f * (r.l[(size_t) i] + r.r[(size_t) i]));
    auto x = prepareMono (mono, kSr, 3.0);
    return analyseSound (x, kSr).f0;
}

// ----------------------------------------------------------------- contexts
static std::map<juce::String, float> dry() { return { { "reverbMix", 0 }, { "chorusMix", 0 }, { "delayMix", 0 }, { "drift", 0 } }; }

static Context synthCtx() { Context c; c.values = dry(); c.events = noteScenario(); return c; }
static Context samplerCtx()
{
    Context c; c.values = dry(); c.values["synthOn"] = 0; c.values["smpOn"] = 1; c.sample = true; c.events = noteScenario(); return c;
}
static Context bassCtx()
{
    Context c; c.values = dry(); c.values["synthOn"] = 0; c.values["smpOn"] = 0; c.values["bassOn"] = 1; c.values["kickOn"] = 0;
    c.events = noteScenario (36, 0.9f, 0.0, 0.7); return c;
}

static Events overlap (int a, int b, int ch = 1)
{
    return { { 0, juce::MidiMessage::noteOn (ch, a, 0.8f) }, { (int) (0.3 * kSr), juce::MidiMessage::noteOn (ch, b, 0.8f) },
             { (int) (0.7 * kSr), juce::MidiMessage::noteOff (ch, a) }, { (int) (0.8 * kSr), juce::MidiMessage::noteOff (ch, b) } };
}

static Context contextFor (const juce::String& id)
{
    const auto* d = findDef (id);
    const juce::String g (d->group);
    Context c = (g == "smp" || g == "grain" || g == "smpfx") ? samplerCtx() : (g == "bass" || g == "kick") ? bassCtx() : synthCtx();
    auto& v = c.values;
    auto with = [&] (std::initializer_list<std::pair<const char*, float>> l) { for (auto& [k, x] : l) v[k] = x; };

    // oscillators
    if (id == "oscATable") with ({ { "oscAType", 1 } });
    if (id == "oscAWarpMode") with ({ { "oscAWarp", 0.7f } });
    if (id == "oscAWarp") with ({ { "oscAWarpMode", 2 } });
    if (id.startsWith ("oscB")) with ({ { "oscMix", 0.6f } });
    if (id == "oscBTable") with ({ { "oscBType", 1 } });
    if (id == "oscBWarpMode") with ({ { "oscBWarp", 0.7f } });
    if (id == "oscBWarp") with ({ { "oscBWarpMode", 2 } });
    if (id == "uniDetune" || id == "uniWidth") with ({ { "uniVoices", 5 } });
    // filter
    if (id == "reso" || id == "fltEnv" || id == "fltDrive") with ({ { "cutoff", 900 } });
    if (id == "fltKey") { with ({ { "cutoff", 900 } }); c.events = noteScenario (88); }
    // envelopes
    if (id == "modA" || id == "modD" || id == "modS" || id == "modR") with ({ { "pitchEnv", 0.5f }, { "modS", id == "modS" ? 0.0f : 0.4f } });
    if (id == "burstTime") with ({ { "burstHits", 4.0f } });
    if (id == "dropTime" || id == "dropCurve") with ({ { "dropAmt", 12.0f }, { "dropTime", id == "dropCurve" ? 0.06f : 0.04f } });
    if (id == "fmEnv") with ({ { "fmAmount", 0.2f } });
    if (id == "mixEnv") with ({ { "oscMix", 0.5f } });
    // lfo
    if (id == "lfoWave" || id == "lfoRate" || id == "lfoDelay") with ({ { "lfoAmp", 0.9f }, { "lfoPitch", 0.3f }, { "lfoRate", id == "lfoRate" ? 5.0f : 4.0f } });
    if (id == "lfoSync") with ({ { "lfoAmp", 0.9f }, { "lfoRate", 9.0f }, { "lfoDiv", 10 } });
    if (id == "lfoDiv") with ({ { "lfoAmp", 0.9f }, { "lfoSync", 1 } });
    // voice
    if (id == "voiceMode") c.events = overlap (60, 67);
    if (id == "glide") { with ({ { "voiceMode", 1 } }); c.events = overlap (48, 72); }
    if (id == "velSens") c.events = noteScenario (60, 0.3f);
    if (id == "bendRange") c.events.push_back ({ 4800, juce::MidiMessage::pitchWheel (1, 16383) });
    if (id == "wheelTarget" || id == "wheelAmount")
    { c.events.push_back ({ 0, juce::MidiMessage::controllerEvent (1, 1, 127) }); std::rotate (c.events.rbegin(), c.events.rbegin() + 1, c.events.rend()); }
    if (id == "wheelAmount") with ({ { "wheelTarget", 1 } });
    // sampler
    if (id == "smpKeytrack") c.events = noteScenario (72);
    if (id == "smpLoop" || id == "smpLoopStart" || id == "smpLoopEnd") { with ({ { "smpLoop", 1 } }); c.events = noteScenario (60, 0.8f, 0.0, 1.3); c.seconds = 1.6; }
    if (id == "smpD") with ({ { "smpS", 0.3f } });
    if (id == "smpVel") c.events = noteScenario (60, 0.3f);
    if (g == "grain") with ({ { "smpMode", 1 } });
    if (id == "grainPos") with ({ { "grainScan", 0 } });
    if (id == "smpFltMode" || id == "smpReso") with ({ { "smpCutoff", 1000 }, { "smpFltMode", id == "smpReso" ? 0.0f : v["smpFltMode"] } });
    if (id == "smpCrush" || id == "smpDownsample") c.events = noteScenario (60, 0.8f);
    // bass
    if (id == "bassDropTime") with ({ { "bassDrop", 12 } });
    if (id == "bassShape") with ({ { "bassMode", 0 } });
    if (id.startsWith ("reese")) with ({ { "bassMode", 2 } });
    if (id == "bassReso" || id == "bassFltEnv") with ({ { "bassCutoff", 300 } });
    if (id == "bassDistType") with ({ { "bassDrive", 0.8f } });
    if (id == "bassGlide" || id == "bassMono") { c.events = overlap (36, 43); with ({ { "bassGlide", id == "bassMono" ? 0.3f : v["bassGlide"] } }); }
    if (id == "bassGlideMode")
    {
        with ({ { "bassGlide", 0.5f } });
        c.events = { { 0, juce::MidiMessage::noteOn (1, 36, 0.8f) }, { (int) (0.3 * kSr), juce::MidiMessage::noteOff (1, 36) },
                     { (int) (0.4 * kSr), juce::MidiMessage::noteOn (1, 48, 0.8f) }, { (int) (0.9 * kSr), juce::MidiMessage::noteOff (1, 48) } };
    }
    if (id == "bassBend") c.events.push_back ({ 4800, juce::MidiMessage::pitchWheel (1, 0) });
    if (id == "bassS") with ({ { "bassDecay", 0.2f } });
    if (g == "kick" && id != "kickOn") with ({ { "kickOn", 1 } });
    if (id == "kickSource") c.kickSample = true;
    // Bass-Labor layers, wobble, bus
    if (id.startsWith ("bsub") && id != "bsubOn") with ({ { "bsubOn", 1 } });
    if (id.startsWith ("bsmp")) { c.bassSample = true; if (id != "bsmpOn") with ({ { "bsmpOn", 1 } }); else with ({ { "bsmpOn", 0 } }); }
    if (id.startsWith ("bLfo") && id != "bLfoAmt") with ({ { "bLfoAmt", 0.8f }, { "bassCutoff", 3000 } });
    if (id == "bLfoRate") with ({ { "bLfoSync", 0 } });
    if (id == "bLfoDiv") with ({ { "bLfoSync", 1 } });
    if (id == "bLfoShape") with ({ { "bLfoSync", 1 }, { "bLfoDiv", 4 }, { "bLfoAmt", 1.0f }, { "bassMode", 2 }, { "bassCutoff", 5000 } });
    if (id == "bassMonoLo") with ({ { "bassMode", 2 }, { "reeseWidth", 1 } });
    if (id == "smpR") c.events = noteScenario (60, 0.8f, 0.0, 0.2);
    if (id == "drift") { c.events = noteScenario (60, 0.8f, 0.0, 3.9); c.seconds = 4.0; with ({ { "oscMix", 0 }, { "ampS", 1 } }); }
    // sidechain
    if (g == "sc")
    {
        c.events = noteScenario (60, 0.8f, 0.0, 1.0);
        for (double t = 0.1; t < 1.2; t += 0.5)
        {
            c.events.push_back ({ (int) (t * kSr), juce::MidiMessage::noteOn (16, 36, 1.0f) });
            c.events.push_back ({ (int) ((t + 0.05) * kSr), juce::MidiMessage::noteOff (16, 36) });
        }
        with ({ { "ampS", 1.0f }, { "scSource", id == "scSource" ? 0.0f : 2.0f }, { "scAmount", id == "scAmount" ? 0.0f : 1.0f } });
        if (id == "scThreshold") { c.sidechainAudio = true; with ({ { "scSource", 1 } }); }
        if (id == "scSource") c.sidechainAudio = true;
        if (id == "scTarget") { with ({ { "bassOn", 1 }, { "kickOn", 0 } }); }
        if (id == "scChan") with ({ { "scChan", 15 } });
    }
    // scale: E (64) is not in C minor
    if (g == "scale") { c.events = noteScenario (64); if (id != "scaleOn") with ({ { "scaleOn", 1 } }); }
    // effects
    if (id == "chorusRate" || id == "chorusDepth") with ({ { "chorusMix", 0.8f } });
    if (id == "delaySync" || id == "delayDiv" || id == "delayTime" || id == "delayFb" || id == "delayPing")
    { with ({ { "delayMix", 0.6f } }); c.events = noteScenario (60, 0.8f, 0.0, 0.15); c.seconds = 1.6; }
    if (id == "delayDiv") with ({ { "delaySync", 1 } });
    if (id == "delayTime") with ({ { "delaySync", 0 } });
    if (id == "delayMix") { c.events = noteScenario (60, 0.8f, 0.0, 0.15); c.seconds = 1.6; }
    if (id == "reverbSize" || id == "reverbDamp") { with ({ { "reverbMix", 0.6f } }); c.events = noteScenario (60, 0.8f, 0.0, 0.2); }
    if (id == "reverbMix") c.events = noteScenario (60, 0.8f, 0.0, 0.2);
    if (id.startsWith ("fxWidth")) with ({ { "oscAWave", 0.7f }, { "fxWidth", 0.6f } });
    // rack modules: switched on, with settings that let the other controls be heard
    struct Rack { const char* prefix; std::map<juce::String, float> on; };
    static const std::vector<Rack> rack {
        { "gate", { { "gateOn", 1 }, { "gateThr", -20 }, { "ampR", 0.6f } } }, { "comp", { { "compOn", 1 }, { "compThr", -40 }, { "compRatio", 8 } } },
        { "drv", { { "drvOn", 1 }, { "drvCab", 0 }, { "drvGain", 0.5f } } }, { "eq", { { "eqOn", 1 }, { "eqMid", 14 } } }, { "phs", { { "phsOn", 1 }, { "phsRate", 2 } } }, { "flg", { { "flgOn", 1 }, { "flgRate", 2 } } },
        { "rng", { { "rngMix", 0.8f } } }, { "trm", { { "trmOn", 1 }, { "trmDepth", 0.9f }, { "trmSync", 0 } } }, { "lof", { { "lofOn", 1 } } }, { "lim", { { "limOn", 1 }, { "limGain", 18 } } }, { "delayType", { { "delayMix", 0.6f } } }, { "reverbType", { { "reverbMix", 0.6f } } }, { "reverbPre", { { "reverbMix", 0.6f }, { "reverbType", 2 } } }, { "reverbCut", { { "reverbMix", 0.8f }, { "reverbType", 2 } } } };
    for (auto& r : rack) if (id.startsWith (r.prefix)) for (auto& [k, v] : r.on) c.values[k] = v;
    if (id == "trmDiv" || id == "trmSync") with ({ { "trmSync", 1 }, { "trmRate", 3.3f } });
    if (id == "fxToSampler") c = samplerCtx(); if (id == "fxToBass") c = bassCtx();
    if (id.startsWith ("fxTo")) with ({ { "drvOn", 1 }, { "drvType", 3 }, { "drvGain", 0.8f }, { "drvCab", 1 } });
    return c;
}

// values to compare for each parameter
static std::vector<std::pair<float, float>> comparisons (const ParamDef& d)
{
    std::vector<std::pair<float, float>> out;
    const juce::String cid (d.id);
    if (cid == "synthChan" || cid == "smpChan" || cid == "bassChan") return { { 0.0f, 2.0f }, { 0.0f, 16.0f } };   // notes arrive on channel 1
    if (d.type == PType::Choice)
    {
        for (int k = (int) d.min + 1; k <= (int) d.max; ++k) out.push_back ({ d.min, (float) k });
        return out;
    }
    float lo = d.min, hi = d.max;
    const juce::String id (d.id);
    // a few ranges where the extremes are not the meaningful contrast
    if (id == "smpRoot") { lo = 48; hi = 72; }
    if (id == "smpKeyLow") { lo = 0; hi = 70; }
    if (id == "smpKeyHigh" || id == "bassKeyHigh") { lo = 20; hi = 127; }
    if (id == "bassKeyLow") { lo = 0; hi = 50; }

    if (id == "lfoDelay") hi = 0.8f;
    if (id == "grainPos") hi = 0.5f;   // the position wraps around: 1.0 is the same spot as 0.0
    if (id == "ampD" || id == "modD") { lo = 0.02f; hi = 2.0f; }
    if (id == "ampA" || id == "modA" || id == "smpA" || id == "bassA") hi = 0.5f;
    if (id == "ampR" || id == "modR" || id == "smpR" || id == "bassR") { lo = 0.01f; hi = 1.0f; }
    if (id == "smpD") { lo = 0.02f; hi = 2.0f; }
    if (id == "bassDecay") { lo = 0.1f; hi = 2.0f; }
    if (id == "glide") hi = 0.4f;
    if (id == "scChan") { lo = 15; hi = 0; }
    out.push_back ({ lo, hi });
    return out;
}

static juce::String fmt (const ParamDef& d, float v)
{
    if (d.type == PType::Choice) return juce::StringArray::fromTokens (juce::String::fromUTF8 (d.choices), "|", "")[(int) v];
    return juce::String (v, 3);
}
} // namespace sweep

static void testEveryParam()
{
    using namespace sweep;
    std::cout << "[Regler] jeder Parameter im kompletten Plug-in\n";
    juce::ScopedJuceInitialiser_GUI init;
    { std::set<juce::String> ids; juce::StringArray dup; for (auto& d : paramDefs()) if (! ids.insert (d.id).second) dup.add (d.id);
      CHECK (dup.isEmpty(), "Parameter-IDs eindeutig" + (dup.isEmpty() ? juce::String() : ": doppelt " + dup.joinIntoString (", "))); }

    // noise floor: same settings rendered twice (drift / noise / random grains are not seeded identically)
    float floor = 0;
    for (auto mk : { synthCtx, samplerCtx, bassCtx })
    {
        auto c = mk();
        floor = std::max (floor, distance (features (render (c)), features (render (c))));
    }
    const float threshold = std::max (0.01f, floor * 3.0f);
    std::cout << "  info: Rauschboden " << floor << ", Schwelle " << threshold << "\n";

    int checked = 0, options = 0;
    juce::StringArray noEffect, unstable;
    for (auto& d : paramDefs())
    {
        const juce::String id (d.id);
        if (id == "drift") { ++checked; continue; }   // pitch-only and slow: measured below
        if (juce::String (d.group) == "scale")
        {
            // E (64) must sound exactly when the chosen scale contains it (or snapping is on)
            for (int k = (int) d.min; k <= (int) d.max; ++k)
            {
                auto c = contextFor (id); c.values[id] = (float) k;
                const bool on = c.values["scaleOn"] > 0.5f, snap = c.values.count ("scaleMode") && c.values["scaleMode"] > 0.5f;
                const int root = c.values.count ("scaleRoot") ? (int) c.values["scaleRoot"] : 0, type = c.values.count ("scaleType") ? (int) c.values["scaleType"] : 1;
                const bool want = ! on || snap || scaleContains (root, type, 64);
                const bool got = peakOf (render (c)) > 1e-3f;
                if (want != got) noEffect.add (id + " " + fmt (d, (float) k) + " (E " + (got ? "klingt" : "stumm") + ", erwartet " + (want ? "klingt" : "stumm") + ")");
                ++options;
            }
            ++checked; continue;
        }
        for (auto [lo, hi] : comparisons (d))
        {
            auto a = contextFor (id); a.values[id] = lo;
            auto b = contextFor (id); b.values[id] = hi;
            const auto ra = render (a), rb = render (b);
            const float pa = peakOf (ra), pb = peakOf (rb);
            if (pa > 4.0f || pb > 4.0f) unstable.add (id + " (" + fmt (d, pa > 4.0f ? lo : hi) + ", Spitze " + juce::String (std::max (pa, pb), 2) + ")");
            const float dist = distance (features (ra), features (rb));
            if (dist < threshold) noEffect.add (id + " " + fmt (d, lo) + " -> " + fmt (d, hi) + " (" + juce::String (dist, 4) + ")");
            ++options;
        }
        ++checked;
    }
    CHECK (unstable.isEmpty(), juce::String (checked) + " Parameter: Extremwerte bleiben endlich und unter +12 dB" + (unstable.isEmpty() ? juce::String() : ": " + unstable.joinIntoString (", ")));
    CHECK (noEffect.isEmpty(), juce::String (options) + " Einstellungen veraendern hoerbar den Klang" + (noEffect.isEmpty() ? juce::String() : "; ohne Wirkung: " + noEffect.joinIntoString ("; ")));

    // ---- measured against what the control promises
    std::cout << "[Regler] Genauigkeit\n";
    auto pure = [] (std::map<juce::String, float> extra)
    {
        auto c = synthCtx();
        for (auto [k, v] : std::map<juce::String, float> { { "oscMix", 0 }, { "oscAWave", 0 }, { "cutoff", 20000 }, { "fltEnv", 0 }, { "ampS", 1 } }) c.values[k] = v;
        for (auto& [k, v] : extra) c.values[k] = v;
        return c;
    };
    const float f60 = pitchOf (render (pure ({})), 0.1, 0.5);
    CHECK (std::abs (1200 * std::log2 (f60 / 261.63f)) < 10, "C3 (MIDI 60) klingt mit " + juce::String (f60, 1) + " Hz");
    auto ratioCents = [&] (std::map<juce::String, float> m, float wantCents, const juce::String& what)
    {
        const float f = pitchOf (render (pure (m)), 0.1, 0.5);
        const float cents = 1200 * std::log2 (f / f60);
        CHECK (std::abs (cents - wantCents) < 8, what + ": " + juce::String (cents, 1) + " ct (soll " + juce::String (wantCents, 0) + ")");
    };
    ratioCents ({ { "oscAOct", 1 } }, 1200, "Osc A Oktave +1");
    ratioCents ({ { "oscASemi", 7 } }, 700, "Osc A Halbton +7");
    ratioCents ({ { "oscAFine", 50 } }, 50, "Osc A Fein +50 ct");
    {
        auto c = pure ({ { "bendRange", 12 } });
        c.events.push_back ({ 0, juce::MidiMessage::pitchWheel (1, 16383) });
        std::rotate (c.events.rbegin(), c.events.rbegin() + 1, c.events.rend());
        const float f = pitchOf (render (c), 0.15, 0.5);
        CHECK (std::abs (1200 * std::log2 (f / f60) - 1200) < 15, "Pitchbend-Bereich 12: " + juce::String (1200 * std::log2 (f / f60), 0) + " ct");
    }
    {
        const auto a = render (pure ({ { "synthLevel", 0 } })), b = render (pure ({ { "synthLevel", -12 } }));
        const float db = 20 * std::log10 (rms (b.l, 0.1, 0.5) / rms (a.l, 0.1, 0.5));
        CHECK (std::abs (db + 12) < 0.5f, "Synth-Pegel -12 dB: " + juce::String (db, 2) + " dB");
        const auto m = render (pure ({ { "synthLevel", 0 }, { "master", -6 } }));
        const float dbm = 20 * std::log10 (rms (m.l, 0.1, 0.5) / rms (a.l, 0.1, 0.5));
        CHECK (std::abs (dbm + 6) < 0.5f, "Master -6 dB: " + juce::String (dbm, 2) + " dB");
    }
    {
        const auto r = render (pure ({ { "ampA", 0.3f } }));
        int t90 = 0; const float target = 0.9f * rms (r.l, 0.4, 0.55);
        for (int s = 0; s < (int) (0.6 * kSr); s += 240) if (rms (r.l, s / kSr, s / kSr + 0.01) >= target) { t90 = s; break; }
        CHECK (std::abs (t90 / kSr - 0.3) < 0.1, "Attack 300 ms: 90 % nach " + juce::String (1000 * t90 / kSr, 0) + " ms");
    }
    {
        auto c = pure ({ { "ampR", 0.5f } });
        const auto r = render (c);
        const float before = rms (r.l, 0.5, 0.59), after = rms (r.l, 0.85, 0.95);
        const float db = 20 * std::log10 (after / before);
        CHECK (db < -6 && db > -60, "Release 500 ms: nach 300 ms " + juce::String (db, 1) + " dB leiser (klingt aus, bricht nicht ab)");
    }
    {
        auto c = pure ({ { "cutoff", 400 }, { "oscAWave", 0.5f } }), d = pure ({ { "cutoff", 8000 }, { "oscAWave", 0.5f } });
        auto centroid = [] (const Render& r)
        {
            juce::dsp::FFT fft (12); std::vector<float> buf (8192, 0.0f);
            for (int i = 0; i < 4096; ++i) buf[(size_t) i] = r.l[(size_t) (9600 + i)] * (0.5f - 0.5f * std::cos (kTwoPi * i / 4096));
            fft.performFrequencyOnlyForwardTransform (buf.data());
            double num = 0, den = 0; for (int k = 1; k < 2048; ++k) { num += k * buf[(size_t) k]; den += buf[(size_t) k]; }
            return (float) (num / den * kSr / 4096);
        };
        const float a = centroid (render (c)), b = centroid (render (d));
        CHECK (a < b * 0.5f, "Cutoff 400 Hz vs 8 kHz: Schwerpunkt " + juce::String (a, 0) + " / " + juce::String (b, 0) + " Hz");
    }
    {
        auto c = samplerCtx(); c.values["smpPan"] = -1;
        const auto r = render (c);
        CHECK (rms (r.r, 0.0, 0.4) < 0.05f * rms (r.l, 0.0, 0.4), "Sampler-Pan ganz links: rechts " + juce::String (20 * std::log10 (rms (r.r, 0, 0.4) / rms (r.l, 0, 0.4) + 1e-9f), 0) + " dB");
        auto e = samplerCtx(); auto t = samplerCtx(); t.values["smpTune"] = 12;
        const float fe = pitchOf (render (e), 0.02, 0.3), ft = pitchOf (render (t), 0.02, 0.3);
        CHECK (std::abs (1200 * std::log2 (fe / 261.63f)) < 10, "Sampler spielt C3 auf Grundton: " + juce::String (fe, 1) + " Hz");
        CHECK (std::abs (1200 * std::log2 (ft / fe) - 1200) < 10, "Sampler Transponierung +12: " + juce::String (1200 * std::log2 (ft / fe), 0) + " ct");
        auto rt = samplerCtx(); rt.values["smpRoot"] = 48;
        const float fr = pitchOf (render (rt), 0.02, 0.3);
        CHECK (std::abs (1200 * std::log2 (fr / fe) - 1200) < 10, "Sampler Grundton C2: C3 klingt eine Oktave hoeher (" + juce::String (1200 * std::log2 (fr / fe), 0) + " ct)");
    }
    {
        auto b0 = bassCtx(); b0.values["bassMode"] = 0; b0.values["bassDrop"] = 0;
        auto b1 = b0; b1.values["bassOct"] = 1;
        const float f0 = pitchOf (render (b0), 0.1, 0.5), f1 = pitchOf (render (b1), 0.1, 0.5);
        CHECK (std::abs (1200 * std::log2 (f0 / 65.41f)) < 15, "Bass C1 (MIDI 36): " + juce::String (f0, 1) + " Hz");
        CHECK (std::abs (1200 * std::log2 (f1 / f0) - 1200) < 15, "Bass Oktave +1: " + juce::String (1200 * std::log2 (f1 / f0), 0) + " ct");
    }
    {
        auto c = pure ({ { "lfoAmp", 1.0f }, { "lfoRate", 4.0f } });
        c.events = noteScenario (60, 0.8f, 0.0, 1.9); c.seconds = 2.0;
        const auto r = render (c);
        std::vector<float> env;
        for (double t = 0.2; t < 1.9; t += 0.005) env.push_back (rms (r.l, t, t + 0.005));
        double mean = 0; for (auto e : env) mean += e; mean /= (double) env.size();
        std::vector<double> ac (130, 0.0);
        for (int lag = 1; lag < 130; ++lag)
        {
            for (size_t i = 0; i + (size_t) lag < env.size(); ++i) ac[(size_t) lag] += (env[i] - mean) * (env[i + (size_t) lag] - mean);
            ac[(size_t) lag] /= (double) (env.size() - (size_t) lag);
        }
        const double top = *std::max_element (ac.begin() + 10, ac.end());
        int best = 10;
        for (int lag = 11; lag < 129; ++lag) if (ac[(size_t) lag] > 0.8 * top && ac[(size_t) lag] >= ac[(size_t) lag - 1] && ac[(size_t) lag] >= ac[(size_t) lag + 1]) { best = lag; break; }
        const float hz = 1.0f / (best * 0.005f);
        CHECK (std::abs (hz - 4.0f) < 0.4f, "LFO-Rate 4 Hz (Tremolo): " + juce::String (hz, 2) + " Hz");
    }
    {
        auto spread = [&] (float drift)
        {
            auto c = pure ({ { "drift", drift } }); c.events = noteScenario (60, 0.8f, 0.0, 5.9); c.seconds = 6.0;
            const auto r = render (c);
            float lo = 1e9f, hi = 0;
            for (double t = 0.2; t < 5.6; t += 0.4) { const float f = pitchOf (r, t, t + 0.3); lo = std::min (lo, f); hi = std::max (hi, f); }
            return 1200.0f * std::log2 (hi / lo);
        };
        const float d0 = spread (0), d1 = spread (1);
        CHECK (d0 < 1.0f && d1 > 8.0f && d1 < 80.0f, "Analog-Drift: Tonhoehe schwankt um " + juce::String (d0, 1) + " ct (0 %) / " + juce::String (d1, 1) + " ct (100 %)");
    }
    {
        auto c = synthCtx(); c.values["delayMix"] = 0.5f; c.values["delaySync"] = 0; c.values["delayTime"] = 300; c.values["delayFb"] = 0;
        c.values["ampR"] = 0.01f; c.values["ampA"] = 0.001f;
        c.events = noteScenario (60, 0.8f, 0.0, 0.05); c.seconds = 0.8;
        const auto r = render (c);
        int echoAt = 0; float bestE = 0;
        for (double t = 0.15; t < 0.6; t += 0.005) { const float e = rms (r.l, t, t + 0.01) + rms (r.r, t, t + 0.01); if (e > bestE) { bestE = e; echoAt = (int) (t * 1000); } }
        CHECK (std::abs (echoAt - 300) < 25, "Delay-Zeit 300 ms: Echo bei " + juce::String (echoAt) + " ms");
    }
}
