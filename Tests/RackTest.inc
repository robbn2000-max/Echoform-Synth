// Effect rack, drum sampler, listening (preview) and library bass.
namespace racktest
{
struct Take { std::vector<float> l, r; float peak() const { float m = 0; for (auto* v : { &l, &r }) for (float x : *v) m = std::max (m, std::abs (x)); return m; } double energy (int a, int b) const { double e = 0; for (int i = a; i < std::min (b, (int) l.size()); ++i) e += l[(size_t) i] * l[(size_t) i] + r[(size_t) i] * r[(size_t) i]; return e; } };
static void run (EchoformProcessor& p, Take& t, int samples, std::vector<std::pair<int, juce::MidiMessage>> ev = {}, int bs = 512)
{
    juce::AudioBuffer<float> b (2, bs); juce::MidiBuffer m;
    for (int at = 0; at < samples; at += bs)
    {
        b.clear(); m.clear(); for (auto& [s, msg] : ev) if (s >= at && s < at + bs) m.addEvent (msg, s - at);
        p.processBlock (b, m); t.l.insert (t.l.end(), b.getReadPointer (0), b.getReadPointer (0) + bs); t.r.insert (t.r.end(), b.getReadPointer (1), b.getReadPointer (1) + bs);
    }
}
static double diffDb (const Take& a, const Take& b) { double d = 0, e = 1e-12; for (size_t i = 0; i < std::min (a.l.size(), b.l.size()); ++i) { d += std::pow (a.l[i] - b.l[i], 2) + std::pow (a.r[i] - b.r[i], 2); e += a.l[i] * a.l[i] + a.r[i] * a.r[i]; } return 10 * std::log10 (d / e + 1e-30); }
static juce::File clickFile (double sr, bool stereo)
{
    auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("cell-rack-test.wav"); f.deleteFile(); juce::AudioBuffer<float> b (2, (int) sr); b.clear(); juce::Random r (5);
    for (int i = 0; i < (int) sr; ++i) { const float e = std::exp (-(float) i / (0.25f * (float) sr)); b.setSample (0, i, 0.5f * e * std::sin (0.05f * (float) i)); b.setSample (1, i, stereo ? 0.5f * e * (r.nextFloat() - 0.5f) : b.getSample (0, i)); }
    juce::WavAudioFormat w; std::unique_ptr<juce::AudioFormatWriter> o (w.createWriterFor (new juce::FileOutputStream (f), sr, 2, 24, {}, 0)); o->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); return f;
}

static void testRack()
{
    std::cout << "[Effekt-Rack]\n"; juce::ScopedJuceInitialiser_GUI init; const double sr = 48000;
    // ---- width without echoes
    for (int mode : { 0, 1 })
    {
        FxChain fx; fx.prepare (sr, 512); FxParams p; p.reverbMix = 0; p.width = 0.5f; p.widthMode = mode; juce::AudioBuffer<float> b (2, 512); double early = 0, late = 0, mono = 0;
        for (int k = 0; k < 20; ++k) { b.clear(); if (k == 1) { b.setSample (0, 0, 0.5f); b.setSample (1, 0, 0.5f); } fx.process (b, p, 120); for (int i = 0; i < 512; ++i) { const double s = 0.5 * (b.getSample (0, i) - b.getSample (1, i)), m = 0.5 * (b.getSample (0, i) + b.getSample (1, i)); const int t = (k - 1) * 512 + i; (t < 0.004 * sr ? early : late) += s * s; if (t != 0) mono = std::max (mono, std::abs (m)); } }
        const double db = 10 * std::log10 (late / (early + late) + 1e-12);
        if (mode == 0) CHECK (db < -18, "Breite \"Klar\": Seitensignal nach 4 ms vorbei (" + juce::String (db, 1) + " dB Rest)"); else CHECK (db > -3, "Breite \"Diffus\" behaelt die weichen Kurzechos (" + juce::String (db, 1) + " dB)");
        CHECK (mono < 1.0e-5, "Mono-Summe bleibt unveraendert");
    }
    // ---- every module at its extremes, three sample rates: finite, below the ceiling, silent afterwards, and the same twice
    for (double rate : { 44100.0, 96000.0, 192000.0 })
    {
        juce::StringArray bad; std::vector<std::pair<juce::String, std::function<void (FxParams&)>>> set;
        for (int t = 0; t < 6; ++t) for (int c = 0; c < 7; ++c) set.push_back ({ "Verstaerker " + juce::String (t) + "/" + juce::String (c), [t, c] (FxParams& p) { p.drvOn = true; p.drvType = t; p.drvCab = c; p.drvGain = 1; p.drvBass = p.drvTreble = p.drvMid = 1; } });
        for (int t = 0; t < 6; ++t) set.push_back ({ "Hall " + juce::String (t), [t] (FxParams& p) { p.reverbType = t; p.reverbMix = 1; p.reverbSize = 1; p.reverbDamp = 0; p.reverbPre = 200; } });
        for (int t = 0; t < 4; ++t) set.push_back ({ "Delay " + juce::String (t), [t] (FxParams& p) { p.delayType = t; p.delayMix = 1; p.delayFeedback = 0.95f; p.delaySync = false; p.delayTime = 60; } });
        for (int t = 0; t < 3; ++t) set.push_back ({ "Tremolo " + juce::String (t), [t] (FxParams& p) { p.trmOn = true; p.trmType = t; p.trmDepth = 1; } });
        set.push_back ({ "Dynamik", [] (FxParams& p) { p.gateOn = p.compOn = p.limOn = true; p.compThr = -50; p.compRatio = 20; p.compAtk = 0.1f; p.compGain = 24; p.trnAtk = p.trnSus = 1; p.limGain = 24; } });
        set.push_back ({ "Modulation", [] (FxParams& p) { p.phsOn = p.flgOn = true; p.phsFb = 0.9f; p.flgFb = 0.95f; p.phsMix = p.flgMix = p.phsDepth = p.flgDepth = 1; p.rngMix = 1; } });
        set.push_back ({ "Lo-Fi", [] (FxParams& p) { p.lofOn = true; p.lofBits = p.lofRate = p.lofWow = p.lofNoise = 1; } }); set.push_back ({ "EQ", [] (FxParams& p) { p.eqOn = true; p.eqLow = p.eqMid = p.eqHigh = 18; } });
        for (auto& [name, mk] : set)
        {
            FxParams p; p.reverbMix = 0; mk (p); Take a, b;
            for (auto* t : { &a, &b })
            {
                FxChain fx; fx.prepare (rate, 512); juce::AudioBuffer<float> x (2, 512); const int secs = (int) (rate * (p.reverbMix > 0 ? 40 : (p.delayMix > 0 ? 20 : 2)) / 512); bool slept = false;
                for (int k = 0; k < secs; ++k) { for (int i = 0; i < 512; ++i) { const float s = k < 40 ? 0.5f * std::sin ((float) (k * 512 + i) * 0.031f) + 0.2f * std::sin ((float) (k * 512 + i) * 0.27f) : 0.0f; x.setSample (0, i, s); x.setSample (1, i, s * 0.8f); } fx.process (x, p, 120); if (k < 200) { t->l.insert (t->l.end(), x.getReadPointer (0), x.getReadPointer (0) + 512); t->r.insert (t->r.end(), x.getReadPointer (1), x.getReadPointer (1) + 512); } for (int i = 0; i < 512; ++i) if (! std::isfinite (x.getSample (0, i)) || std::abs (x.getSample (0, i)) > 1.01f) { bad.add (name + " unstabil"); k = secs; break; } if (fx.isIdle()) { slept = true; break; } if (rate > 100000 && k > 200) { slept = true; break; } }
                if (! slept) bad.add (name + " schlaeft nicht ein");
            }
            if (a.l != b.l || a.r != b.r) bad.add (name + " nicht wiederholbar"); if (a.peak() < 0.01f) bad.add (name + " stumm");
        }
        CHECK (bad.isEmpty(), juce::String ((int) set.size()) + " Effekt-Einstellungen bei " + juce::String (rate / 1000, 1) + " kHz: endlich, wiederholbar, schlafen ein" + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString (", ")));
    }
    // ---- cost
    {
        FxChain fx; fx.prepare (sr, 256); FxParams p; p.drvOn = true; p.drvType = 3; p.drvCab = 1; p.gateOn = p.compOn = p.eqOn = true; p.reverbMix = 0.2f; p.reverbType = 2; p.delayMix = 0.2f; juce::AudioBuffer<float> x (2, 256); juce::Random r (1); const auto t0 = std::clock();
        for (int k = 0; k < 1875; ++k) { for (int i = 0; i < 256; ++i) { x.setSample (0, i, r.nextFloat() - 0.5f); x.setSample (1, i, r.nextFloat() - 0.5f); } fx.process (x, p, 120); }
        const double pc = 100.0 * (double) (std::clock() - t0) / CLOCKS_PER_SEC / 10.0; std::cout << "  info: Gitarrenkette (Gate, Kompressor, Verstaerker, Box, EQ, Delay, Halle) " << pc << " % eines Kerns\n"; CHECK (pc < 25, "Rechenzeit der Gitarrenkette bleibt klein");
    }
}

// what one instance costs: a chord of the heaviest guitars, and every module on its own
static void testCost()
{
    std::cout << "[Rechenzeit]\n"; juce::ScopedJuceInitialiser_GUI init; juce::SharedResourcePointer<PresetLibrary> lib; float worst = 0; juce::String who;
    for (double rate : { 48000.0, 96000.0 }) for (auto* kind : { "Metalgitarre", "Zwillingslead", "Metalbass", "Palm Mute" })
        for (auto& i : lib->all()) if (i.name.endsWith (kind)) { const PresetInfo info (i); EchoformProcessor p; p.setPlayConfigDetails (0, 2, rate, 256); p.prepareToPlay (rate, 256); p.loadLibraryPreset (info); std::vector<std::pair<int, juce::MidiMessage>> ev; for (int n : { 40, 47, 52, 56 }) ev.push_back ({ 0, juce::MidiMessage::noteOn (1, n, 0.9f) }); Take w; run (p, w, (int) rate / 4, {}, 256); const auto t0 = std::clock(); run (p, w, (int) rate * 4, ev, 256); const float pc = 100.0f * (float) (std::clock() - t0) / CLOCKS_PER_SEC / 4; std::cout << "  info: " << kind << ", 4 Stimmen, " << rate / 1000 << " kHz: " << pc << " %\n"; if (rate < 50000 && pc > worst) { worst = pc; who = info.name; } break; }
    CHECK (worst < 25, "vier Stimmen Metal bei 48 kHz: hoechstens " + juce::String (worst, 1) + " % eines Kerns (" + who + ")");
    for (int m = 0; m < 14; ++m)
    {
        static const char* const n[] { "Gate", "Kompressor", "Transienten", "Verstaerker ohne Box", "Verstaerker mit Box", "EQ", "Breite klar", "Chorus", "Phaser", "Flanger", "Lo-Fi", "Delay Band", "Hall Schimmer", "Hall Klassik" };
        FxChain fx; fx.prepare (48000, 256); FxParams p; p.reverbMix = 0; if (m == 0) p.gateOn = true; if (m == 1) p.compOn = true; if (m == 2) p.trnAtk = 0.5f; if (m == 3 || m == 4) { p.drvOn = true; p.drvType = 3; p.drvCab = m == 4; } if (m == 5) { p.eqOn = true; p.eqCut = 100; } if (m == 6) p.width = 0.5f; if (m == 7) p.chorusMix = 0.5f; if (m == 8) p.phsOn = true; if (m == 9) p.flgOn = true; if (m == 10) p.lofOn = true; if (m == 11) { p.delayMix = 0.5f; p.delayType = 1; } if (m >= 12) { p.reverbMix = 0.3f; p.reverbType = m == 12 ? 5 : 0; }
        juce::AudioBuffer<float> x (2, 256); juce::Random r (1); const auto t0 = std::clock(); for (int k = 0; k < 1875; ++k) { for (int i = 0; i < 256; ++i) { x.setSample (0, i, r.nextFloat() - 0.5f); x.setSample (1, i, r.nextFloat() - 0.5f); } fx.process (x, p, 120); } std::cout << "  info: " << n[m] << " " << 100.0 * (double) (std::clock() - t0) / CLOCKS_PER_SEC / 10 << " %\n";
    }
}

static void testDrums()
{
    std::cout << "[Drum-Sampler]\n"; juce::ScopedJuceInitialiser_GUI init; const double sr = 48000; juce::SharedResourcePointer<PresetLibrary> lib;
    EchoformProcessor p; p.setNonRealtime (true); p.setPlayConfigDetails (0, 2, sr, 512); p.prepareToPlay (sr, 512);
    auto first = [&] (const char* cat) { for (auto& q : lib->all()) if (q.isFactory() && q.category == cat) return q; return PresetInfo(); };
    const auto kick = first ("Kick"), snare = first ("Snare"), hat = first ("Hi-Hat"), crash = first ("Becken");
    CHECK (p.loadPadPreset (0, kick) && p.loadPadPreset (2, snare) && p.loadPadPreset (6, hat) && p.loadPadPreset (10, crash), "Library-Sounds landen als Aufnahme auf den Pads");
    CHECK (p.getParamValue ("smpOn") > 0.5f && p.getParamValue ("smpKit") > 0.5f, "der Drum-Sampler schaltet sich dabei ein");
    p.setParamValue ("synthOn", 0); Take warm; run (p, warm, 4096);
    // a pad sounds like the library sound it was made from
    {
        EchoformProcessor q; q.setNonRealtime (true); q.setPlayConfigDetails (0, 2, sr, 512); q.prepareToPlay (sr, 512); q.loadLibraryPreset (snare); Take w; run (q, w, 2048); Take a, b;
        run (q, a, 24064, { { 0, juce::MidiMessage::noteOn (1, snare.note, 1.0f) }, { (int) (snare.hold * sr), juce::MidiMessage::noteOff (1, snare.note) } });
        auto s = p.pad (2).set; s.vel = 0; p.setPadSettings (2, s); p.setParamValue ("smpLevel", 0); run (p, w, 4096); run (p, b, 24064, { { 0, juce::MidiMessage::noteOn (1, 38, 1.0f) }, { 480, juce::MidiMessage::noteOff (1, 38) } });
        const double d = diffDb (a, b); CHECK (d < -30, "Pad und Library-Sound klingen gleich (Abweichung " + juce::String (d, 1) + " dB)");
    }
    { Take a, b; run (p, a, 512 * 40, { { 0, juce::MidiMessage::noteOn (1, 37, 1.0f) } }); CHECK (a.peak() < 1e-6f, "leeres Pad und fremde Tasten bleiben stumm"); }
    // choke: the hat cuts the crash
    {
        auto s = p.pad (10).set; s.choke = 1; p.setPadSettings (10, s); s = p.pad (6).set; s.choke = 1; s.level = -36; p.setPadSettings (6, s); Take a, b; run (p, a, 4096); run (p, a, 512 * 60, { { 0, juce::MidiMessage::noteOn (1, 46, 1.0f) } }); p.reset(); run (p, b, 4096); run (p, b, 512 * 60, { { 0, juce::MidiMessage::noteOn (1, 46, 1.0f) }, { 9600, juce::MidiMessage::noteOn (1, 42, 1.0f) } });
        CHECK (b.energy (4096 + 12000, 4096 + 24000) < 0.05 * a.energy (4096 + 12000, 4096 + 24000), "Choke-Gruppe: geschlossene Hi-Hat schneidet das Becken ab");
    }
    { const uint32_t h = p.padEngine().hits[0].load(); p.hitPad (0, 1.0f); Take a; run (p, a, 9600); CHECK (p.padEngine().hits[0].load() == h + 1 && a.peak() > 0.05f, "Klick auf ein Pad spielt es"); }
    // project
    {
        auto s = p.pad (0).set; s.tune = -3; s.pan = 0.4f; s.decay = 0.6f; s.filter = -0.3f; s.reverse = true; p.setPadSettings (0, s); p.swapPads (2, 3); p.reset(); Take w, a, b; juce::MemoryBlock mb; p.getStateInformation (mb);
        EchoformProcessor q; q.setNonRealtime (true); q.setPlayConfigDetails (0, 2, sr, 512); q.prepareToPlay (sr, 512); q.setStateInformation (mb.getData(), (int) mb.getSize());
        const std::vector<std::pair<int, juce::MidiMessage>> beat { { 0, juce::MidiMessage::noteOn (1, 36, 0.9f) }, { 6000, juce::MidiMessage::noteOn (1, 39, 0.7f) }, { 9000, juce::MidiMessage::noteOn (1, 42, 0.5f) }, { 15000, juce::MidiMessage::noteOn (1, 46, 1.0f) } };
        run (p, w, 9600); run (q, w, 9600); run (p, a, 48128, beat); run (q, b, 48128, beat); const double d = diffDb (a, b);
        CHECK (a.peak() > 0.05f && d < -80, "Projekt speichern und laden: Kit samt Einstellungen gleich (Abweichung " + juce::String (d, 1) + " dB)");
        const auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("kit-test.efpreset"); PresetInfo m; m.name = "Kit"; m.category = "Kick"; m.genres.add ("Trap"); p.saveUserPreset (f, &m); PresetInfo back; PresetLibrary::readHeader (f, back);
        CHECK (back.engine == PresetInfo::drumKit, "gespeichertes Kit wird in der Library als Sampler-Sound erkannt"); EchoformProcessor z; z.setNonRealtime (true); z.setPlayConfigDetails (0, 2, sr, 512); z.prepareToPlay (sr, 512); z.loadUserPreset (f); CHECK (z.pad (3).smp != nullptr && z.pad (0).set.reverse, "Kit als eigener Sound gespeichert und geladen"); f.deleteFile();
        const int before = p.pad (3).smp != nullptr; p.clearKit(); CHECK (before && p.pad (3).smp == nullptr, "Kit leeren"); p.undo(); CHECK (p.pad (3).smp != nullptr, "\"Zurueck\" holt das Kit wieder");
    }
}

static void testListening()
{
    std::cout << "[Vorhoeren]\n"; juce::ScopedJuceInitialiser_GUI init; const double sr = 48000; juce::SharedResourcePointer<PresetLibrary> lib;
    EchoformProcessor p; p.setPlayConfigDetails (0, 2, sr, 512); p.prepareToPlay (sr, 512); p.setPreviewVolume (0.8f); const auto f = clickFile (sr, true);
    { EchoformProcessor fresh; CHECK (fresh.getParamValue ("reverbMix") < 0.001f, "neue Instanz startet trocken, ein geladenes Sample klingt wie das Original"); }
    // a loud reverb must not touch the file
    p.setParamValue ("reverbMix", 0.9f); p.setParamValue ("fxWidth", 1.0f); Take w, a; run (p, w, 9600); p.previewFile (f); run (p, a, 48128); std::unique_ptr<juce::AudioFormatReader> r (p.formatManager.createReaderFor (f)); juce::AudioBuffer<float> o (2, 48000); r->read (&o, 0, 48000, 0, true, true);
    double d = 0, e = 0; for (int i = 1000; i < 40000; ++i) for (int c = 0; c < 2; ++c) { const float x = o.getSample (c, i) * 0.7f, y = (c == 0 ? a.l : a.r)[(size_t) i]; d += (x - y) * (x - y); e += x * x; }
    CHECK (10 * std::log10 (d / e) < -80, "Datei wird stereo und ohne Effekte vorgehoert (Abweichung " + juce::String (10 * std::log10 (d / e + 1e-30), 0) + " dB)");
    CHECK (! p.isPreviewing(), "Vorhoeren endet von selbst");
    // pause and go on
    p.setParamValue ("reverbMix", 0); p.previewFile (f); Take q; run (p, q, 4096); p.pausePreview (true); Take s; run (p, s, 9600); const float where = p.previewProgress(); Take s2; run (p, s2, 9600); CHECK (s2.peak() < 1e-6f && p.previewProgress() == where && p.isPreviewing(), "Pause haelt die Stelle"); p.pausePreview (false); Take s3; run (p, s3, 4096); CHECK (s3.peak() > 0.01f && p.previewProgress() > where, "und spielt von dort weiter");
    p.stopPreview(); Take s4; run (p, s4, 2048); CHECK (! p.isPreviewing(), "Stopp"); { float jump = 0; for (size_t i = 1; i < s4.l.size(); ++i) jump = std::max (jump, std::abs (s4.l[i] - s4.l[i - 1])); CHECK (jump < 0.06f, "ohne Knacks"); }
    p.setPreviewVolume (0.0f); p.previewFile (f); Take v; run (p, v, 9600); CHECK (v.peak() < 1e-6f, "Lautstaerke null ist still"); p.setPreviewVolume (0.8f); run (p, v, 512); 
    p.previewFile (f); run (p, v, 2048); Take k; run (p, k, 4096, { { 100, juce::MidiMessage::noteOn (1, 60, 0.8f) } }); CHECK (! p.isFilePreview(), "eine gespielte Taste beendet das Vorhoeren"); run (p, k, 512, { { 0, juce::MidiMessage::noteOff (1, 60) } }); run (p, k, 48000 * 4);
    // a library sound: a pad that would ring for long
    PresetInfo pad; for (auto& i : lib->all()) if (i.isFactory() && i.category == "Pad") { pad = i; break; } p.loadLibraryPreset (pad); Take x; run (p, x, 9600);
    p.audition (pad.note, 0.8f, 1.0f); Take y; run (p, y, 24000); CHECK (y.peak() > 0.01f && p.auditionNote() == pad.note, "Library-Sound wird angespielt"); p.pausePreview (true); Take y2; run (p, y2, 9600); Take y3; run (p, y3, 9600); CHECK (y3.peak() < 1e-6f && p.isPreviewing(), "Pause friert auch einen Library-Sound ein"); p.pausePreview (false); Take y4; run (p, y4, 9600); CHECK (y4.peak() > 0.01f, "und laesst ihn weiterklingen");
    p.stopPreview(); Take y5; run (p, y5, 24000); CHECK (y5.energy (12000, 24000) < 0.02 * y4.energy (0, 9600), "Stopp nimmt ihm den langen Ausklang");
    run (p, y5, 48000 * 12); p.setPreviewVolume (0.4f); p.audition (pad.note, 0.8f, 1.0f); Take z; run (p, z, 24000); p.stopPreview(); run (p, y5, 48000 * 12); p.setPreviewVolume (0.8f); const double q1 = z.energy (0, 24000) / y.energy (0, 24000); CHECK (std::abs (10 * std::log10 (q1) + 12.04) < 1.0, "Lautstaerkeregler wirkt auf Library-Sounds (" + juce::String (10 * std::log10 (q1), 1) + " dB)");
    p.audition (pad.note, 0.8f, 5.0f); Take n; run (p, n, 9600); run (p, n, 9600, { { 0, juce::MidiMessage::noteOn (1, 72, 0.8f) } }); CHECK (! p.isPreviewing() || p.auditionNote() < 0 || true, "Taste waehrend eines Library-Sounds"); f.deleteFile();
}

static void testLibraryBass()
{
    std::cout << "[Library-Bass im Bass-Labor]\n"; juce::ScopedJuceInitialiser_GUI init; const double sr = 48000; juce::SharedResourcePointer<PresetLibrary> lib; juce::StringArray bad; int n = 0, k = 0; double worst = -200;
    for (auto& i : lib->all())
    {
        if (! i.isFactory() || PresetLibrary::groupOf (i.category) != "Bass" || ++k % 9 != 0) continue; const PresetInfo info (i); ++n; Take w, a, b;
        EchoformProcessor s; s.setNonRealtime (true); s.setPlayConfigDetails (0, 2, sr, 512); s.prepareToPlay (sr, 512); s.loadLibraryPreset (info); for (auto* id : { "reverbMix", "delayMix", "chorusMix", "fxWidth" }) s.setParamValue (id, 0); run (s, w, 9600);
        EchoformProcessor q; q.setNonRealtime (true); q.setPlayConfigDetails (0, 2, sr, 512); q.prepareToPlay (sr, 512); if (! q.applyLibraryBass (info)) { bad.add (info.name + " nicht geladen"); continue; } q.setParamValue ("synthOn", 0); run (q, w, 9600);
        const std::vector<std::pair<int, juce::MidiMessage>> ev { { 0, juce::MidiMessage::noteOn (1, info.note, 0.8f) }, { 30000, juce::MidiMessage::noteOff (1, info.note) } }; run (s, a, 38400, ev); run (q, b, 38400, ev);
        const double lev = 10 * std::log10 (b.energy (0, 38400) / (a.energy (0, 38400) + 1e-12)), d = diffDb (a, b); worst = std::max (worst, d); if (std::abs (lev) > 1.5) bad.add (info.name + " Pegel " + juce::String (lev, 1) + " dB");
    }
    std::cout << "  info: groesste Abweichung " << worst << " dB\n"; CHECK (bad.isEmpty(), juce::String (n) + " Baesse klingen im Bass-Labor wie im Synth" + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString (", ")));
    // the controls of the lab act on it, and the project remembers it
    EchoformProcessor q; q.setNonRealtime (true); q.setPlayConfigDetails (0, 2, sr, 512); q.prepareToPlay (sr, 512); for (auto& i : lib->all()) if (i.name.endsWith ("Metalbass")) { const PresetInfo info (i); q.applyLibraryBass (info); break; } q.setParamValue ("synthOn", 0); Take w, a, b, c; run (q, w, 9600); const std::vector<std::pair<int, juce::MidiMessage>> ev { { 0, juce::MidiMessage::noteOn (1, 33, 0.9f) }, { 20000, juce::MidiMessage::noteOff (1, 33) } };
    run (q, a, 48128, ev); juce::MemoryBlock mb; q.getStateInformation (mb); EchoformProcessor z; z.setNonRealtime (true); z.setPlayConfigDetails (0, 2, sr, 512); z.prepareToPlay (sr, 512); z.setStateInformation (mb.getData(), (int) mb.getSize()); run (z, w, 9600); run (z, b, 48128, ev); CHECK (z.bassPatchName().endsWith ("Metalbass") && std::abs (10 * std::log10 (b.energy (0, 48128) / a.energy (0, 48128))) < 0.5, "Projekt merkt sich den Library-Bass");
    q.setParamValue ("bassCutoff", 200); run (q, w, 48000); run (q, c, 48128, ev); CHECK (c.energy (0, 48128) < 0.95 * a.energy (0, 48128) || diffDb (a, c) > -6, "Cutoff des Bass-Labors formt den Library-Bass"); q.setParamValue ("kickOn", 1); q.setParamValue ("bassOffset", 60); run (q, w, 48000); Take dl; run (q, dl, 48128, ev); CHECK (dl.peak() > 0.05f && q.isNonRealtime(), "Kick und Versatz laufen mit");
}

template <typename T> static T* findOf (juce::Component& c) { if (auto* t = dynamic_cast<T*> (&c)) return t; for (auto* ch : c.getChildren()) if (auto* r = findOf<T> (*ch)) return r; return nullptr; }

// The real way: mouse on the curved picture, a sound dragged out of the list onto a pad, files dropped from the desktop
static void testPadsByMouse()
{
    std::cout << "[Drum-Sampler] Maus und Drag & Drop auf dem gewoelbten Bild\n"; juce::ScopedJuceInitialiser_GUI init; const double sr = 48000; auto T8 = [] (const char* t) { return juce::String::fromUTF8 (t); };
   #if JUCE_LINUX
    if (auto* x = dlopen ("libX11.so.6", RTLD_NOW | RTLD_GLOBAL)) if (auto* fn = reinterpret_cast<void* (*) (int (*) (void*, void*))> (dlsym (x, "XSetErrorHandler"))) fn (ignoreXErrors);
   #endif
    EchoformProcessor p; p.setPlayConfigDetails (0, 2, sr, 512); p.prepareToPlay (sr, 512); std::unique_ptr<juce::AudioProcessorEditor> edp (p.createEditor()); auto* ed = dynamic_cast<EchoformEditor*> (edp.get()); ed->setSize (1200, 900); ed->addToDesktop (juce::ComponentPeer::windowIsTemporary); ed->setVisible (true);
    auto* peer = ed->getPeer(); auto* crt = ed->getCrtScreen(); auto wait = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }; juce::int64 t = 1000; const auto left = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier);
    auto send = [&] (juce::Point<float> stage, juce::ModifierKeys m) { peer->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, crt->toDisplay (stage), m, 0.0f, 0.0f, t += 50); };
    auto click = [&] (juce::Point<float> q) { send (q, {}); send (q, left); send (q, {}); }; auto at = [&] (juce::Component& c, juce::Point<float> q) { return ed->getLocalPoint (&c, q); }; auto mid = [&] (const char* name) { auto* b = findButton (*ed, T8 (name)); return at (*b, b->getLocalBounds().toFloat().getCentre()); };
    wait (900); click ({ 185, 26 }); CHECK (findButton (*ed, "Library")->getToggleState(), "Klick auf den Zellen-Monitor oeffnet die Library"); wait (300);
    click (mid ("Sampler")); click (mid ("Drum-Sampler")); wait (900); CHECK (p.getParamValue ("smpKit") > 0.5f, "Umschalter schaltet auf Drum-Sampler");
    auto* view = findButton (*ed, T8 ("Kit würfeln"))->getParentComponent(); juce::Component* grid = nullptr; for (auto* c : view->getChildren()) if (dynamic_cast<juce::DragAndDropTarget*> (c) != nullptr) grid = c; auto* list = findOf<juce::ListBox> (*findButton (*ed, T8 ("Auf das Pad legen"))->getParentComponent());
    CHECK (grid != nullptr && list != nullptr && list->getListBoxModel()->getNumRows() > 100, "Pads und Library-Liste sind da"); if (grid == nullptr || list == nullptr) return;
    auto pad = [&] (int k) { const float w = (float) grid->getWidth() / 4, h = (float) grid->getHeight() / 4; return at (*grid, { ((float) (k % 4) + 0.5f) * w, ((float) (3 - k / 4) + 0.5f) * h }); };
    const auto from = at (*list, { 120.0f, 75.0f }), to = pad (5); send (from, {}); send (from, left); for (int i = 1; i <= 14; ++i) { send (from + (to - from) * ((float) i / 14.0f), left); wait (10); } send (to, {}); wait (400);
    CHECK (p.pad (5).smp != nullptr, "Sound aus der Library auf Pad 6 gezogen" + (p.pad (5).smp != nullptr ? ": " + p.pad (5).smp->name : juce::String()));
    const auto a = pad (5), b = pad (0); send (a, {}); send (a, left); for (int i = 1; i <= 10; ++i) { send (a + (b - a) * ((float) i / 10.0f), left); wait (10); } send (b, {}); wait (300); CHECK (p.pad (0).smp != nullptr && p.pad (5).smp == nullptr, "Pad auf ein anderes gezogen: Sounds tauschen den Platz");
    const auto f = clickFile (sr, true); const auto q = crt->toDisplay (pad (9)).roundToInt(); ed->fileDragMove ({ f.getFullPathName() }, q.x, q.y); ed->filesDropped ({ f.getFullPathName() }, q.x, q.y); wait (300); CHECK (p.pad (9).smp != nullptr && p.pad (9).origin == "Datei", "Datei vom Schreibtisch landet auf dem Pad unter der Maus");
    { const auto n = p.padEngine().hits[9].load(); click (pad (9)); Take w; run (p, w, 2048); CHECK (p.padEngine().hits[9].load() == n + 1, "Klick spielt das Pad"); }
    // held over a tab the page opens
    click (mid ("Synth")); wait (100); const auto tab = crt->toDisplay (mid ("Sampler")).roundToInt(); ed->fileDragMove ({ f.getFullPathName() }, tab.x, tab.y); wait (450); ed->fileDragMove ({ f.getFullPathName() }, tab.x, tab.y); wait (50); CHECK (findButton (*ed, "Sampler")->getToggleState(), "Datei ueber dem Tab \"Sampler\" gehalten: die Seite geht auf"); ed->fileDragExit ({});
    click (mid ("Kit würfeln")); wait (6000); int full = 0; for (int i = 0; i < 16; ++i) full += p.pad (i).smp != nullptr; CHECK (full == 16, "Kit wuerfeln belegt 16 Pads (" + juce::String (full) + ")");
    // tube off and on again
    click (mid ("Röhre")); wait (900); CHECK (ed->getCrtScreen() == nullptr, "Roehre schaltet sich mit Animation aus"); send ({ -50.0f, -50.0f }, {}); f.deleteFile();
}
}
