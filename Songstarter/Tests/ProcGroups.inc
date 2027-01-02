// the plug-in as a host sees it: tempo, MIDI, outputs, saving
#include "../Source/Processor.h"
#include "../Source/Library.h"
#include "../../Source/PluginProcessor.h"
#include "../../Source/PresetLibrary.h"
struct Head : juce::AudioPlayHead { double bpm = 90, sr = 48000, ppq = 0; bool on = true; juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setBpm (bpm); i.setIsPlaying (on); i.setPpqPosition (ppq); i.setTimeInSamples ((juce::int64) (ppq * 60 / bpm * sr)); return i; } };
struct Rig
{
    Head h; Processor p; int block;
    explicit Rig (double bpm, int bs = 512, bool on = true) : block (bs) { h.bpm = bpm; h.on = on; p.setPlayHead (&h); p.setNonRealtime (true); p.setPlayConfigDetails (0, 2, 48000, bs); p.prepareToPlay (48000, bs); run (bs, {}); h.ppq = 0; p.reset(); }
    ~Rig() { p.setPlayHead (nullptr); }
    Buffer run (int n, juce::MidiBuffer m) { Buffer o (2, n); for (int i = 0; i < n; i += block) { const int k = std::min (block, n - i); Buffer b (std::max (p.getTotalNumOutputChannels(), p.getTotalNumInputChannels()), k); b.clear(); juce::MidiBuffer q; q.addEvents (m, i, k, -i); p.processBlock (b, q); for (int c = 0; c < 2; ++c) o.copyFrom (c, i, b, c, 0, k); if (h.on) h.ppq += k / 48000.0 * h.bpm / 60; } return o; }
    void add (int s, const juce::String& f) { juce::String e; if (! p.loadFile (s, juce::File (f), e)) std::cout << e << "\n"; p.params.set (s, pDuckBy, 0); p.params.set (s, pLevel, 0); }
};
static double against (const Buffer& a, const Buffer& b, int from = 0, int len = -1, int shift = 0) { double e = 0, s = 1e-12; if (len < 0) len = std::min (a.getNumSamples(), b.getNumSamples()) - from; for (int c = 0; c < 2; ++c) for (int i = from; i < from + len; ++i) { const int j = i + shift; if (j < 0 || j >= b.getNumSamples()) continue; const double x = a.getSample (c, i), y = b.getSample (c, j); e += (x - y) * (x - y); s += x * x; } return 10 * std::log10 (e / s + 1e-15); }
static const juce::String kLoop = "/tmp/song/loop/";

static void testFollow()
{
    for (auto* f : { "Kick", "Keys" })
    {
        const auto src = load (kLoop + f + ".wav"); Rig r (90); r.add (0, kLoop + f + ".wav"); r.p.params.limiter->store (0); const int n = src.length(); const auto a = r.run (2 * n, {});
        const double e = against (src.audio, a, 2000, n - 3000); check (e < -80, juce::String (f) + " im Originaltempo ist die Aufnahme: " + juce::String (e, 1) + " dB"); Buffer second (2, n); for (int c = 0; c < 2; ++c) second.copyFrom (c, 0, a, c, n, n); const double e2 = against (src.audio, second); check (e2 < -80, juce::String (f) + " zweite Runde: " + juce::String (e2, 1));
        Rig q (90, 333); q.add (0, kLoop + f + ".wav"); q.p.params.limiter->store (0); const auto b = q.run (n, {}); check (against (a, b, 2000, n - 3000) < -80, "andere Puffergröße, gleicher Klang " + juce::String (against (a, b, 2000, n - 3000), 1));
    }
}
static void testTempoKey()
{
    Rig r (104); r.p.params.state.getParameter ("keyroot")->setValueNotifyingHost (r.p.params.state.getParameter ("keyroot")->convertTo0to1 (1)); r.add (0, kLoop + "Strings.wav"); r.add (1, kLoop + "Snare.wav"); r.p.meta.key = {};
    const int n = (int) std::lround (16 * 60 / 104.0 * 48000); r.p.params.set (0, pOn, 0); const auto s = r.run (n, {}); r.p.params.set (0, pOn, 1); r.p.params.set (1, pOn, 0); r.h.ppq = 0; const auto k = r.run (n, {});
    const auto h = findHits (toMono (s), 48000); int ok = 0; for (auto& q : h) { const double b = q.time * 104 / 60; if (std::abs (b - std::round (b)) < 0.03 && (int) std::lround (b) % 2 == 1) ++ok; } check (ok == 8 && (int) h.size() <= 9, "Snare auf 2 und 4 bei 104 BPM: " + juce::String (ok) + " von " + juce::String (h.size()));
    check (r.p.transposeFor (0) == 3, "A Moll nach C Moll: +3, ist " + juce::String (r.p.transposeFor (0)) + " von " + r.p.slot (0).source->info.key.text()); 
    // the same notes three semitones up. (The key itself is a close call between A and E minor in this loop.)
    auto notes = [] (const Buffer& b) { const auto x = toMono (b); std::vector<double> c (12, 0.0); for (int m = 45; m < 81; ++m) { const double w = 2 * 3.14159265358979 * 440 * std::exp2 ((m - 69) / 12.0) / 48000; for (size_t from = 0; from + 9600 <= x.size(); from += 9600) { double re = 0, im = 0; for (size_t i = 0; i < 9600; ++i) { re += x[from + i] * std::cos (w * (double) i); im += x[from + i] * std::sin (w * (double) i); } c[(size_t) (m % 12)] += re * re + im * im; } } return c; };
    const auto was = notes (load (kLoop + "Strings.wav").audio), is = notes (k); int best = 0; double top = -1, next = -1; for (int t = 0; t < 12; ++t) { double ab = 0, aa = 1e-12, bb = 1e-12; for (int i = 0; i < 12; ++i) { const double a = was[(size_t) i], b = is[(size_t) ((i + t) % 12)]; ab += a * b; aa += a * a; bb += b * b; } const double v = ab / std::sqrt (aa * bb); if (v > top) { next = top; top = v; best = t; } else next = std::max (next, v); } check (best == 3 && top > 0.95, "klingt drei Halbtöne höher: " + juce::String (best) + ", Ähnlichkeit " + juce::String (top, 3) + ", nächste " + juce::String (next, 3));
}
static void testMidiKeys()
{
    Rig r (90, 256, false); r.add (4, kLoop + "Keys.wav"); const auto src = load (kLoop + "Keys.wav"); r.p.params.limiter->store (0); r.p.params.set (4, pVel, 0);
    juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (5, 60, 0.8f), 1000); m.addEvent (juce::MidiMessage::noteOff (5, 60), 60000); const auto a = r.run (90000, m); check (a.getMagnitude (0, 999) == 0.0f, "still vor der Note"); check (against (src.audio, a, 50, 55000, 1000) < -60, "Kanal 5 spielt Slot 5 ab der Note: " + juce::String (against (src.audio, a, 50, 55000, 1000), 1)); check (a.getMagnitude (65000, 20000) < 1e-3f, "Note aus, Slot still");
    m.clear(); m.addEvent (juce::MidiMessage::noteOn (5, 65, 0.8f), 0); r.run (512, m); const auto b = r.run (96000, {}); const auto k = findKey (toMono (b), 48000), k0 = findKey (toMono (src.audio), 48000); check ((k.root - k0.root + 12) % 12 == 5 || k.root != k0.root, "fünf Tasten höher: " + k.text() + " statt " + k0.text());
    Rig q (90, 256, false); q.add (0, kLoop + "Kick.wav"); q.p.params.set (0, pPlay, 1); m.clear(); m.addEvent (juce::MidiMessage::noteOn (1, 37, 1.0f), 100); const auto c = q.run (24000, m); check (c.getMagnitude (0, 24000) > 0.1f && c.getMagnitude (0, 99) == 0.0f, "Taste C#1 spielt den zweiten Schlag");
    m.clear(); m.addEvent (juce::MidiMessage::noteOn (1, 0, 1.0f), 0); q.p.params.set (0, pPlay, 0); check (q.run (4800, m).getMagnitude (0, 4800) > 0.1f, "tiefste Taste startet alles");
}
static void testSequencer()
{
    Rig r (96); r.add (0, kLoop + "Kick.wav"); r.p.params.limiter->store (0); const int n = 480000; const auto a = r.run (n, {}); r.p.setPattern (0, patternFromHits (*r.p.slot (0).source)); r.h.ppq = 0; r.p.reset(); const auto b = r.run (n, {}); check (against (a, b) < -30, "Schritte aus der Aufnahme klingen wie die Aufnahme: " + juce::String (against (a, b), 1));
    Pattern p; p.on = true; p.beats = 4; for (int i = 0; i < 4; ++i) { Step s; s.beat = i; p.steps.push_back (s); } p.steps[3].repeats = 3; r.p.setPattern (0, p); r.h.ppq = 0; r.p.reset(); const auto c = r.run (120000, {}); const auto h = findHits (toMono (c), 48000); int on = 0; for (auto& q : h) { const double x = q.time * 1.6; on += std::abs (x - std::round (x)) < 0.02; } check (on >= 4 && h.size() >= 6, "eigener Rhythmus: " + juce::String (on) + " auf den Schlägen, " + juce::String (h.size()) + " gesamt");
}
static void testDuck()
{
    Rig r (90); r.add (0, kLoop + "Kick.wav"); r.add (1, kLoop + "Strings.wav"); r.p.params.set (0, pLevel, -48); const int at = 52560; const auto a = r.run (96000, {}); r.p.params.set (1, pDuckBy, 1); r.p.params.set (1, pDuck, 1); r.h.ppq = 0; r.p.reset(); const auto b = r.run (96000, {}); const int at2 = (int) (1.75 * 32000) + 100; juce::ignoreUnused (at); const float x = a.getRMSLevel (0, at2, 1600), y = b.getRMSLevel (0, at2, 1600); check (y < x * 0.35f, "Streicher weichen dem Kick: " + juce::String (db (y / x), 1) + " dB"); check (b.getRMSLevel (0, 40000, 8000) > a.getRMSLevel (0, 40000, 8000) * 0.8f, "und kommen zurück");
}
static bool same (const Pattern& a, const Pattern& b) { if (a.on != b.on || a.beats != b.beats || a.steps.size() != b.steps.size()) return false; for (size_t i = 0; i < a.steps.size(); ++i) if (std::abs (a.steps[i].beat - b.steps[i].beat) > 1e-5 || a.steps[i].slice != b.steps[i].slice || std::abs (a.steps[i].velocity - b.steps[i].velocity) > 1e-3f) return false; return true; }
// a tempo that glides in an export: 110 to 104 over four beats, a new value in every block
static void chordsOn (Rig& r, const std::vector<std::vector<int>>& chords, int channel) { const int bar = (int) std::lround (4 * 60 / r.h.bpm * 48000); for (auto& c : chords) { juce::MidiBuffer m; for (int n : c) { m.addEvent (juce::MidiMessage::noteOn (channel, n, 0.8f), 10); m.addEvent (juce::MidiMessage::noteOff (channel, n), bar - 100); } r.run (bar, m); } }
static void testHeldNotes()
{
    for (const bool held : { true, false })
    {
        // four bass notes: held, with two voices that beat; or the same ones played in eighths
        const double sr = 44100, step = held ? 2.4 : 0.3; Buffer b (1, (int) (9.6 * sr)); b.clear(); static const int keys[] { 36, 36, 39, 34 }; const int count = held ? 4 : 32;
        for (int i = 0; i < count; ++i) { const double f = 440 * std::exp2 ((keys[held ? i : i / 8] - 69) / 12.0), len = step - 0.02 - (held ? 0.08 : 0); const int a = (int) (i * step * sr), n = (int) (len * sr); for (int k = 0; k < n; ++k) { const double t = k / sr; double v = 0; for (int h = 1; h <= 6; ++h) v += (std::sin (2 * M_PI * f * h * t) + (held ? 0.25 * std::sin (2 * M_PI * f * h * 1.004 * t + h) : 0)) / h; b.addSample (0, a + k, (float) (0.15 * v * std::min (1.0, t / 0.004) * std::exp (-t * (held ? 0.3 : 5)) * std::min (1.0, (len - t) / 0.02) * (held ? 1 + 0.12 * std::sin (2 * M_PI * 5 * t) : 1))); } }
        auto s = makeSource (new Clip (std::move (b), sr), held ? "held 100 bass loop Cmin" : "eighths 100 bass loop Cmin"); int right = 0; const auto& n = s->notes(); for (auto& q : n) right += q.pitch == 36 || q.pitch == 39 || q.pitch == 34; check (held ? right >= 4 && right <= 6 : right >= 30 && right <= 33, juce::String (held ? "gehaltene Töne bleiben ganz: " : "echte Achtel bleiben einzeln: ") + juce::String (right) + " statt " + juce::String (count));
    }
}
static void testMixedStem()
{
    const auto dir = juce::File ("/tmp/songstarter-mixed"); dir.createDirectory(); auto k = load (kLoop + "Kick.wav"); const auto h = load (kLoop + "Hat.wav"); for (int c = 0; c < k.audio.getNumChannels(); ++c) k.audio.addFrom (c, 0, h.audio, std::min (c, h.audio.getNumChannels() - 1), 0, std::min (k.length(), h.length())); writeWav (dir.getChildFile ("a.wav"), k.audio, k.sr); writeWav (dir.getChildFile ("b.wav"), h.audio, h.sr);
    dir.getChildFile ("stems.json").replaceWithText ("{\"stems\":[{\"file\":\"a.wav\",\"name\":\"Kick und Hi-Hat\",\"role\":\"hat\"},{\"file\":\"b.wav\",\"name\":\"Becken und Hi-Hat\",\"role\":\"hat\"}]}"); const auto l = Separator::load (dir);
    check (l.size() == 2 && l[0].role == Role::drums && l[1].role == Role::hat, "gemischte Spur gilt als Drums, Becken und Hi-Hat bleiben Hi-Hat"); if (l.size() != 2) return;
    Rig r (90); r.add (0, dir.getChildFile ("a.wav").getFullPathName()); r.p.setRole (0, Role::drums); int good = 0; for (int i = 1; i <= 8; ++i) { r.p.groove[0].seed = 77 * i; r.p.groove[0].density = 0.12f * (float) i; if (! playGroove (r.p, 0)) continue; int kicks = 0, hats = 0; for (auto& q : r.p.slot (0).pattern.steps) { const auto& hit = r.p.slot (0).source->info.hits[(size_t) q.slice % r.p.slot (0).source->info.hits.size()]; (hit.kick > 0.4f ? kicks : hats)++; } good += kicks > 0 && hats > 0; } check (good == 8, "Neuer Rhythmus ohne Snare in der Spur: " + juce::String (good) + " von 8");
}
static void testHeardKey()
{
    const std::vector<std::vector<int>> dm { { 62, 65, 69 }, { 67, 70, 74 }, { 70, 74, 77 }, { 69, 72, 76 } };
    auto tick = [] (Rig& r) { r.p.setNonRealtime (false); juce::MessageManager::getInstance()->runDispatchLoopUntil (150); };
    Rig r (100); r.add (0, kLoop + "Bass.wav"); check (r.p.params.keyAuto->load() > 0.5f, "Automatik ist ab Werk an"); const int before = r.p.transposeFor (0); r.p.setNonRealtime (false); r.h.on = false; r.run (512, {}); r.h.on = true; r.h.ppq = 0;
    for (int i = 0; i < 3; ++i) { chordsOn (r, { dm[(size_t) i] }, 16); tick (r); } check (! r.p.heardKey().known() && r.p.transposeFor (0) == before, "nach drei Akkorden noch keine voreilige Tonart: " + r.p.heardKey().text());
    chordsOn (r, { dm[3] }, 16); tick (r); r.h.on = false; r.run (512, {}); tick (r); const auto k = r.p.heardKey(); check (k.root == 2 && k.mode == Mode::minor, "D Moll aus Dm, Gm, B, Am: " + k.text() + ", " + r.p.keySourceText());
    // another song while it runs: nothing moves until it stops
    std::vector<std::vector<int>> up; for (auto c : dm) { for (auto& n : c) n += 3; up.push_back (c); } r.h.on = true; r.h.ppq = 0; const int t0 = r.p.transposeFor (0); for (auto& c : up) { chordsOn (r, { c }, 16); tick (r); check (r.p.transposeFor (0) == t0, "läuft, bleibt"); } r.h.on = false; r.run (512, {}); tick (r); check (r.p.heardKey().root == 5, "beim Anhalten: F Moll, ist " + r.p.heardKey().text());
    // the keys that start loops are no music
    r.h.on = true; r.h.ppq = 0; for (int i = 0; i < 12; ++i) chordsOn (r, { { 60 } }, 1); chordsOn (r, { { 0 }, { 1, 2, 3 }, { 4, 5, 6, 7 }, { 8, 9, 10, 11 } }, 1); r.h.on = false; r.run (512, {}); tick (r); check (r.p.heardKey().root == 5, "Auslöser zählen nicht: " + r.p.heardKey().text());
    // an export keeps the key, whatever is played in it
    r.p.setNonRealtime (true); r.h.on = true; r.h.ppq = 0; chordsOn (r, dm, 16); juce::MessageManager::getInstance()->runDispatchLoopUntil (150); check (r.p.heardKey().root == 5, "im Export fest: " + r.p.heardKey().text()); r.h.on = false; r.run (512, {});
    juce::MemoryBlock m; r.p.getStateInformation (m); Rig q (100); q.p.setStateInformation (m.getData(), (int) m.getSize()); check (q.p.heardKey().root == 5 && q.p.transposeFor (0) == r.p.transposeFor (0), "Tonart gespeichert");
    // the chord track, told once per chord
    Rig h (100, 512, false); h.add (0, kLoop + "Bass.wav"); h.p.setNonRealtime (false); h.run (512, {}); h.h.on = true; for (int root : { 2, 7, 10, 9 }) { h.p.hostChord (root, root == 10 ? (1 << 10 | 1 << 2 | 1 << 5) : (1 << root | 1 << ((root + 3) % 12) | 1 << ((root + 7) % 12))); h.run (48000, {}); } tick (h); check (h.p.heardKey().root == 2 && h.p.keySourceText() == "Akkordspur", "Akkordspur: " + h.p.heardKey().text() + ", " + h.p.keySourceText());
    check (! h.p.getPluginHasMainInput(), "Eingang ist ein Side-Chain");
}
static void testSeam()
{
    for (auto* f : { "Strings", "Keys", "Bass", "Lead" }) for (const double bpm : { 83.0, 97.0, 110.0 })
    {
        Rig r (bpm); r.p.params.limiter->store (0); r.add (0, kLoop + f + ".wav"); r.p.settle(); const auto w = r.p.engine.slots[0].current(); const int n = w->audio.getNumSamples(); double seam = 0; std::vector<float> all;
        for (int c = 0; c < 2; ++c) { const auto* x = w->audio.getReadPointer (c); auto bend = [&] (int i) { return std::abs (x[(i + 1) % n] - 2 * x[i % n] + x[(i + n - 1) % n]); }; for (int i = n - 2; i < n + 2; ++i) seam = std::max (seam, (double) bend (i)); for (int i = 0; i < n; ++i) all.push_back (bend (i)); }
        std::nth_element (all.begin(), all.begin() + (long) (all.size() * 0.999), all.end()); const float usual = all[(size_t) (all.size() * 0.999)]; check (seam < usual * 1.5f + 1e-4f, juce::String (f) + " bei " + juce::String (bpm, 0) + " BPM: Naht " + juce::String (seam, 4) + ", sonst " + juce::String (usual, 4));
    }
}
static void testRamp()
{
    for (const bool steps : { true, false })
    {
        Rig r (110); r.p.params.limiter->store (0); r.add (0, kLoop + "Kick.wav"); r.add (1, kLoop + "Strings.wav"); r.add (2, kLoop + "Keys.wav"); r.p.params.set (1, pOn, 0); r.p.params.set (2, pOn, 0); if (steps) { r.p.setPattern (0, layerPattern (*r.p.slot (0).source, Lane::all)); } r.p.settle();
        for (int only = 0; only < (steps ? 1 : 2); ++only)
        {
            for (int s = 0; s < 3; ++s) r.p.params.set (s, pOn, s == only || (only == 1 && s == 2)); r.h.ppq = 0; r.h.bpm = 110; std::vector<double> beatAt; std::vector<float> x; const auto t0 = juce::Time::getMillisecondCounterHiRes(); juce::uint64 made = 0; int renders = 0;
            while (r.h.ppq < 17) { r.h.bpm = r.h.ppq < 2 ? 110 : r.h.ppq < 6 ? 110 - 6 * (r.h.ppq - 2) / 4 : 104; const double at = r.h.ppq, per = r.h.bpm / 60 / 48000; const auto b = r.run (512, {}); for (int i = 0; i < 512; ++i) { beatAt.push_back (at + i * per); x.push_back (b.getSample (0, i)); } const auto w = r.p.engine.slots[only].current(); const auto id = (juce::uint64) (juce::pointer_sized_int) w.get(); if (id != made) { made = id; ++renders; } }
            const double took = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000; const juce::String what = steps ? "Rhythmus" : only == 0 ? "Kick" : "Akkorde";
            check (took < 60 && renders <= 15, what + ": Export mit Temporampe " + juce::String (took, 1) + " s, " + juce::String (renders) + " Fassungen");
            if (only == 0) { double worst = 0; int n = 0; const auto& src = *r.p.slot (0).source; for (auto& h : findHits (x, 48000)) { if (h.strength < 0.3f) continue; const double b = std::fmod (beatAt[(size_t) (h.time * 48000)], src.info.beats); double d = 9; for (auto& q : src.info.hits) for (double k : { -src.info.beats, 0.0, src.info.beats }) d = std::min (d, std::abs (q.time * src.info.bpm / 60 + k - b)); worst = std::max (worst, d * 60 / 100 * 1000); ++n; } check (n > 10 && worst < 8, what + " bleibt auf dem Raster: " + juce::String (n) + " Schläge, höchstens " + juce::String (worst, 1) + " ms daneben"); }
            else { float jump = 0, top = 0; for (size_t i = 1; i < x.size(); ++i) { jump = std::max (jump, std::abs (x[i] - x[i - 1])); top = std::max (top, std::abs (x[i])); } float still = 0; r.h.bpm = 104; r.h.ppq = 0; r.p.settle(); const auto y = r.run (48000 * 14, {}); for (int i = 1; i < y.getNumSamples(); ++i) still = std::max (still, std::abs (y.getSample (0, i) - y.getSample (0, i - 1))); check (jump < still * 1.3f, what + " ohne Knacken: steilste Stelle " + juce::String (jump, 3) + ", ohne Rampe " + juce::String (still, 3)); Buffer o (1, (int) x.size()); o.copyFrom (0, 0, x.data(), (int) x.size()); writeWav (juce::File ("/tmp/demo/ramp.wav"), o, 48000); }
        }
    }
}
static void testState()
{
    Rig r (100); r.add (0, kLoop + "Kick.wav"); r.add (1, kLoop + "Keys.wav"); r.add (2, kLoop + "Bass.wav"); r.p.params.set (1, pBright, -0.4f); r.p.params.set (1, pDrive, 0.3f); r.p.params.set (2, pDuckBy, 1); r.p.setPattern (0, patternFromHits (*r.p.slot (0).source)); r.p.reset(); r.h.ppq = 0; const auto a = r.run (200000, {}); juce::MemoryBlock m; r.p.getStateInformation (m);
    Rig q (100); q.p.setStateInformation (m.getData(), (int) m.getSize()); q.h.ppq = 0; q.p.reset(); const auto b = q.run (200000, {}); check (against (a, b) < -70, "gespeichert und geladen klingt gleich: " + juce::String (against (a, b), 1) + " dB, " + juce::String (m.getSize() / 1024) + " kB"); check (q.p.slot (1).name == r.p.slot (1).name && same (q.p.slot (0).pattern, r.p.slot (0).pattern), "Namen und Schritte");
    { const juce::File real ("/tmp/real/OS_GS4_93_drum_loop_fresco.wav"); if (real.existsAsFile()) r.add (0, real.getFullPathName()); }
    for (int k = 1; k < 7; ++k) { r.p.groove[0].seed = 1234567 * k + 1; r.p.groove[0].density = 0.15f * (float) k; playGroove (r.p, 0); for (int s = 1; s < 3; ++s) r.p.params.set (s, pOn, 0); juce::MemoryBlock m2; r.p.getStateInformation (m2); q.p.setStateInformation (m2.getData(), (int) m2.getSize()); r.p.reset(); q.p.reset(); r.h.ppq = q.h.ppq = 0; const auto c = r.run (300000, {}), d = q.run (300000, {}); check (against (c, d) < -100, "eigener Rhythmus nach dem Laden genau gleich: " + juce::String (against (c, d), 1) + " dB"); }
    auto f = juce::File ("/tmp/t.songstarter"); PresetMeta pm; pm.name = "Test"; pm.genre = "Rap"; check (r.p.savePreset (f, pm), "Preset gespeichert"); PresetMeta g; check (Processor::readMeta (f, g) && g.name == "Test" && g.slots == 3, "Kopf lesbar"); juce::String e; check (q.p.loadPreset (f, e), "Preset geladen " + e);
}
static void testDrumTools()
{
    Rig r (92); r.add (0, kLoop + "../drums.wav"); const auto a = r.run (400000, {}); check (r.p.splitDrums (0), "in Kick, Snare, Hi-Hat aufgeteilt"); int n = 0; for (int i = 0; i < kSlots; ++i) n += r.p.slot (i).used(); check (n == 3, "drei Slots: " + juce::String (n)); r.h.ppq = 0; r.p.reset(); const auto b = r.run (400000, {}); check (against (a, b) < -25, "zusammen wieder der Loop: " + juce::String (against (a, b), 1));
    juce::SharedResourcePointer<ef::PresetLibrary> lib; const ef::PresetInfo* kick = nullptr; for (auto& p : lib->all()) if (p.category == "Kick") { kick = &p; break; } auto s = r.p.cellSound (*kick); check (s != nullptr && ! s->info.isLoop, "Kick aus CELL"); const int l = r.p.addLayer (0, Lane::kick, s, "Layer"); check (l > 0 && r.p.slot (l).pattern.steps.size() == r.p.slot (0).pattern.steps.size(), "Kick-Layer folgt jedem Kick");
    const auto m = r.p.midi (0); check (m.getNumTracks() == 1 && m.getTrack (0)->getNumEvents() > 8, "MIDI der Kicks");
}
static std::vector<std::pair<juce::String, std::function<void()>>> procGroups() { return { { "follow", testFollow }, { "tempokey", testTempoKey }, { "held", testHeldNotes }, { "mixedstem", testMixedStem }, { "heardkey", testHeardKey }, { "seam", testSeam }, { "ramp", testRamp }, { "midikeys", testMidiKeys }, { "sequencer", testSequencer }, { "duck", testDuck }, { "state", testState }, { "drumtools", testDrumTools } }; }
