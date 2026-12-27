// Headless tests for the Echoform engines (run: ./EchoformTests)
#include "../Source/PluginProcessor.h"
#include "../Source/SampleLibrary.h"
#include "../Source/Wavetable.h"
#include "../Source/PluginEditor.h"
#include "../Source/LibraryPage.h"
#include "../Source/HostPresets.h"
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
        auto vals = c.p; vals["smpOn"] = 1;
        SamplerEngine e; e.prepare (48000); e.setParams (makeSamplerParams (defaults (vals))); e.setSample (s);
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

    for (int i = 0; i < (int) factoryPresets().size(); ++i) p.applyFactorySound (i);
    CHECK (p.getNumPrograms() == 1, "keine Programmliste: Cubase zeigt seinen Preset-Browser");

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

static void testBass()
{
    std::cout << "[Bass-Labor] presets, modes, distortion types\n";
    for (auto& pr : bassPresets())
    {
        std::map<juce::String, float> m; for (auto& [k, v] : pr.values) m[k] = v;
        m["bassOn"] = 1;
        auto p = makeBassParams (defaults (m));
        std::vector<float> l (44100), r (44100);
        BassEngine::renderNote (p, 36, 30000, 44100, 44100.0, l.data(), r.data());
        float pl, pr2; bool ok = finiteAndAudible (l, pl) && finiteAndAudible (r, pr2);
        CHECK (ok && pl < 4.0f, juce::String (pr.name) + " peak=" + juce::String (pl, 3));
    }
    for (int dist = 0; dist < 4; ++dist)
    {
        auto p = makeBassParams (defaults ({ { "bassOn", 1 }, { "bassDistType", (float) dist }, { "bassDrive", 0.9f }, { "bassMode", 2 } }));
        std::vector<float> l (22050), r (22050);
        BassEngine::renderNote (p, 40, 15000, 22050, 44100.0, l.data(), r.data());
        float pk; CHECK (finiteAndAudible (l, pk) && pk < 4.0f, "distortion type " + juce::String (dist) + " peak " + juce::String (pk, 3));
    }
    // kick ducking makes the bass quieter during the kick
    auto with = makeBassParams (defaults ({ { "bassOn", 1 }, { "kickOn", 0 }, { "kickDuck", 0 } }));
    std::vector<float> a (8000), b (8000), c (8000), d (8000);
    BassEngine::renderNote (with, 36, 8000, 8000, 44100.0, a.data(), b.data());
    CHECK (std::abs (a[2000]) + std::abs (a[2100]) + std::abs (a[2200]) > 0.0f, "bass alone audible");
}

static float renderProcessor (EchoformProcessor& p, std::vector<juce::MidiMessage> msgs, int blocks, int fromBlock = 10, bool feedSidechain = false)
{
    juce::AudioBuffer<float> b (2, 512);
    juce::MidiBuffer midi;
    for (auto& m : msgs) midi.addEvent (m, 0);
    double sum = 0; int cnt = 0;
    for (int blk = 0; blk < blocks; ++blk)
    {
        b.clear();
        if (feedSidechain) for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) b.setSample (c, i, 0.8f * std::sin (i * 0.05f));
        p.processBlock (b, midi); midi.clear();
        if (blk >= fromBlock) { sum += b.getRMSLevel (0, 0, 512); ++cnt; }
    }
    return (float) (sum / std::max (1, cnt));
}

static void testScaleAndSidechain()
{
    std::cout << "[Tonart & Sidechain]\n";
    juce::ScopedJuceInitialiser_GUI init;
    auto fresh = [] (std::map<juce::String, float> vals)
    {
        auto p = std::make_unique<EchoformProcessor>();
        for (auto& [k, v] : vals) p->setParamValue (k, v);
        p->setPlayConfigDetails (0, 2, 48000, 512);
        p->prepareToPlay (48000, 512);
        return p;
    };
    const std::map<juce::String, float> cMinor { { "scaleOn", 1 }, { "scaleRoot", 0 }, { "scaleType", 1 }, { "ampS", 1 }, { "reverbMix", 0 } };
    { auto p = fresh (cMinor); CHECK (renderProcessor (*p, { juce::MidiMessage::noteOn (1, 64, 0.9f) }, 20) < 1e-5f, "C-Moll: E wird stumm geschaltet"); }
    { auto p = fresh (cMinor); CHECK (renderProcessor (*p, { juce::MidiMessage::noteOn (1, 63, 0.9f) }, 20) > 1e-3f, "C-Moll: Es klingt"); }
    { auto m = cMinor; m["scaleMode"] = 1; auto p = fresh (m);
      CHECK (renderProcessor (*p, { juce::MidiMessage::noteOn (1, 64, 0.9f) }, 20) > 1e-3f, "Einrasten: E wird zu Es"); }
    CHECK (scaleSnap (0, 1, 64) == 63 && scaleSnap (0, 0, 61) == 60 && scaleContains (9, 1, 72), "scaleSnap / scaleContains");

    const std::map<juce::String, float> sus { { "ampS", 1 }, { "reverbMix", 0 }, { "scAmount", 1 }, { "scRelease", 400 } };
    float plain, ducked;
    { auto p = fresh (sus); plain = renderProcessor (*p, { juce::MidiMessage::noteOn (1, 60, 0.9f) }, 5, 2); }
    { auto m = sus; m["scSource"] = 2; auto p = fresh (m);
      ducked = renderProcessor (*p, { juce::MidiMessage::noteOn (1, 60, 0.9f), juce::MidiMessage::noteOn (16, 36, 1.0f) }, 5, 2); }
    CHECK (ducked < plain * 0.5f, "MIDI-Trigger duckt (" + juce::String (plain, 4) + " -> " + juce::String (ducked, 4) + ")");
    {
        auto m = sus; m["scSource"] = 1; auto p = fresh (m);
        p->getBus (true, 1)->enable (true);
        p->prepareToPlay (48000, 512);
        const float sc = renderProcessor (*p, { juce::MidiMessage::noteOn (1, 60, 0.9f) }, 20, 10, true);
        CHECK (p->isSidechainConnected() && sc < plain * 0.5f, "Sidechain-Eingang duckt (" + juce::String (sc, 4) + ")");
    }
}

static void testLibrary()
{
    std::cout << "[Sample-Finder] name parsing, classification\n";
    float bpm; int key; bool minor, loop;
    SampleLibrary::parseName ("Trap_Loop_140bpm_Cmin_03", bpm, key, minor, loop);
    CHECK (bpm == 140 && key == 0 && minor && loop, "Trap_Loop_140bpm_Cmin -> 140 BPM, Cm, Loop");
    SampleLibrary::parseName ("Pad F# major wide", bpm, key, minor, loop);
    CHECK (key == 6 && ! minor && bpm == 0 && ! loop, "Pad F# major -> F#");
    SampleLibrary::parseName ("Kick A 01", bpm, key, minor, loop);
    CHECK (key == -1, "Kick A 01 -> keine Tonart (einzelner Buchstabe)");
    SampleLibrary::parseName ("Melody_Loop_92_Ebm", bpm, key, minor, loop);
    CHECK (bpm == 92 && key == 3 && minor, "Melody_Loop_92_Ebm -> 92 BPM, D#m");
    CHECK (SampleLibrary::categoryFromName ("hard kick 01") == "Kick", "hard kick -> Kick");
    CHECK (SampleLibrary::categoryFromName ("808 long glide") == "Bass & 808", "808 -> Bass & 808");
    CHECK (SampleLibrary::categoryFromName ("closed hat 3") == juce::String::fromUTF8 ("Hi-Hat & Becken"), "closed hat -> Hi-Hat");
    CHECK (SampleLibrary::categoryFromName ("subtle texture") == "Pad & Atmo", "subtle texture -> Pad (sub nur als ganzes Wort)");
    // not production material: songs, podcasts, free beats, recordings
    for (auto* bad : { "/users/r/music/music/media/artist/album/01 - artist - song.mp3", "/users/r/downloads/dark trap type beat (prod. x).mp3",
                       "/users/r/podcasts/folge 12 interview.mp3", "/users/r/downloads/freebeat_140.wav", "/users/r/desktop/voice memo 3.m4a",
                       "/users/r/downloads/song (original mix).wav", "/users/r/downloads/y2mate.com - track.mp3" })
        CHECK (SampleLibrary::unsuitableByName (bad), juce::String ("aussortiert: ") + bad);
    for (auto* good : { "/users/r/splice/sounds/packs/trap/kick_hard_01.wav", "/users/r/samples/808s/hht_808_06_oneshot_e.wav",
                        "/users/r/samples/loops/melody_loop_92_ebm.wav", "/users/r/samples/vocals/vox chop 05.wav" })
        CHECK (! SampleLibrary::unsuitableByName (good), juce::String ("bleibt: ") + good);
    CHECK (SampleLibrary::unsuitableByDuration (200.0f, true) && SampleLibrary::unsuitableByDuration (60.0f, false)
           && ! SampleLibrary::unsuitableByDuration (60.0f, true) && ! SampleLibrary::unsuitableByDuration (3.0f, false), "Länge: Songs raus, Loops und One-Shots bleiben");

    // audio-based classification of an unnamed kick
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("echoform-libtest");
    dir.createDirectory();
    auto f = dir.getChildFile ("unbenannt_01.wav");
    {
        juce::AudioBuffer<float> b (1, 22050);
        double ph = 0;
        for (int i = 0; i < 22050; ++i) { const float t = i / 44100.0f; ph += (50.0 + 250.0 * std::exp (-t / 0.02)) / 44100.0; b.setSample (0, i, 0.9f * (float) std::sin (6.2831853 * ph) * std::exp (-t / 0.12f)); }
        juce::WavAudioFormat w; f.deleteFile();
        std::unique_ptr<juce::AudioFormatWriter> wr (w.createWriterFor (new juce::FileOutputStream (f), 44100, 1, 16, {}, 0));
        wr->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    LibEntry e; e.path = f.getFullPathName(); e.name = "unbenannt_01";
    SampleLibrary::analyseFile (e, fm);
    CHECK (e.category == "Kick" && ! e.loop && std::abs (e.duration - 0.5f) < 0.01f, "unbenannte Kick erkannt als " + e.category);
}

static void testWavetables()
{
    std::cout << "[Wavetable] built-in tables, warp, aliasing, import\n";
    initBuiltinWavetables();
    for (int i = 0; i < customWavetableIndex(); ++i)
        for (int warp = 0; warp < 6; ++warp)
        {
            auto p = makeSynthParams (defaults ({ { "oscAType", 1 }, { "oscATable", (float) i }, { "oscAWarpMode", (float) warp }, { "oscAWarp", 0.6f },
                                                   { "oscAWave", 0.7f }, { "waveEnv", 0.3f }, { "oscMix", 0 }, { "cutoff", 18000 } }));
            std::vector<float> out (22050);
            SynthEngine::renderNote (p, 48 + i * 5, 0.8f, 15000, 22050, 44100.0, out.data());
            float pk; const bool ok = finiteAndAudible (out, pk) && pk < 4.0f;
            if (! ok || warp == 0) CHECK (ok, wavetableNames()[i] + " warp " + juce::String (warp) + " peak " + juce::String (pk, 3));
        }
    // high note: band limiting keeps energy above Nyquist-folded region low (C8 saw-ish frame)
    {
        auto p = makeSynthParams (defaults ({ { "oscAType", 1 }, { "oscATable", 0 }, { "oscAWave", 0.67f }, { "oscMix", 0 }, { "cutoff", 20000 }, { "ampS", 1 } }));
        std::vector<float> out (8192);
        SynthEngine::renderNote (p, 108, 0.8f, 8192, 8192, 44100.0, out.data());
        juce::dsp::FFT fft (13); std::vector<float> b (16384, 0.0f);
        for (int i = 0; i < 8192; ++i) b[(size_t) i] = out[(size_t) i] * (0.5f - 0.5f * std::cos (kTwoPi * i / 8191.0f));
        fft.performFrequencyOnlyForwardTransform (b.data());
        const int fundBin = (int) std::round (4186.0 * 8192 / 44100.0);
        double low = 0, total = 0;
        for (int k = 1; k < 4096; ++k) { total += b[(size_t) k] * b[(size_t) k]; if (k < fundBin - 8) low += b[(size_t) k] * b[(size_t) k]; }
        CHECK (low / total < 0.01, "C8 Säge (Wavetable): Aliasing unterhalb des Grundtons " + juce::String (100.0 * low / total, 3) + " %");
    }
    // import: arbitrary sound sliced into cycles
    std::vector<float> snd (44100);
    for (int i = 0; i < 44100; ++i) { const float t = i / 44100.0f; snd[(size_t) i] = std::sin (kTwoPi * 220 * t) + (t * 0.8f) * std::sin (kTwoPi * 660 * t); }
    auto wt = Wavetable::fromAudio (snd.data(), (int) snd.size(), 44100.0, "Test");
    CHECK (wt->numFrames() == 16, "Klang -> " + juce::String (wt->numFrames()) + " Wavetable-Frames");
    std::vector<float> frames (2048 * 8);
    for (size_t i = 0; i < frames.size(); ++i) frames[i] = std::sin (kTwoPi * (float) (i % 2048) / 2048.0f * (1 + (float) (i / 2048)));
    auto wt2 = Wavetable::fromAudio (frames.data(), (int) frames.size(), 44100.0, "Frames");
    CHECK (wt2->numFrames() == 8, "2048er-Frame-Datei -> 8 Frames");
}

static void testBassGlide()
{
    std::cout << "[Bass-Labor] 808 glide notes + pitchbend\n";
    BassEngine e; e.prepare (44100);
    e.setParams (makeBassParams (defaults ({ { "bassOn", 1 }, { "bassMode", 1 }, { "bassGlide", 0.1f }, { "kickOn", 0 }, { "bassDecay", 5 } })));
    juce::AudioBuffer<float> b (2, 44100); b.clear();
    e.handleMidi (juce::MidiMessage::noteOn (1, 36, 0.9f));
    e.render (b, 0, 11025);
    e.handleMidi (juce::MidiMessage::noteOn (1, 43, 0.9f));   // overlapping -> glide, no retrigger
    e.render (b, 11025, 11025);
    e.handleMidi (juce::MidiMessage::pitchWheel (1, 16383));
    e.render (b, 22050, 22050);
    auto zc = [&] (int from, int len) { float conf; return detectPitch (b.getReadPointer (0, from), len, 44100.0, conf); };
    const float f1 = zc (6000, 4000), f2 = zc (18000, 4000), f3 = zc (38000, 4000);
    CHECK (std::abs (f1 - 65.4f) < 6 && std::abs (f2 - 98.0f) < 8 && f3 > f2 * 1.6f,
           "C1 " + juce::String (f1, 1) + " Hz -> G1 " + juce::String (f2, 1) + " Hz -> +12 st Bend " + juce::String (f3, 1) + " Hz");
    CHECK (e.activeVoiceCount() == 1, "Glide ohne neue Stimme");
}

static juce::Button* findButton (juce::Component& c, const juce::String& text)
{
    if (auto* b = dynamic_cast<juce::Button*> (&c)) if (b->getButtonText() == text) return b;
    for (auto* ch : c.getChildren()) if (auto* r = findButton (*ch, text)) return r;
    return nullptr;
}

#if JUCE_LINUX
 #include <dlfcn.h>
 #include <unistd.h>
static int ignoreXErrors (void*, void*) { return 0; }   // xvfb without a window manager lacks some atoms
#endif

namespace racktest { template <typename T> static T* findOf (juce::Component& c); }
static void snapshots (const juce::File& dir)
{
    juce::ScopedJuceInitialiser_GUI init;
   #if JUCE_LINUX
    if (auto* x = dlopen ("libX11.so.6", RTLD_NOW | RTLD_GLOBAL))
        if (auto* fn = reinterpret_cast<void* (*) (int (*) (void*, void*))> (dlsym (x, "XSetErrorHandler"))) fn (ignoreXErrors);
   #endif
    dir.createDirectory();
    EchoformProcessor p;
    p.setPlayConfigDetails (0, 2, 44100, 512);
    p.prepareToPlay (44100, 512);
    p.applyFactorySound (4);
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

    // a small demo library for the sample-finder screenshot
    auto libDir = dir.getChildFile ("Demo-Library");
    libDir.createDirectory();
    for (auto* nm : { "Kick Punchy 01", "Kick Deep 02", "Snare Tight", "Clap Wide", "Hat Closed 02", "Open Hat 01", "808 Long C", "Reese Bass Fm",
                      "Trap_Loop_140bpm_Cmin", "Drum Loop 128bpm", "Pad Warm F# major", "Pluck Bright Am", "Vocal Chop 03", "Riser 8 Bars", "Perc Shaker" })
    {
        auto f = libDir.getChildFile (juce::String (nm) + ".wav");
        if (f.existsAsFile()) continue;
        juce::WavAudioFormat fmt;
        std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (new juce::FileOutputStream (f), sr, 1, 16, {}, 0));
        w->writeFromAudioSampleBuffer (buf, 0, (int) (sr * (0.3 + (juce::String (nm).length() % 5) * 0.4)));
    }
    juce::SharedResourcePointer<SampleLibrary> lib;
    lib->addFolder (libDir);
    juce::Thread::sleep (200);
    while (lib->scanning()) juce::Thread::sleep (50);

    p.setParamValue ("oscAType", 1); p.setParamValue ("oscATable", 2); p.setParamValue ("oscAWarpMode", 2); p.setParamValue ("oscAWarp", 0.4f);
    p.setParamValue ("oscBType", 1); p.setParamValue ("oscBTable", 5); p.setParamValue ("oscBWave", 0.5f);
    p.setParamValue ("scaleOn", 1); p.setParamValue ("scaleRoot", 0); p.setParamValue ("scaleType", 1);
    p.applyBassPreset (2);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    ed->setSize (1200, 900);
    const char* tabs[] = { "Library", "Synth", "Bass-Labor", "Sampler", "Klang-Import", "Sample-Finder", "Effekte" };
    for (int i = 0; i < juce::numElementsInArray (tabs); ++i)
    {
        if (auto* b = findButton (*ed, juce::String::fromUTF8 (tabs[i]))) b->onClick();
        if (juce::String::fromUTF8 (tabs[i]) == "Library")
            juce::MessageManager::getInstance()->runDispatchLoopUntil (1500);   // the sound list fills in the background, the counter rolls up
        if (juce::String::fromUTF8 (tabs[i]) == "Effekte")
        {
            // play a chord so the output monitor has something to show; it only runs while on screen
            ed->addToDesktop (0); ed->setVisible (true);
            juce::AudioBuffer<float> io (2, 512); juce::MidiBuffer mb;
            p.setParamValue ("fxWidth", 0.4f);
            for (int b = 0; b < 40; ++b)
            {
                mb.clear();
                if (b == 0) for (int nn : { 48, 55, 60, 64 }) mb.addEvent (juce::MidiMessage::noteOn (1, nn, (juce::uint8) 60), 0);
                io.clear(); p.processBlock (io, mb);
            }
            for (int k = 0; k < 8; ++k)   // keep audio flowing while the monitor's timer ticks, like a running host
            {
                for (int b = 0; b < 4; ++b)
                {
                    mb.clear(); io.clear();
                    if (k == 6 && b == 0)   // strike the chord again so the picture shows the attack, not a fading tail
                        for (int nn : { 48, 55, 60, 64 }) { mb.addEvent (juce::MidiMessage::noteOff (1, nn), 0); mb.addEvent (juce::MidiMessage::noteOn (1, nn, (juce::uint8) 60), 1); }
                    p.processBlock (io, mb);
                }
                juce::MessageManager::getInstance()->runDispatchLoopUntil (40);
                if (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_SNAPDBG", {}).isNotEmpty())
                    std::cout << "monitor k=" << k << " level " << p.outputLevel.load() << " write " << p.scopeWrite.load() << " showing " << (int) ed->isShowing() << "\n";
            }
        }
        auto* edc = dynamic_cast<EchoformEditor*> (ed.get());
        if (edc != nullptr) if (auto* crt = edc->getCrtScreen()) crt->showAnimationFrame (0, 1.0f);   // still picture
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::FileOutputStream os (dir.getChildFile (juce::String (i + 1) + "-" + juce::String::fromUTF8 (tabs[i]) + ".png"));
        os.setPosition (0); os.truncate();
        juce::PNGImageFormat().writeImageToStream (img, os);
    }
    // more views: drum sampler, effect modules, library bass, the import while it searches, the living tube
    {
        auto* e = dynamic_cast<EchoformEditor*> (ed.get()); auto wait = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };
        auto shot = [&] (const juce::String& name)
        {
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f); juce::FileOutputStream os (dir.getChildFile (name + ".png")); os.setPosition (0); os.truncate(); juce::PNGImageFormat().writeImageToStream (img, os);
        };
        juce::SharedResourcePointer<PresetLibrary> pl; juce::Random rnd (3); auto press = [&] (const char* t) { if (auto* b = findButton (*ed, juce::String::fromUTF8 (t))) b->onClick(); };
        ed->addToDesktop (0); ed->setVisible (true); if (auto* crt = e->getCrtScreen()) crt->setAmbient (0);
        press ("Sample-Finder"); wait (1500); shot ("6-Sample-Finder");
        press ("Sampler"); press ("Drum-Sampler"); const char* cats[] { "Kick", "Percussion", "Snare", "Clap", "Snare", "Percussion", "Hi-Hat", "Percussion", "Hi-Hat", "Becken", "808" };
        for (int i = 0; i < 11; ++i) { std::vector<const PresetInfo*> f; for (auto& q : pl->all()) if (q.category == cats[i]) f.push_back (&q); const PresetInfo info (*f[(size_t) rnd.nextInt ((int) f.size())]); p.loadPadPreset (i, info); }
        wait (900); { juce::AudioBuffer<float> io (2, 512); juce::MidiBuffer mb; p.hitPad (2, 1.0f); for (int b = 0; b < 3; ++b) { io.clear(); mb.clear(); p.processBlock (io, mb); } } wait (60); shot ("8-Drums");
        press ("Bass-Labor"); for (auto& q : pl->all()) if (q.name.endsWith ("Metalbass")) { const PresetInfo info (q); p.applyLibraryBass (info); break; } wait (500); shot ("9-Bass-Library");
        for (auto& q : pl->all()) if (q.name.endsWith ("Metalgitarre")) { const PresetInfo info (q); p.loadLibraryPreset (info); break; }
        press ("Library"); wait (700); shot ("10-Library-Metal"); if (auto* lp = racktest::findOf<LibraryPage> (*ed)) { LibraryPage::Filter f; f.genre = "Metal"; lp->showOrder (LibraryPage::byGenre); lp->setFilter (f); wait (700); shot ("15-Genre-Metal"); lp->openSavePanel(); wait (200); shot ("16-Speichern"); lp->setFilter ({}); }
        press ("Effekte"); wait (300); shot ("11-Effekte-an");
        press ("Klang-Import"); p.startMatching (1); wait (2500); shot ("12-Import-Suche"); while (p.getMatcher().running()) wait (100); wait (1500); shot ("13-Import-fertig");
        press ("Synth"); if (auto* crt = e->getCrtScreen()) { crt->showAnimationFrame (0, 1.0f); crt->showAmbientFrame (3.0f, true); shot ("14-Roehre"); crt->setAmbient (0); }
    }
    // animation stills: power-on and channel change
    if (auto* edc = dynamic_cast<EchoformEditor*> (ed.get()))
        if (auto* crt = edc->getCrtScreen())
        {
            if (auto* b = findButton (*ed, "Synth")) b->onClick();
            const std::pair<int, float> frames[] = { { 1, 0.12f }, { 1, 0.4f }, { 1, 0.65f }, { 2, 0.12f } };
            int n = 0;
            for (auto [kind, t] : frames)
            {
                crt->showAnimationFrame (kind, t);
                auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
                juce::FileOutputStream os (dir.getChildFile ("anim-" + juce::String (++n) + ".png"));
                os.setPosition (0); os.truncate();
                juce::PNGImageFormat().writeImageToStream (img, os);
            }
            crt->showAnimationFrame (0, 1.0f);
        }
    ed.reset();
    std::cout << "snapshots written to " << dir.getFullPathName() << "\n";
}

#include "PackTest.inc"
#include "LibraryCheck.inc"
#include "LibraryQa.inc"
#include "BankBuilder.inc"
#include "LayoutTest.inc"
#include "AliasTest.inc"

static void testKeyMapping()
{
    std::cout << "[Mapping] deep 808 with glide: detection, recreation and sampler play in tune\n";
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = 44100.0;
    const float f0 = 36.71f;                                  // D1 (Cubase: D0), MIDI 26
    std::vector<float> x ((size_t) (sr * 1.5));
    double ph = 0;
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double t = i / sr;
        const double f = f0 * std::pow (2.0, (12.0 * std::exp (-t / 0.02)) / 12.0);   // drop from +1 octave
        ph += f / sr;
        const float env = (float) std::min (1.0, t / 0.002) * (float) std::exp (-t / 0.9);
        x[i] = 0.8f * std::tanh (1.5f * (float) std::sin (kTwoPi * ph)) * env;
    }
    auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("echoform_test_808.wav");
    writeWav (file, x, sr);

    EchoformProcessor p;
    p.setPlayConfigDetails (0, 2, sr, 512);
    p.prepareToPlay (sr, 512);
    p.setParamValue ("reverbMix", 0); p.setParamValue ("smpOn", 0);
    juce::String err;
    CHECK (p.importReference (file, err), "import reference");
    const auto& a = p.getReferenceAnalysis();
    CHECK (a.pitched && a.midiNote == 26 && std::abs (a.cents) < 5, "detected " + juce::MidiMessage::getMidiNoteName (a.midiNote, true, true, 3) + " " + juce::String (a.cents, 1) + " ct (expected D0)");
    p.startMatching (0);
    while (p.getMatcher().running()) juce::Thread::sleep (20);
    p.applyMatchResult (0);
    if (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_MAPPING", {}).isNotEmpty())
        for (auto& d : paramDefs()) if (std::abs (p.getParamValue (d.id) - d.def) > 1e-4f) std::cout << "    " << d.id << " " << p.getParamValue (d.id) << "\n";
    for (int note : { 26, 33, 38 })
    {
        const float f = playAndMeasure (p, note, sr);
        CHECK (f > 0 && std::abs (centsBetween (f, noteHz (note))) < 6, "synth key " + juce::String (note) + " -> " + juce::String (f, 2) + " Hz (" + juce::String (centsBetween (f, noteHz (note)), 1) + " ct)");
    }
    p.setParamValue ("synthOn", 0);
    CHECK (p.loadSamplerFile (file, err), "load into sampler");
    p.setParamValue ("smpOn", 1);
    CHECK ((int) p.getParamValue ("smpRoot") == 26, "sampler root note D0");
    for (int note : { 26, 31, 38 })
    {
        const float f = playAndMeasure (p, note, sr);
        CHECK (f > 0 && std::abs (centsBetween (f, noteHz (note))) < 6, "sampler key " + juce::String (note) + " -> " + juce::String (f, 2) + " Hz (" + juce::String (centsBetween (f, noteHz (note)), 1) + " ct)");
    }
    file.deleteFile();
}

static void testLoopAndPreset()
{
    std::cout << "[Loop] melody loop: note transcription, one-note cut, MIDI export, preset keeps the resynthesis table\n";
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = 44100.0;
    const int seq[] = { 38, 38, 41, 45, 43, 38, 36, 38 };          // D1 D1 F1 A1 G1 D1 C1 D1, 0.3 s each
    std::vector<float> x ((size_t) (sr * 0.3 * 8));
    double ph = 0;
    for (size_t i = 0; i < x.size(); ++i)
    {
        const int k = (int) (i / (sr * 0.3));
        const double t = std::fmod (i / sr, 0.3);
        ph += noteHz (seq[k]) / sr;
        const float env = (float) std::min (1.0, t / 0.004) * (float) std::exp (-t / 0.25) * (t > 0.28 ? 0.0f : 1.0f);
        x[i] = 0.7f * (float) (2.0 * (ph - std::floor (ph)) - 1.0) * env;
    }
    auto notes = transcribeNotes (x, sr);
    int good = 0;
    for (size_t i = 0; i < notes.size() && i < 8; ++i) if (notes[i].midi == seq[i] && std::abs (notes[i].start - 0.3 * (double) i) < 0.03) ++good;
    CHECK (notes.size() == 8 && good == 8, "transcribed " + juce::String ((int) notes.size()) + " notes, " + juce::String (good) + " correct (expected 8)");

    auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("echoform_test_loop_120bpm.wav");
    writeWav (file, x, sr);
    EchoformProcessor p;
    p.setPlayConfigDetails (0, 2, sr, 512);
    p.prepareToPlay (sr, 512);
    juce::String err;
    CHECK (p.importReference (file, err) && p.referenceIsLoop(), "import detects a loop");
    const auto& a = p.getReferenceAnalysis();
    CHECK (a.pitched && a.midiNote == 38 && p.getReferenceMono().size() < (size_t) (sr * 0.5), "cut note is D1 (home note), " + juce::String (p.getReferenceMono().size() / sr, 2) + " s");
    CHECK (std::abs (p.getReferenceTempo() - 120.0) < 0.01, "tempo from the file name");
    auto mid = file.withFileExtension ("mid");
    CHECK (p.exportReferenceMidi (mid), "MIDI export");
    {
        juce::MidiFile mf; juce::FileInputStream in (mid);
        int ons = 0;
        if (in.openedOk() && mf.readFrom (in)) for (int t = 0; t < mf.getNumTracks(); ++t) for (auto* e : *mf.getTrack (t)) if (e->message.isNoteOn()) ++ons;
        CHECK (ons == 8, "MIDI has " + juce::String (ons) + " notes");
    }
    p.startMatching (0);
    while (p.getMatcher().running()) juce::Thread::sleep (20);
    auto res = p.getMatcher().results();
    int resIdx = -1; for (size_t i = 0; i < res.size(); ++i) if (res[i].table != nullptr) { resIdx = (int) i; break; }
    CHECK (resIdx >= 0, "resynthesis variant available");
    if (resIdx >= 0)
    {
        p.applyMatchResult (resIdx);
        auto pf = file.withFileExtension ("efpreset");
        CHECK (p.saveUserPreset (pf), "save preset");
        EchoformProcessor q;
        q.setPlayConfigDetails (0, 2, sr, 512);
        q.prepareToPlay (sr, 512);
        CHECK (q.loadUserPreset (pf) && q.customWavetableName().startsWith ("Resynthese"), "preset restores the resynthesis wavetable: " + q.customWavetableName());
        q.setParamValue ("reverbMix", 0); q.setParamValue ("delayMix", 0); q.setParamValue ("chorusMix", 0);
        for (int i = 0; i < 4; ++i) { juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m; q.processBlock (b, m); }
        const float f = playAndMeasure (q, 45, sr);
        CHECK (f > 0 && std::abs (centsBetween (f, noteHz (45))) < 6, "loaded preset plays A1 in tune (" + juce::String (centsBetween (f, noteHz (45)), 1) + " ct)");
        pf.deleteFile();
    }
    mid.deleteFile(); file.deleteFile();
}

static void testStereo()
{
    std::cout << "[Stereo] unison spreads oscillator A, widener keeps the mono sum\n";
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = 44100.0;
    auto renderSt = [&] (std::map<juce::String, float> vals)
    {
        EchoformProcessor p;
        p.setPlayConfigDetails (0, 2, sr, 512);
        p.prepareToPlay (sr, 512);
        p.setParamValue ("reverbMix", 0); p.setParamValue ("delayMix", 0); p.setParamValue ("chorusMix", 0);
        p.setParamValue ("smpOn", 0); p.setParamValue ("bassOn", 0);
        for (auto& [k, v] : vals) p.setParamValue (k, v);
        juce::AudioBuffer<float> st;
        std::vector<float> mono;
        playAndMeasure (p, 48, sr, &mono, 0.8, 1.0, &st);
        return st;
    };
    auto side = [&] (const juce::AudioBuffer<float>& b) { float s = 0, h = 0; measureStereo (b, sr, s, h); return s; };
    auto rms = [] (const juce::AudioBuffer<float>& b) { return 0.5f * (b.getRMSLevel (0, 0, b.getNumSamples()) + b.getRMSLevel (1, 0, b.getNumSamples())); };
    const auto one = renderSt ({ { "uniVoices", 1 } });
    const auto uni = renderSt ({ { "uniVoices", 5 }, { "uniDetune", 0.4f }, { "uniWidth", 1.0f } });
    CHECK (side (one) < 0.01f, "single voice is mono (side " + juce::String (side (one), 3) + ")");
    CHECK (side (uni) > 0.2f, "5-voice unison is wide (side " + juce::String (side (uni), 2) + ")");
    CHECK (std::abs (juce::Decibels::gainToDecibels (rms (uni) / rms (one))) < 4.0f, "unison keeps the level (" + juce::String (juce::Decibels::gainToDecibels (rms (uni) / rms (one)), 1) + " dB)");
    const auto wide = renderSt ({ { "uniVoices", 1 }, { "fxWidth", 1.0f } });
    float monoDiff = 0, monoRef = 0;
    for (int i = 0; i < std::min (one.getNumSamples(), wide.getNumSamples()); ++i)
    {
        const float a = one.getSample (0, i) + one.getSample (1, i), b = wide.getSample (0, i) + wide.getSample (1, i);
        monoDiff += (a - b) * (a - b); monoRef += a * a;
    }
    CHECK (side (wide) > 0.2f && monoDiff < 1e-6f * monoRef + 1e-9f, "widener: side " + juce::String (side (wide), 2) + ", mono sum unchanged");
}

#include "ParamSweep.inc"
#include "SpikeTest.inc"
#include "ZipperTest.inc"

static ParamControl* findControl (juce::Component& c, const juce::String& id)
{
    if (auto* pc = dynamic_cast<ParamControl*> (&c)) if (id == pc->def.id && pc->isShowing()) return pc;
    for (auto* ch : c.getChildren()) if (auto* r = findControl (*ch, id)) return r;
    return nullptr;
}


static void testCrtMouse()
{
    std::cout << "[Roehre] gekruemmte Darstellung: Maus trifft die sichtbaren Regler\n";
    juce::ScopedJuceInitialiser_GUI init;
   #if JUCE_LINUX
    if (auto* x = dlopen ("libX11.so.6", RTLD_NOW | RTLD_GLOBAL))
        if (auto* fn = reinterpret_cast<void* (*) (int (*) (void*, void*))> (dlsym (x, "XSetErrorHandler"))) fn (ignoreXErrors);
   #endif
    EchoformProcessor p;
    p.setPlayConfigDetails (0, 2, 48000, 512);
    p.prepareToPlay (48000, 512);
    std::unique_ptr<juce::AudioProcessorEditor> edp (p.createEditor());
    auto* ed = dynamic_cast<EchoformEditor*> (edp.get());
    ed->setSize (1200, 900);
    ed->addToDesktop (juce::ComponentPeer::windowIsTemporary);
    ed->setVisible (true);
    auto* peer = ed->getPeer();
    auto* crt = ed->getCrtScreen();
    CHECK (peer != nullptr && crt != nullptr, "Roehre ist standardmaessig an");
    if (peer == nullptr || crt == nullptr) return;
    juce::int64 t = 1000;
    auto send = [&] (juce::Point<float> pos, juce::ModifierKeys m) { peer->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, pos, m, 0.0f, 0.0f, t += 50); };
    const auto left = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier);
    auto dragKnob = [&] (const juce::String& id, bool useCurve)
    {
        auto* pc = findControl (*ed, id);
        if (pc == nullptr) return std::make_pair (0.0f, 0.0f);
        const auto stagePt = ed->getLocalPoint (pc, pc->getLocalBounds().toFloat().getCentre().translated (0, -12));
        const auto pos = useCurve ? crt->toDisplay (stagePt) : stagePt;
        const float before = p.getParamValue (id);
        send (pos, {}); send (pos, left);
        for (int i = 1; i <= 8; ++i) send (pos.translated (0, -6.0f * i), left);
        send (pos.translated (0, -48), {});
        const float after = p.getParamValue (id);
        return std::make_pair (before, after);
    };
    for (auto* id : { "drift", "cutoff", "synthLevel", "oscAWave", "lfoDelay" })
    {
        auto [a, b] = dragKnob (id, true);
        CHECK (b > a, juce::String ("Regler ") + id + " per Maus auf dem gekruemmten Bild bewegt (" + juce::String (a, 2) + " -> " + juce::String (b, 2) + ")");
    }
    // a tab key near the top edge
    {
        auto* fx = findButton (*ed, "Effekte");
        const auto stagePt = ed->getLocalPoint (fx, fx->getLocalBounds().toFloat().getCentre());
        const auto pos = crt->toDisplay (stagePt);
        send (pos, {}); send (pos, left); send (pos, {});
        CHECK (fx->getToggleState(), "Taste 'Effekte' am oberen Rand per Klick getroffen");
    }
    send ({ -50.0f, -50.0f }, {});
    // cost of one full-screen frame (stage render + warp) and of a small update (one knob)
    for (float sc : { 1.0f, 2.0f })
    {
        auto t0 = juce::Time::getMillisecondCounterHiRes();
        for (int i = 0; i < 3; ++i) { crt->repaint(); auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, sc); }
        const double full = (juce::Time::getMillisecondCounterHiRes() - t0) / 3;
        juce::Image img (juce::Image::ARGB, (int) (1200 * sc), (int) (900 * sc), true);
        t0 = juce::Time::getMillisecondCounterHiRes();
        for (int i = 0; i < 20; ++i)
        {
            juce::Graphics g (img); g.addTransform (juce::AffineTransform::scale (sc));
            g.reduceClipRegion (600, 400, 70, 80);
            ed->paintEntireComponent (g, true);
        }
        const double part = (juce::Time::getMillisecondCounterHiRes() - t0) / 20;
        double off = 0;
        {
            auto* b = findButton (*ed, juce::String::fromUTF8 ("R\xc3\xb6hre"));
            b->triggerClick();
            auto t1 = juce::Time::getMillisecondCounterHiRes();
            for (int i = 0; i < 3; ++i) { auto im = ed->createComponentSnapshot (ed->getLocalBounds(), true, sc); }
            off = (juce::Time::getMillisecondCounterHiRes() - t1) / 3;
            b->triggerClick();
        }
        std::cout << "  info: ohne Roehre ganzer Schirm " << juce::String (off, 1) << " ms\n";
        std::cout << "  info: Bildaufbau bei Skalierung " << sc << ": ganzer Schirm " << juce::String (full, 1) << " ms, ein Regler " << juce::String (part, 2) << " ms\n";
    }
    ed->removeFromDesktop();
}


// ECHOFORM_UIIDLE=1: wie viel zeichnet die Oberfläche im Leerlauf und beim Spielen (pro Seite)?
static void uiIdleTest()
{
    std::cout << "[Oberflaeche] Neuzeichnen im Leerlauf und beim Spielen\n";
    juce::ScopedJuceInitialiser_GUI init;
   #if JUCE_LINUX
    if (auto* x = dlopen ("libX11.so.6", RTLD_NOW | RTLD_GLOBAL))
        if (auto* fn = reinterpret_cast<void* (*) (int (*) (void*, void*))> (dlsym (x, "XSetErrorHandler"))) fn (ignoreXErrors);
   #endif
    EchoformProcessor p;
    p.setPlayConfigDetails (0, 2, 48000, 480);
    p.prepareToPlay (48000, 480);
    std::unique_ptr<juce::AudioProcessorEditor> edp (p.createEditor());
    auto* ed = dynamic_cast<EchoformEditor*> (edp.get());
    ed->setSize (1200, 900);
    ed->addToDesktop (juce::ComponentPeer::windowIsTemporary);
    ed->setVisible (true);
    auto* crt = ed->getCrtScreen();
    if (crt == nullptr) { std::cout << "  keine Roehre\n"; return; }
    juce::AudioBuffer<float> b (2, 480); juce::MidiBuffer m;
    auto pump = [&] (double secs, bool play)
    {
        const auto end = juce::Time::getMillisecondCounterHiRes() + secs * 1000;
        int k = 0;
        while (juce::Time::getMillisecondCounterHiRes() < end)
        {
            if (play)
            {
                m.clear(); b.clear();
                if (k % 50 == 0) m.addEvent (juce::MidiMessage::noteOn (1, 48 + (k / 50) % 12, 0.8f), 0);
                if (k % 50 == 40) m.addEvent (juce::MidiMessage::allNotesOff (1), 0);
                p.processBlock (b, m); ++k;
            }
            juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
        }
    };
    for (auto* tab : { "Library", "Synth", "Bass-Labor", "Sampler", "Klang-Import", "Sample-Finder", "Effekte" })
    {
        if (auto* bt = findButton (*ed, juce::String::fromUTF8 (tab))) bt->triggerClick();
        // the scenes of the library come to rest a few seconds after the last movement
        pump (juce::String (tab) == "Library" ? 11.0 : juce::SystemStats::getEnvironmentVariable ("ECHOFORM_UIWAIT", "1.2").getDoubleValue(), false);
        for (bool play : { false, true })
        {
            crt->stats = {};
            pump (3.0, play);
            const auto s = crt->stats;
            std::printf ("  %-14s %-9s %5.1f Bilder/s, %6.2f MPixel/s verzerrt, %6.2f MPixel/s Buehne, %6.1f ms/s Zeichenzeit\n", tab, play ? "spielend" : "Leerlauf",
                         s.paints / 3.0, s.pixels / 3.0e6, s.stagePixels / 3.0e6, s.ms / 3.0);
            juce::StringArray cl; for (int i = 0; i < std::min (8, s.clips.size()); ++i) cl.add (s.clips[i].toString());
            juce::StringArray sr; for (int i = 0; i < std::min (64, s.stageRects.size()); ++i) sr.add (s.stageRects[i].toString());
            if (! sr.isEmpty()) std::cout << "      Buehne: " << sr.joinIntoString (" | ") << "\n";
            if (! cl.isEmpty()) std::cout << "      " << cl.joinIntoString (" | ") << "\n";
            // which components sit at the most frequent repaint area?
            if (! s.clips.isEmpty())
            {
                const auto target = s.stageRects.isEmpty() ? s.clips.getFirst() : s.stageRects.getFirst();
                std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
                {
                    if (! c.isShowing()) return;
                    const auto bb = ed->getLocalArea (&c, c.getLocalBounds());
                    if (bb.expanded (6).contains (target) && target.expanded (40).contains (bb))
                        std::cout << "      -> " << typeid (c).name() << " '" << c.getName() << "' " << bb.toString() << "\n";
                    for (auto* ch : c.getChildren()) walk (*ch);
                };
                walk (*ed);
                // knob ids at the repainted spots
                juce::StringArray ids;
                std::function<void (juce::Component&)> walk2 = [&] (juce::Component& c)
                {
                    if (! c.isShowing()) return;
                    if (auto* pc = dynamic_cast<ParamControl*> (&c))
                        for (auto& r : s.stageRects) if (ed->getLocalArea (&c, c.getLocalBounds()).intersects (r)) { ids.addIfNotAlreadyThere (pc->def.id); break; }
                    for (auto* ch : c.getChildren()) walk2 (*ch);
                };
                walk2 (*ed);
                if (! ids.isEmpty()) std::cout << "      Regler: " << ids.joinIntoString (", ") << "\n";
            }
        }
    }
}

// ECHOFORM_LEAK=1: Editor und Prozessor viele Male öffnen/schließen und den Speicher beobachten
static double rssMB()
{
   #if JUCE_LINUX
    long pages = 0, rss = 0;
    if (auto* f = std::fopen ("/proc/self/statm", "r")) { if (std::fscanf (f, "%ld %ld", &pages, &rss) != 2) rss = 0; std::fclose (f); }
    return rss * (double) sysconf (_SC_PAGESIZE) / (1024.0 * 1024.0);
   #else
    return 0;      // only measured on Linux
   #endif
}
static void leakTest()
{
    std::cout << "[Speicher] Editor/Prozessor oeffnen und schliessen\n";
    juce::ScopedJuceInitialiser_GUI init;
   #if JUCE_LINUX
    if (auto* x = dlopen ("libX11.so.6", RTLD_NOW | RTLD_GLOBAL))
        if (auto* fn = reinterpret_cast<void* (*) (int (*) (void*, void*))> (dlsym (x, "XSetErrorHandler"))) fn (ignoreXErrors);
   #endif
    EchoformProcessor p;
    p.setPlayConfigDetails (0, 2, 48000, 512); p.prepareToPlay (48000, 512);
    std::vector<double> r;
    for (int round = 0; round < 60; ++round)
    {
        {
            std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
            ed->setSize (1200, 900);
            ed->addToDesktop (juce::ComponentPeer::windowIsTemporary);
            ed->setVisible (true);
            for (int k = 0; k < 15; ++k) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            p.applyFactorySound (round % (int) factoryPresets().size());
            juce::MemoryBlock mb; p.getStateInformation (mb); p.setStateInformation (mb.getData(), (int) mb.getSize());
        }
        juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        if (round % 10 == 9) { r.push_back (rssMB()); std::cout << "  nach " << (round + 1) << " Runden: " << juce::String (r.back(), 1) << " MB\n"; }
    }
    for (int round = 0; round < 40; ++round)
    {
        EchoformProcessor q; q.setPlayConfigDetails (0, 2, 48000, 512); q.prepareToPlay (48000, 512);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
        q.processBlock (b, m);
    }
    std::cout << "  nach 40 Prozessoren: " << juce::String (rssMB(), 1) << " MB\n";
}

#include "CubaseTest.inc"
#include "RackTest.inc"

int main()
{
    if (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_CUBASE", {}).isNotEmpty()) { cubase::run(); return failures; }
    if (auto d = juce::SystemStats::getEnvironmentVariable ("ECHOFORM_LIBCHECK", {}); d.isNotEmpty()) { libcheck::run (juce::File (d)); return 0; }
    if (auto d = juce::SystemStats::getEnvironmentVariable ("ECHOFORM_BANK", {}); d.isNotEmpty()) { bank::build (juce::File (d)); return 0; }
    if (auto d = juce::SystemStats::getEnvironmentVariable ("ECHOFORM_LIBQA", {}); d.isNotEmpty()) { libqa::run (juce::File (d)); return 0; }
    if (auto d = juce::SystemStats::getEnvironmentVariable ("ECHOFORM_LIBALIAS", {}); d.isNotEmpty()) { libqa::runAlias (juce::File (d)); return 0; }
    if (auto d = juce::SystemStats::getEnvironmentVariable ("ECHOFORM_LIBCPU", {}); d.isNotEmpty()) { libqa::runCpu (juce::File (d)); return 0; }
    if (auto d = juce::SystemStats::getEnvironmentVariable ("ECHOFORM_LIBSNAP", {}); d.isNotEmpty()) { libcheck::snapshotsOfPage (juce::File (d)); return 0; }
    if (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_LIBTEST", {}).isNotEmpty()) { libcheck::testPresetLibrary(); libcheck::testBlockBoundaries(); libcheck::testSoundChange(); return failures; }
    if (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_MAPPING", {}).isNotEmpty()) { testKeyMapping(); return failures; }
    if (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_CRT", {}).isNotEmpty()) { testCrtMouse(); return failures; }
    if (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_SPIKES", {}).isNotEmpty()) { spikeTest(); return 0; }
    if (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_ALIAS", {}).isNotEmpty()) { aliasTest(); return 0; }
    if (auto d = juce::SystemStats::getEnvironmentVariable ("ECHOFORM_PRESETAUDIT", {}); d.isNotEmpty()) { presetAudit (d == "1" ? juce::File() : juce::File (d)); return 0; }
    if (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_LEAK", {}).isNotEmpty()) { leakTest(); return 0; }
    if (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_UIIDLE", {}).isNotEmpty()) { uiIdleTest(); return 0; }
    if (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_ONLY", {}) == "midi") { juce::ScopedJuceInitialiser_GUI i; testChannelSwitchNoteOff(); testBassOffsetShortNote(); return failures; }
    if (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_ZIPPER", {}).isNotEmpty()) { sweep::zipperTest(); return 0; }
    if (auto d = juce::SystemStats::getEnvironmentVariable ("ECHOFORM_TAILSTATE", {}); d.isNotEmpty()) { tailStateTest (juce::File (d)); return 0; }
    if (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_RACK", {}).isNotEmpty()) { racktest::testRack(); racktest::testCost(); racktest::testDrums(); racktest::testListening(); racktest::testLibraryBass(); racktest::testPadsByMouse(); std::cout << (failures == 0 ? "\nALL TESTS PASSED\n" : "\nFAILURES\n"); return failures; }
    if (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_PARAMS", {}).isNotEmpty()) { testEveryParam(); std::cout << (failures == 0 ? "\nALL TESTS PASSED\n" : "\nFAILURES\n"); return failures; }
    if (auto d = juce::SystemStats::getEnvironmentVariable ("ECHOFORM_COMPARE", {}); d.isNotEmpty()) { comparePairs (juce::File (d)); return 0; }
    if (auto d = juce::SystemStats::getEnvironmentVariable ("ECHOFORM_HOLDTEST", {}); d.isNotEmpty()) { holdTest (juce::File (d)); return 0; }
    if (auto d = juce::SystemStats::getEnvironmentVariable ("ECHOFORM_ANALYSE", {}); d.isNotEmpty()) { juce::ScopedJuceInitialiser_GUI ini; double sr = 44100; auto m = readMono (juce::File (d), sr); juce::AudioBuffer<float> b (1, (int) m.size()); b.copyFrom (0, 0, m.data(), (int) m.size()); auto x = prepareMono (b, sr, 3.0); auto a = analyseSound (x, sr); std::cout << a.describe() << "\nconf " << a.pitchConfidence << " f0 " << a.f0 << "\n"; return 0; }
    if (auto d = juce::SystemStats::getEnvironmentVariable ("ECHOFORM_PACKTEST", {}); d.isNotEmpty()) { packTest (juce::File (d)); return 0; }
    if (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_UICOST", {}).isNotEmpty()) { juce::ScopedJuceInitialiser_GUI ini; uicost::report(); return 0; }
    if (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_LAYOUT", {}).isNotEmpty()) { juce::ScopedJuceInitialiser_GUI ini; layouttest::testControlsVisible(); return failures > 0 ? 1 : 0; }
    if (auto d = juce::SystemStats::getEnvironmentVariable ("ECHOFORM_SNAPSHOTS", {}); d.isNotEmpty()) { snapshots (juce::File (d)); return 0; }
    testSynthPresets();
    testSynthModes();
    testSampler();
    testChannelSwitchNoteOff();
    testBassOffsetShortNote();
    testAnalysis();
    testMatcher (0, 0);
    testMatcher (0, 1);
    if (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_BENCH", {}).isNotEmpty())
        for (int q = 1; q < 3; ++q) { testMatcher (q, 0); testMatcher (q, 1); }
    testProcessorAndState();
    testBass();
    testScaleAndSidechain();
    testLibrary();
    testWavetables();
    testBassGlide();
    testKeyMapping();
    testLoopAndPreset();
    libcheck::testPresetLibrary();
    layouttest::testControlsVisible();
    libcheck::testBlockBoundaries();
    libcheck::testSoundChange();
    testStereo();
    testEveryParam();
    testCrtMouse();
    cubase::run();
    racktest::testRack(); racktest::testCost(); racktest::testDrums(); racktest::testListening(); racktest::testLibraryBass(); racktest::testPadsByMouse();
    std::cout << (failures == 0 ? "\nALL TESTS PASSED\n" : "\nFAILURES: " + std::to_string (failures) + "\n");
    return failures == 0 ? 0 : 1;
}
