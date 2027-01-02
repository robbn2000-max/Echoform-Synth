static void testResample()
{
    const auto a = sine (1000, 44100, 1.0), b = resample (a, 44100.0 / 48000.0), want = sine (1000, 48000, 1.0); float e = 0; for (int i = 2000; i < 46000; ++i) e = std::max (e, std::abs (b.getSample (0, i) - want.getSample (0, i)));
    check (e < 2.0e-4f, "Abtastratenwandlung: Abweichung " + juce::String (db (e), 1) + " dB");
    const auto hi = resample (sine (31000, 96000, 0.5), 2.0); check (hi.getMagnitude (1000, 20000) < 0.1f, "kein Aliasing beim Halbieren");
}
static void testStft() { juce::Random r (1); std::vector<float> x (20000), y (20000, 0.0f); for (auto& v : x) v = r.nextFloat() - 0.5f; Stft s (11, 4); std::vector<std::complex<float>> c ((size_t) s.bins); for (int f = 0; f < s.frames (20000); ++f) { s.forward (x.data(), 20000, f, c.data()); s.inverseAdd (c.data(), f, y.data(), 20000); } float e = 0; for (size_t i = 0; i < x.size(); ++i) e = std::max (e, std::abs (x[i] - y[i])); check (e < 1e-5f, "STFT baut das Signal genau wieder auf: " + juce::String (e)); }
static void testStretch()
{
    StretchSpec s; s.outSeconds = 2.4; s.outRate = 48000; s.semitones = 3; const auto a = stretch (sine (440, 44100, 2.0), 44100, s); check (a.getNumSamples() == 115200, "Länge stimmt");
    const double f = pitchOf (a, 48000, 30000, 32768); check (std::abs (1200 * std::log2 (f / (440 * std::pow (2, 0.25)))) < 2, "Tonhöhe auf 2 Cent: " + juce::String (f));
    // nothing to change: the recording itself
    auto d = drums (93, 2, 48000); StretchSpec t; t.outSeconds = d.b.getNumSamples() / 48000.0; t.outRate = 48000; t.strokes = true; t.from = t.to = d.kick; const auto same = stretch (d.b, 48000, t); float e = 0; for (int i = 0; i < same.getNumSamples(); ++i) e = std::max (e, std::abs (same.getSample (0, i) - d.b.getSample (0, i))); check (e == 0.0f, "ohne Änderung bleibt jedes Sample gleich");
    // drums to another tempo: strokes at the right place and identical to the recording
    for (double to : { 82.0, 110.0 })
    {
        const auto x = toMono (d.b); const auto hits = findHits (x, 48000); StretchSpec u; u.outRate = 48000; u.strokes = true; const double ratio = 93.0 / to; u.outSeconds = d.b.getNumSamples() / 48000.0 * ratio; for (auto& h : hits) { u.from.push_back (h.time); u.to.push_back (h.time * ratio); }
        const auto y = stretch (d.b, 48000, u); float worst = 0; for (double k : d.snare) { const int p = (int) std::lround (k * 48000), q = (int) std::lround (k * ratio * 48000); double err = 0, en = 1e-9; int best = 0; double be = 1e9; for (int sh = -60; sh <= 60; ++sh) { err = en = 0; for (int i = 100; i < 2000; ++i) { const double v = d.b.getSample (0, p + i), w = y.getSample (0, q + i + sh); err += (v - w) * (v - w); en += v * v; } if (err / en < be) { be = err / en; best = sh; } } worst = std::max (worst, (float) be); check (std::abs (best) < 30, "Anschlag sitzt, daneben um " + juce::String (best)); }
        check (worst < 0.01f, "Snare bleibt die Aufnahme (Fehler " + juce::String (10 * std::log10 (worst), 1) + " dB) bei " + juce::String (to));
        save ("/tmp/out_drums_" + juce::String ((int) to) + ".wav", y, 48000);
    }
}
static void testHits()
{
    for (double bpm : { 78.0, 93.0, 140.0 })
    {
        const auto d = drums (bpm, 2, 44100); if (bpm == 93) save ("/tmp/d93.wav", d.b, 44100); const auto h = findHits (toMono (d.b), 44100); auto near = [&] (double t, auto f) { for (auto& q : h) if (std::abs (q.time - t) < 0.006) return f (q); return false; }; int k = 0, s = 0, a = 0, fk = 0;
        for (double t : d.kick) k += near (t, [] (const Hit& q) { return q.kick > 0.4f; }); for (double t : d.snare) s += near (t, [] (const Hit& q) { return q.snare > 0.4f; }); for (double t : d.hat) a += near (t, [] (const Hit&) { return true; });
        for (auto& q : h) if (q.kick > 0.4f) { bool is = false; for (double t : d.kick) is = is || std::abs (t - q.time) < 0.01; fk += ! is; }
        check (k == (int) d.kick.size() && s == (int) d.snare.size(), juce::String (bpm) + ": Kick " + juce::String (k) + "/" + juce::String (d.kick.size()) + ", Snare " + juce::String (s) + "/" + juce::String (d.snare.size())); check (a == (int) d.hat.size(), "alle Hi-Hats gefunden: " + juce::String (a) + "/" + juce::String (d.hat.size())); check (fk == 0, "falsche Kicks: " + juce::String (fk));
        double beats = 0; const double t = findTempo (toMono (d.b), 44100, &beats); check (std::abs (t - bpm) < 0.05 && beats == 8, "Tempo " + juce::String (t, 2) + " statt " + juce::String (bpm) + ", Schläge " + juce::String (beats));
    }
}
static void testNames()
{
    auto n = [] (const char* s) { return hintsFromName (s); };
    check (n ("KSHMR_Trap_Songstarter_140_Am.wav").bpm == 140 && n ("KSHMR_Trap_Songstarter_140_Am.wav").key.text() == "A Moll" && n ("KSHMR_Trap_Songstarter_140_Am.wav").role == Role::mix, "Songstarter-Name");
    check (n ("DS_BB_93_drum_loop_dusty.wav").bpm == 93 && n ("DS_BB_93_drum_loop_dusty.wav").role == Role::drums && ! n ("DS_BB_93_drum_loop_dusty.wav").key.known(), "Drum-Loop-Name");
    check (n ("OS_87_C#min_keys_loop.wav").key.text() == "C# Moll" && n ("OS_87_C#min_keys_loop.wav").bpm == 87, "C#min"); check (n ("lead 120bpm F major.wav").key.text() == "F Dur", "F major"); check (n ("TS_hihat_loop_808_trap_150.wav").role == Role::hat, "Hi-Hat"); check (n ("Bb_maj_pad_70.wav").key.text() == "A# Dur", "Bb");
    check (semitonesBetween (Key::fromText ("Am"), Key::fromText ("C")) == 0 && semitonesBetween (Key::fromText ("Am"), Key::fromText ("Cm")) == 3 && semitonesBetween (Key::fromText ("C"), Key::fromText ("F#m")) == -3, "Abstand der Tonarten");
}
static Buffer chords (const std::vector<std::vector<int>>& c, double sr, double each) { Buffer b (1, (int) (sr * each * c.size())); b.clear(); for (size_t i = 0; i < c.size(); ++i) for (int p : c[i]) for (int k = 0; k < (int) (each * sr * 0.95); ++k) { const double t = k / sr, f = 440 * std::pow (2, (p - 69) / 12.0); double v = 0; for (int h = 1; h < 9; ++h) v += std::sin (2 * 3.14159265 * f * h * t) / h; b.addSample (0, (int) (i * each * sr) + k, (float) (0.12 * v * std::exp (-t * 2.5) * std::min (1.0, t * 300))); } return b; }
static void testKey() { struct C { const char* k; std::vector<std::vector<int>> c; }; for (auto& q : std::vector<C> { { "A Moll", { { 57, 60, 64 }, { 53, 57, 60 }, { 55, 59, 62 }, { 52, 56, 59 } } }, { "F Dur", { { 53, 57, 60 }, { 58, 62, 65 }, { 60, 64, 67 }, { 53, 57, 60 } } }, { "C# Moll", { { 49, 61, 64, 68 }, { 57, 61, 64 }, { 54, 57, 61 }, { 56, 60, 63 } } } }) { float ct = 0; const auto k = findKey (toMono (chords (q.c, 44100, 1.0)), 44100, &ct); check (k.text() == q.k, juce::String (q.k) + " erkannt als " + k.text()); check (std::abs (ct) < 3, "Stimmung " + juce::String (ct)); } }
static void testTranscribe()
{
    const std::vector<std::vector<int>> c { { 57, 60, 64 }, { 53, 57, 60 }, { 55, 59, 62 }, { 52, 56, 59, 64 } }; const auto b = chords (c, 44100, 0.9); const auto n = Transcriber::transcribe (b, 44100, {}); int hit = 0, total = 0;
    for (size_t i = 0; i < c.size(); ++i) for (int p : c[i]) { ++total; for (auto& q : n) if (q.pitch == p && std::abs (q.start - i * 0.9) < 0.05) { ++hit; break; } } check (hit == total && (int) n.size() <= total + 1, "Noten " + juce::String (hit) + "/" + juce::String (total) + ", gefunden " + juce::String (n.size())); for (auto& q : n) std::cout << juce::String (q.start, 2) << "-" << juce::String (q.end, 2) << ":" << q.pitch << " "; std::cout << "\n";
}
static std::vector<std::pair<juce::String, std::function<void()>>> groups() { return { { "resample", testResample }, { "stft", testStft }, { "names", testNames }, { "hits", testHits }, { "key", testKey }, { "stretch", testStretch }, { "transcribe", testTranscribe } }; }

static int tool (const juce::StringArray& a)
{
    if (a[1] == "window")      // window in.f32 out.f32: one network window, compared with the original by compare_basic_pitch.py
    { juce::MemoryBlock m; juce::File (a[2]).loadFileAsData (m); std::vector<float> n (172 * 88), o (172 * 88), c (172 * 264); const auto t = juce::Time::getMillisecondCounterHiRes(); Transcriber::runWindow ((const float*) m.getData(), n.data(), o.data(), c.data()); std::cout << "ms " << juce::Time::getMillisecondCounterHiRes() - t << "\n"; juce::File f (a[3]); f.deleteFile(); juce::FileOutputStream s (f); s.write (n.data(), n.size() * 4); s.write (o.data(), o.size() * 4); s.write (c.data(), c.size() * 4); return 0; }
    if (a[1] == "analyse") { for (int i = 2; i < a.size(); ++i) { if (a[i] == "-v") continue; const auto c = load (a[i]); const auto r = analyse (c.audio, c.sr, juce::File (a[i]).getFileName()); int k = 0, s = 0, h = 0; for (auto& q : r.hits) { k += q.kick > 0.4f; s += q.snare > 0.4f; h += q.hat > 0.4f; } std::cout << juce::File (a[i]).getFileName() << ": " << juce::String (r.bpm, 2) << " BPM, " << r.beats << " Schläge, " << r.key.text() << " (" << juce::String (r.key.confidence, 2) << "), " << juce::String (r.cents, 0) << " ct, " << roleName (r.role) << ", Anschläge " << r.hits.size() << " K" << k << " S" << s << " H" << h << "\n"; if (a.contains ("-v")) for (auto& q : r.hits) std::cout << juce::String (q.time, 4) << " " << juce::String (q.strength, 2) << " k" << juce::String (q.kick, 2) << " s" << juce::String (q.snare, 2) << " h" << juce::String (q.hat, 2) << "\n"; } return 0; }
    if (a[1] == "notes") { const auto c = load (a[2]); Transcriber::Options o; o.mono = a.contains ("mono"); o.loop = a.contains ("loop"); for (auto& n : Transcriber::transcribe (c.audio, c.sr, o)) std::cout << juce::String (n.start, 3) << " " << juce::String (n.end, 3) << " " << n.pitch << " " << juce::String (n.velocity, 2) << "\n"; return 0; }
    if (a[1] == "sculpt")      // sculpt in.wav out.wav key=value ...
    {
        const auto c = load (a[2]); SculptParams p; bool low = false; for (int i = 4; i < a.size(); ++i) { const auto k = a[i].upToFirstOccurrenceOf ("=", false, false); const float v = a[i].fromFirstOccurrenceOf ("=", false, false).getFloatValue();
            if (k == "rebuild") p.rebuild = v; if (k == "wave") p.wave = (int) v; if (k == "char") p.character = v; if (k == "oct") p.octave = (int) v; if (k == "uni") p.unison = v; if (k == "sub") p.sub = v; if (k == "bright") p.bright = v; if (k == "body") p.body = v; if (k == "noise") p.noise = v; if (k == "attack") p.attack = v; if (k == "smear") p.smear = v; if (k == "low") low = v > 0; }
        Transcriber::Options o; o.loop = true; o.mono = low; auto t = juce::Time::getMillisecondCounterHiRes(); const auto n = p.needsNotes() && ! a.contains ("glide") ? Transcriber::transcribe (c.audio, c.sr, o) : std::vector<Note>(); const auto t2 = juce::Time::getMillisecondCounterHiRes();
        Buffer y; if (a.contains ("glide")) { const auto g = trackGlide (c.audio, c.sr, true); std::cout << "sicher " << g.sure << ", Übergänge " << g.glides << "\n"; if (a.contains ("-v")) for (size_t i = 0; i < g.f0.size(); i += 8) std::cout << juce::String (i * g.hop, 2) << ":" << juce::String (69 + 12 * std::log2 (g.f0[i] / 440), 1) << " "; std::vector<double> st; for (auto& h : findHits (toMono (c.audio), c.sr)) st.push_back (h.time); if (! sculptGlide (c.audio, c.sr, p, true, st, y)) { std::cout << "nicht einstimmig\n"; return 1; } } else y = sculpt (c.audio, c.sr, n, p, true, low); std::cout << "Noten " << n.size() << " in " << juce::String (t2 - t, 0) << " ms, Klang " << juce::String (juce::Time::getMillisecondCounterHiRes() - t2, 0) << " ms, Spitze " << juce::String (y.getMagnitude (0, y.getNumSamples()), 2) << "\n"; save (a[3], y, c.sr); return 0;
    }
    return 1;
}
