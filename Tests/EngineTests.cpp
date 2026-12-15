// Headless tests for the Echoform engines (run: ./EchoformTests)
#include "../Source/PluginProcessor.h"
#include <iostream>

using namespace ef;

static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { ++failures; std::cout << "  FAIL: " << msg << "\n"; } else std::cout << "  ok:   " << msg << "\n"; } while (0)

static ValueGetter defaults (std::map<juce::String, float> over = {})
{
    return [over] (const char* id) { auto it = over.find (id); if (it != over.end()) return it->second; return findDef (id)->def; };
}

static bool finiteAndAudible (const std::vector<float>& v, float& peak)
{
    peak = 0; for (auto x : v) { if (! std::isfinite (x)) return false; peak = std::max (peak, std::abs (x)); }
    return peak > 1e-3f;
}

static void testSynthPresets()
{
    std::cout << "[Synth] factory presets render\n";
    for (auto& pr : factoryPresets())
    {
        std::map<juce::String, float> m; for (auto& [k, v] : pr.values) m[k] = v;
        auto p = makeSynthParams (defaults (m));
        std::vector<float> out (44100);
        SynthEngine::renderNote (p, 60, 0.8f, 30000, 44100, 44100.0, out.data());
        float peak; bool ok = finiteAndAudible (out, peak);
        CHECK (ok && peak < 4.0f, juce::String (pr.name) + " peak=" + juce::String (peak, 3));
    }
}

static void testSynthModes()
{
    std::cout << "[Synth] poly/mono/legato + glide + filter modes\n";
    for (int mode = 0; mode < 3; ++mode)
        for (int flt = 0; flt < 5; ++flt)
        {
            SynthEngine e; e.prepare (48000);
            e.setParams (makeSynthParams (defaults ({ { "voiceMode", (float) mode }, { "fltMode", (float) flt }, { "glide", 0.1f }, { "lfoPitch", 0.5f } })));
            juce::AudioBuffer<float> b (2, 48000); b.clear();
            e.handleMidi (juce::MidiMessage::noteOn (1, 60, 0.9f));
            e.render (b, 0, 12000);
            e.handleMidi (juce::MidiMessage::noteOn (1, 67, 0.9f));
            e.handleMidi (juce::MidiMessage::noteOn (1, 64, 0.9f));
            e.render (b, 12000, 12000);
            e.handleMidi (juce::MidiMessage::noteOff (1, 60)); e.handleMidi (juce::MidiMessage::noteOff (1, 67)); e.handleMidi (juce::MidiMessage::noteOff (1, 64));
            e.render (b, 24000, 24000);
            const int voices = e.activeVoiceCount();
            float peak = b.getMagnitude (0, 48000);
            bool finite = true; for (int i = 0; i < 48000; ++i) finite &= std::isfinite (b.getSample (0, i));
            if (! (finite && peak > 1e-3f && peak < 4.0f && voices == 0))
                CHECK (false, "mode " + juce::String (mode) + " filter " + juce::String (flt) + " peak " + juce::String (peak) + " voices " + juce::String (voices));
        }
    CHECK (true, "15 combinations rendered");
}

static void testSampler()
{
    std::cout << "[Sampler] classic, loop, reverse, granular, mangling\n";
    SampleData::Ptr s = new SampleData();
    s->audio.setSize (2, 44100); s->sampleRate = 44100;
    for (int i = 0; i < 44100; ++i) { const float v = 0.5f * std::sin (kTwoPi * 220.0f * i / 44100.0f) * (1.0f - i / 44100.0f); s->audio.setSample (0, i, v); s->audio.setSample (1, i, v); }
    struct Case { const char* name; std::map<juce::String, float> p; };
    std::vector<Case> cases {
        { "classic", {} }, { "loop", { { "smpLoop", 1 } } }, { "reverse", { { "smpReverse", 1 } } },
        { "reverse loop", { { "smpReverse", 1 }, { "smpLoop", 1 } } },
        { "granular", { { "smpMode", 1 }, { "grainScan", 0.5f }, { "grainPitch", 3 } } },
        { "granular reverse freeze", { { "smpMode", 1 }, { "grainScan", 0 }, { "smpReverse", 1 } } },
        { "crush+downsample+drive+bp", { { "smpCrush", 0.8f }, { "smpDownsample", 0.7f }, { "smpDrive", 0.6f }, { "smpFltMode", 1 }, { "smpCutoff", 1500 } } },
    };
    for (auto& c : cases)
    {
        SamplerEngine e; e.prepare (48000); e.setParams (makeSamplerParams (defaults (c.p))); e.setSample (s);
        juce::AudioBuffer<float> b (2, 96000); b.clear();
        e.handleMidi (juce::MidiMessage::noteOn (1, 72, 0.9f));
        e.render (b, 0, 60000);
        e.handleMidi (juce::MidiMessage::noteOff (1, 72));
        e.render (b, 60000, 36000);
        float peak = b.getMagnitude (0, 96000);
        bool finite = true; for (int i = 0; i < 96000; ++i) finite &= std::isfinite (b.getSample (0, i)) && std::isfinite (b.getSample (1, i));
        CHECK (finite && peak > 1e-3f && peak < 4.0f, juce::String (c.name) + " peak=" + juce::String (peak, 3));
    }
    // channel / key-range filtering
    SamplerEngine e; e.prepare (48000); e.setParams (makeSamplerParams (defaults ({ { "smpChan", 2 }, { "smpKeyLow", 60 }, { "smpKeyHigh", 70 } }))); e.setSample (s);
    juce::AudioBuffer<float> b (2, 4800); b.clear();
    e.handleMidi (juce::MidiMessage::noteOn (1, 65, 0.9f));  // wrong channel
    e.handleMidi (juce::MidiMessage::noteOn (2, 80, 0.9f));  // outside range
    e.render (b, 0, 4800);
    CHECK (b.getMagnitude (0, 4800) == 0.0f, "MIDI channel + key range filter");
}

static void testAnalysis()
{
    std::cout << "[Analyse] pitch + envelope detection\n";
    for (float f : { 82.4f, 220.0f, 440.0f, 1046.5f })
    {
        std::vector<float> x (44100);
        for (int i = 0; i < 44100; ++i) x[(size_t) i] = 0.6f * (std::sin (kTwoPi * f * i / 44100.0f) + 0.4f * std::sin (2 * kTwoPi * f * i / 44100.0f)) * std::exp (-i / 30000.0f);
        auto a = analyseSound (x, 44100.0);
        const float err = std::abs (1200.0f * std::log2 (std::max (1.0f, a.f0) / f));
        CHECK (a.pitched && err < 15.0f, "f0 " + juce::String (f) + " Hz -> " + juce::String (a.f0, 1) + " Hz (" + juce::String (err, 1) + " ct)");
    }
    std::vector<float> noise (44100); juce::Random r (1);
    for (auto& v : noise) v = r.nextFloat() * 2 - 1;
    auto a = analyseSound (noise, 44100.0);
    CHECK (! a.pitched && a.noisiness > 0.3f, "white noise -> unpitched, noisiness " + juce::String (a.noisiness, 2));
}

static void testMatcher (int quality, int kind)
{
    std::cout << "[Matcher] quality " << quality << (kind == 0 ? " synth target\n" : " plucked-string target\n");
    // target: a plucky filtered saw at A3 played by the engine itself with a hidden patch
    std::map<juce::String, float> hidden { { "oscAWave", 0.55f }, { "oscMix", 0.0f }, { "cutoff", 900 }, { "fltEnv", 0.5f }, { "modD", 0.25f },
                                           { "reso", 0.35f }, { "ampA", 0.002f }, { "ampD", 0.7f }, { "ampS", 0.0f }, { "ampR", 0.4f }, { "drift", 0 } };
    auto hp = makeSynthParams (defaults (hidden));
    const double sr = 44100.0;
    std::vector<float> target ((size_t) sr * 1);
    if (kind == 0) SynthEngine::renderNote (hp, 57, 0.8f, (int) (0.6 * sr), (int) target.size(), sr, target.data());
    else
    {
        // Karplus-Strong plucked string at A3 (not producible exactly by the synth)
        const int period = (int) (sr / 220.0); std::vector<float> d ((size_t) period); juce::Random r (3);
        for (auto& v : d) v = r.nextFloat() * 2 - 1;
        for (size_t i = 0; i < target.size(); ++i) { const size_t k = i % (size_t) period; const float o = d[k]; d[k] = 0.996f * 0.5f * (d[k] + d[(k + 1) % (size_t) period]); target[i] = o; }
    }
    float pk = 0; for (auto v : target) pk = std::max (pk, std::abs (v)); for (auto& v : target) v /= pk;
    auto analysis = analyseSound (target, sr);
    CHECK (analysis.pitched && analysis.midiNote == 57, "detected note " + juce::String (analysis.midiNote));

    std::map<juce::String, float> base; for (auto& d : paramDefs()) if (isSynthParam (d)) base[d.id] = d.def;
    SoundMatcher m;
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    m.start (target, sr, analysis, base, quality);
    while (m.running()) juce::Thread::sleep (50);
    const float initLoss = m.evaluate (base);
    if (kind == 0) { auto hv = base; for (auto& [k, v] : hidden) hv[k] = v; std::cout << "     hidden-patch loss " << m.evaluate (hv) << ", hold " << analysis.holdTime << "\n"; }
    const auto secs = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
    auto res = m.results();
    CHECK (! res.empty(), "matcher produced " + juce::String ((int) res.size()) + " variants in " + juce::String (secs, 1) + " s");
    if (! res.empty())
    {
        std::cout << "     default-patch loss " << initLoss << " (score " << SoundMatcher::lossToScore (initLoss) << ")  ->  best loss "
                  << res[0].loss << " (score " << res[0].score << ")\n";
        CHECK (res[0].loss < initLoss * 0.6f, "best match clearly better than default patch");
        if (kind == 0) CHECK (res[0].score >= 60, "similarity score of exact-reproducible sound >= 60");
    }
}

static void testProcessorAndState()
{
    std::cout << "[Plugin] processor, programs, state round-trip with embedded sample\n";
    juce::ScopedJuceInitialiser_GUI init;
    EchoformProcessor p;
    p.setPlayConfigDetails (0, 2, 48000, 512);
    p.prepareToPlay (48000, 512);
    juce::AudioBuffer<float> b (2, 512);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 10);
    float peak = 0;
    for (int blk = 0; blk < 40; ++blk) { p.processBlock (b, midi); midi.clear(); peak = std::max (peak, b.getMagnitude (0, 512)); }
    CHECK (peak > 1e-3f && peak <= 1.0f, "processBlock produces audio, peak " + juce::String (peak, 3));

    for (int i = 0; i < p.getNumPrograms(); ++i) p.setCurrentProgram (i);
    CHECK (p.getNumPrograms() >= 10, juce::String (p.getNumPrograms()) + " factory programs");

    juce::AudioBuffer<float> smp (1, 22050);
    for (int i = 0; i < 22050; ++i) smp.setSample (0, i, 0.4f * std::sin (kTwoPi * 330.0f * i / 44100.0f));
    p.loadSamplerBuffer (smp, 44100.0, "Testton", {});
    p.setParamValue ("cutoff", 1234.0f);
    juce::MemoryBlock state; p.getStateInformation (state);
    CHECK (state.getSize() > 1000, "state size " + juce::String ((int) state.getSize()) + " bytes");

    EchoformProcessor q;
    q.setStateInformation (state.getData(), (int) state.getSize());
    CHECK (std::abs (q.getParamValue ("cutoff") - 1234.0f) < 1.0f, "parameter restored (cutoff " + juce::String (q.getParamValue ("cutoff"), 1) + ")");
    CHECK (q.getSample() != nullptr && q.getSample()->audio.getNumSamples() == 22050, "embedded sample restored");
    CHECK (q.getSample() != nullptr && q.getSample()->name == "Testton", "sample name restored");

    // editor construction (headless)
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    CHECK (ed != nullptr && ed->getWidth() > 0, "editor created " + juce::String (ed->getWidth()) + "x" + juce::String (ed->getHeight()));
    ed.reset();
    p.releaseResources();
}

static juce::TextButton* findButton (juce::Component& c, const juce::String& text)
{
    if (auto* b = dynamic_cast<juce::TextButton*> (&c)) if (b->getButtonText() == text) return b;
    for (auto* ch : c.getChildren()) if (auto* r = findButton (*ch, text)) return r;
    return nullptr;
}

static void snapshots (const juce::File& dir)
{
    juce::ScopedJuceInitialiser_GUI init;
    dir.createDirectory();
    EchoformProcessor p;
    p.setPlayConfigDetails (0, 2, 44100, 512);
    p.prepareToPlay (44100, 512);
    p.setCurrentProgram (4);
    // demo audio: decaying plucked tone
    const double sr = 44100; juce::AudioBuffer<float> buf (1, (int) sr * 2);
    for (int i = 0; i < buf.getNumSamples(); ++i)
    {
        const float t = (float) (i / sr);
        float v = 0; for (int h = 1; h < 8; ++h) v += std::sin (kTwoPi * 196.0f * h * t) / (float) h * std::exp (-t * (1.5f + h));
        buf.setSample (0, i, 0.5f * v);
    }
    auto wav = dir.getChildFile ("Demo-Pluck.wav");
    {
        juce::WavAudioFormat fmt;
        std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (new juce::FileOutputStream (wav), sr, 1, 16, {}, 0));
        w->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples());
    }
    juce::String err;
    p.loadSamplerFile (wav, err);
    p.setParamValue ("smpLoop", 1); p.setParamValue ("smpMode", 1);
    p.importReference (wav, err);
    p.startMatching (0);
    while (p.getMatcher().running()) juce::Thread::sleep (50);

    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    ed->setSize (1200, 860);
    const char* tabs[] = { "Synth", "Sampler", "Klang-Import", "Effekte" };
    for (int i = 0; i < 4; ++i)
    {
        if (auto* b = findButton (*ed, juce::String::fromUTF8 (tabs[i]))) b->onClick();
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::FileOutputStream os (dir.getChildFile (juce::String (i + 1) + "-" + juce::String::fromUTF8 (tabs[i]) + ".png"));
        os.setPosition (0); os.truncate();
        juce::PNGImageFormat().writeImageToStream (img, os);
    }
    ed.reset();
    std::cout << "snapshots written to " << dir.getFullPathName() << "\n";
}

int main()
{
    if (auto d = juce::SystemStats::getEnvironmentVariable ("ECHOFORM_SNAPSHOTS", {}); d.isNotEmpty()) { snapshots (juce::File (d)); return 0; }
    testSynthPresets();
    testSynthModes();
    testSampler();
    testAnalysis();
    testMatcher (0, 0);
    testMatcher (0, 1);
    if (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_BENCH", {}).isNotEmpty())
        for (int q = 1; q < 3; ++q) { testMatcher (q, 0); testMatcher (q, 1); }
    testProcessorAndState();
    std::cout << (failures == 0 ? "\nALL TESTS PASSED\n" : "\nFAILURES: " + std::to_string (failures) + "\n");
    return failures == 0 ? 0 : 1;
}
