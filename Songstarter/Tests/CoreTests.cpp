// Headless tests of the Songstarter core.  CoreTests [group ...]
//   CoreTests run <command> ...   tools for listening and comparing, see below
#include "../Source/Core/Glide.h"
#include "../Source/Core/Transcriber.h"
#include "../Source/Core/Analysis.h"
#include "../Source/Core/Stretch.h"
#include "../Source/Core/Sculptor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>

using namespace st;
static int failed = 0, passed = 0;
static void check (bool ok, const juce::String& what) { (ok ? passed : failed)++; if (! ok) std::cout << "  FEHLER: " << what << "\n"; }

static Clip load (const juce::String& path)
{
    juce::AudioFormatManager m; m.registerBasicFormats(); std::unique_ptr<juce::AudioFormatReader> r (m.createReaderFor (juce::File::getCurrentWorkingDirectory().getChildFile (path)));
    if (r == nullptr) { std::cout << "kann nicht lesen: " << path << "\n"; std::exit (2); } Buffer b ((int) r->numChannels, (int) r->lengthInSamples); r->read (&b, 0, b.getNumSamples(), 0, true, true); return { std::move (b), r->sampleRate, path };
}
static void save (const juce::String& path, const Buffer& b, double sr) { auto f = juce::File::getCurrentWorkingDirectory().getChildFile (path); f.deleteFile(); juce::WavAudioFormat w; std::unique_ptr<juce::AudioFormatWriter> o (w.createWriterFor (new juce::FileOutputStream (f), sr, (unsigned) b.getNumChannels(), 24, {}, 0)); o->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }

static Buffer sine (double hz, double sr, double secs, float a = 0.5f) { Buffer b (1, (int) (sr * secs)); for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, a * (float) std::sin (2 * juce::MathConstants<double>::pi * hz * i / sr)); return b; }
static double pitchOf (const Buffer& b, double sr, int from, int len) { Stft s (14, 4); std::vector<float> x (b.getReadPointer (0, from), b.getReadPointer (0, from) + len); std::vector<std::complex<float>> c ((size_t) s.bins); s.forward (x.data(), len, s.frameAt (len / 2), c.data()); int k = 1; for (int i = 2; i < s.bins - 1; ++i) if (std::abs (c[(size_t) i]) > std::abs (c[(size_t) k])) k = i; const double p = std::log (std::abs (c[(size_t) k - 1])), q = std::log (std::abs (c[(size_t) k])), r = std::log (std::abs (c[(size_t) k + 1])); return (k + 0.5 * (p - r) / (p - 2 * q + r)) * sr / s.size; }
// a small drum loop: kick, snare and hi-hat on a grid, with known places
struct Drums { Buffer b; std::vector<double> kick, snare, hat; };
static Drums drums (double bpm, int bars, double sr)
{
    Drums d; const double g = 15.0 / bpm; d.b.setSize (2, (int) std::lround (bars * 16 * g * sr)); d.b.clear(); juce::Random r (5); const int n = d.b.getNumSamples();
    auto hit = [&] (double t, double len, auto f) { const int s = (int) std::lround (t * sr); for (int i = 0; i < len * sr; ++i) { const float v = f (i / sr); for (int c = 0; c < 2; ++c) d.b.addSample (c, (s + i) % n, v); } };
    for (int q = 0; q < bars * 16; ++q)
    {
        const int p = q % 16; const double t = q * g;
        if (p == 0 || p == 7 || p == 10) { d.kick.push_back (t); hit (t, 0.25, [] (double u) { return 0.8f * (float) (std::sin (2 * 3.14159 * (48 * u + 7 * (1 - std::exp (-u * 40)))) * std::exp (-u * 14)); }); }
        if (p == 4 || p == 12) { d.snare.push_back (t); hit (t, 0.2, [&r] (double u) { return (float) ((0.35 * std::sin (2 * 3.14159 * 190 * u) + 0.45 * (r.nextFloat() * 2 - 1)) * std::exp (-u * 22)); }); }
        if (p % 2 == 0) { float last = 0; d.hat.push_back (t); hit (t, 0.05, [&] (double u) { const float w = r.nextFloat() * 2 - 1, v = w - last; last = w; return 0.13f * v * (float) std::exp (-u * 90); }); }
    }
    return d;
}

#include "CoreGroups.inc"
#include "ProcGroups.inc"
#include "../Source/Ui/Editor.h"
#include "UiGroup.inc"

static void testGlide()
{
    // a bass that slides: one note, a glide of an octave, the next note
    const int n = 96000; Buffer b (2, n); double ph = 0; for (int i = 0; i < n; ++i) { const double t = i / 48000.0, semi = t < 0.8 ? 0 : t < 0.92 ? (t - 0.8) / 0.12 * 12 : t < 1.7 ? 12 : t < 1.8 ? 12 - (t - 1.7) / 0.1 * 12 : 0; ph += 48.0 * std::exp2 (semi / 12) / 48000; double v = 0; for (int h = 1; h <= 12; ++h) v += std::sin (6.283185307 * h * ph) / h; for (int c = 0; c < 2; ++c) b.setSample (c, i, (float) (v * 0.3)); }
    const auto g = trackGlide (b, 48000, false); check (g.sure > 0.9f && g.glides == 2, "zwei Übergänge gefunden: " + juce::String (g.glides) + ", sicher " + juce::String (g.sure, 2)); SculptParams p; p.rebuild = 1; p.character = 1; p.noise = -1; Buffer o; check (sculptGlide (b, 48000, p, false, {}, o), "eine Stimme");
    check (against (b, o) < -28, "nachgespielt ohne das Original klingt es gleich: " + juce::String (against (b, o), 1)); p.noise = 0; sculptGlide (b, 48000, p, false, {}, o); check (against (b, o) < -60, "mit Geräuschanteil ist es die Aufnahme: " + juce::String (against (b, o), 1));
    p.wave = 0; p.character = 0; p.noise = -1; sculptGlide (b, 48000, p, false, {}, o); const auto g2 = trackGlide (o, 48000, false); float worst = 0; for (size_t i = 20; i + 20 < g2.f0.size(); ++i) worst = std::max (worst, std::abs (12 * std::log2 (g2.f0[i] / g.f0[i]))); check (worst < 1, "auch ein Sinus gleitet mit: " + juce::String (worst, 2) + " HT");
}
static void testRhythm()
{
    Rig r (92); r.add (0, kLoop + "../drums.wav"); const auto& src = *r.p.slot (0).source; const auto old = patternFromHits (src); juce::Random d (4711); int changed = 0, fits = 0; for (int i = 0; i < (int) rhythmStyles().size(); ++i) { if (! rhythmFits (src, Role::drums, i)) continue; ++fits; const auto p = newRhythm (src, Role::drums, i, 0.7f, d); changed += ! (p == old); for (auto& s : p.steps) if (s.beat < 0 || s.beat >= p.beats || s.slice < 0 || s.slice >= (int) src.info.hits.size()) { check (false, "Schritt außerhalb"); break; } }
    check (fits >= 11 && changed >= fits - 1, "Rhythmus-Arten " + juce::String (fits) + ", geändert " + juce::String (changed)); std::vector<Pattern> seen; for (int i = 0; i < 12; ++i) { varyRhythm (r.p, 0, -1, 0.7f, d); bool is = false; for (auto& q : seen) is = is || q == r.p.slot (0).pattern; if (! is) seen.push_back (r.p.slot (0).pattern); } check (seen.size() >= 9, "jeder Klick anders: " + juce::String (seen.size()) + " von 12");
    // the density changes the number of strokes, not the idea
    { size_t last = 0; bool rising = true; juce::String n; for (float x : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f }) { Groove g; g.seed = 4711; g.density = x; const auto p = grooveOf (src, Role::drums, g); size_t loud = 0; for (auto& s : p.steps) loud += s.over || src.info.hits[(size_t) s.slice].kick > 0.4f || src.info.hits[(size_t) s.slice].snare > 0.4f; rising = rising && loud >= last; last = loud; n << (int) loud << " "; } check (rising && last > 0, "Dichte steigt: " + n); Groove g; g.seed = 99; g.density = 0.5f; g.lanes = 4; const auto p = grooveOf (src, Role::drums, g); int kicks = 0, was = 0; for (auto& s : p.steps) kicks += src.info.hits[(size_t) s.slice].kick > 0.4f && ! s.over; for (auto& s : old.steps) was += src.info.hits[(size_t) s.slice].kick > 0.4f; check (kicks == was, "gesperrte Kick bleibt: " + juce::String (kicks) + " von " + juce::String (was)); }
    const auto a = r.run (200000, {}); check (a.getMagnitude (0, 200000) > 0.1f && a.getMagnitude (0, 200000) <= 1.0f, "klingt"); juce::MemoryBlock m; r.p.getStateInformation (m); Rig q (92); q.p.setStateInformation (m.getData(), (int) m.getSize()); int over = 0; for (size_t i = 0; i < q.p.slot (0).pattern.steps.size(); ++i) over += q.p.slot (0).pattern.steps[i].over == r.p.slot (0).pattern.steps[i].over; check (over == (int) r.p.slot (0).pattern.steps.size(), "gespeichert");
    Pattern mine; mine.on = true; mine.steps.push_back ({}); r.p.setPattern (0, mine); for (int i = 0; i < 6; ++i) vary (r.p, 0, 1, d); check (r.p.slot (0).pattern == mine, "ein eigener Rhythmus bleibt beim Variieren");
    // several notes at once stay the recording: no oscillators, no moved resonances, no smearing
    r.add (1, kLoop + "Strings.wav"); for (auto role : { Role::chords, Role::pad, Role::piano, Role::guitar, Role::vocal, Role::other }) { r.p.setRole (1, role); bool clean = true; for (int i = 0; i < 30; ++i) { vary (r.p, 1, 1, d); clean = clean && r.p.params.spec (1).sculpt.neutral(); } check (clean, "Akkorde bleiben die Aufnahme: " + roleName (role)); }
}
// a hi-hat track whose strokes are cut by the next one: no holes in a new rhythm
static void testRing()
{
    const double sr = 48000; const int step = 9000; Buffer b (2, step * 32); b.clear(); juce::Random d (5); auto stroke = [&] (Buffer& to, int at, int n, float g) { for (int i = 0; i < n && at + i < to.getNumSamples(); ++i) { const float x = g * (d.nextFloat() * 2 - 1) * std::exp (-i / 5000.0f); to.setSample (0, at + i, x); to.setSample (1, at + i, x); } };
    for (int i = 0; i < 32; ++i) stroke (b, i * step, step, i % 2 ? 0.25f : 0.5f); Clip::Ptr c = new Clip (Buffer (b), sr, "hat"); std::vector<Stem> stems (1); stems[0].clip = c; stems[0].name = "Hi-Hat"; stems[0].role = Role::hat; for (auto* t : { "closed", "open" }) { Buffer s (2, 96000); s.clear(); stroke (s, 0, 96000, 0.45f); stems[0].shots.push_back (new Clip (std::move (s), sr, t)); }
    auto whole = makeSource (c, "hat_80bpm_loop.wav"); auto with = Processor::partsOf (stems, *whole)[0].first; auto without = with->copy(); without->shots.clear(); check (with->shots.size() == 2 && with->info.hits.size() > 24, T ("Hi-Hat-Spur mit Einzelschlägen: ") + juce::String ((int) with->info.hits.size()));
    Groove g; g.seed = 31; g.density = 0.1f; const auto p = grooveOf (*with, Role::hat, g), o = grooveOf (*without, Role::hat, g); int holes = 0, used = 0; for (size_t i = 0; i < p.steps.size(); ++i) { const double gap = (i + 1 < p.steps.size() ? p.steps[i + 1].beat : p.beats + p.steps[0].beat) - p.steps[i].beat; used += p.steps[i].slice >= kShot; holes += p.steps[i].slice < kShot && gap > 0.35; } check (used > 0 && holes == 0, "Pausen klingen aus: " + juce::String (used) + T (" Einzelschläge, ") + juce::String (holes) + T (" Lücken")); bool in = true; for (auto& s : o.steps) in = in && s.slice >= 0 && s.slice < (int) without->info.hits.size(); check (in, "ohne Einzelschläge bleibt es bei der Spur");
    auto quiet = [&] (Source::Ptr s) { Rig r (80); r.p.setSource (0, s, "Hat"); r.p.params.limiter->store (0); r.p.groove[0] = g; playGroove (r.p, 0); const auto a = r.run (150000, {}); int n = 0; for (int i = 0; i + 480 < 150000; i += 480) n += a.getMagnitude (i, 480) < 0.003f; return n; }; const int a = quiet (with), z = quiet (without); check (a < z, T ("hörbar weniger Löcher: ") + juce::String (a) + " statt " + juce::String (z));
    Rig r (80); r.p.setSource (0, with, "Hat"); r.p.groove[0] = g; playGroove (r.p, 0); juce::MemoryBlock m; r.p.getStateInformation (m); Rig q (80); q.p.setStateInformation (m.getData(), (int) m.getSize()); const auto& s = *q.p.slot (0).source; check (s.shots.size() == 2 && s.shots[1]->origin == "open" && std::abs (s.shots[0]->info.peak - with->shots[0]->info.peak) < 0.001f && q.p.slot (0).pattern.steps.size() == r.p.slot (0).pattern.steps.size(), "Einzelschläge werden mitgespeichert");
}
static void testStems()
{
    const auto home = Separator::home(), conf = home.getChildFile ("separator.json"); if (conf.exists()) { std::cout << "  übersprungen\n"; return; } home.createDirectory(); const juce::File lib ("/tmp/st_stems"), loop (kLoop + "Strings.wav"); const auto dir = lib.getChildFile (loop.getFileNameWithoutExtension()); dir.createDirectory(); struct Clean { juce::File a, b; ~Clean() { a.deleteFile(); b.deleteRecursively(); } } clean { conf, lib }; conf.replaceWithText ("{\"library\":\"" + lib.getFullPathName() + "\"}");
    juce::String e; const auto c = readAudio (loop, e); auto half = c->audio; half.applyGain (0.5f); writeWav (dir.getChildFile ("a.wav"), half, c->sr); writeWav (dir.getChildFile ("b.wav"), half, c->sr); auto note = [&] (bool ok, juce::int64 bytes) { dir.getChildFile ("stems.json").replaceWithText ("{\"checked\":" + juce::String (ok ? "true" : "false") + ",\"bytes\":" + juce::String (bytes) + ",\"stems\":[{\"file\":\"a.wav\",\"name\":\"Streicher\",\"role\":\"pad\"},{\"file\":\"b.wav\",\"name\":\"Rest\",\"role\":\"other\"}]}"); };
    auto loaded = [&] (Rig& r, bool replace = false) { bool done = false; r.p.loadLater (0, loop, [&] (juce::String) { done = true; }, replace); waitFor ([&] { return done; }, 60); int n = 0; for (int i = 0; i < kSlots; ++i) n += r.p.slot (i).used(); return n; };
    note (false, loop.getSize()); { Rig r (100); check (loaded (r) == 1, "nicht geprüft: Loop als Ganzes"); } note (true, 5); { Rig r (100); check (loaded (r) == 1, "andere Datei gleichen Namens"); } note (true, loop.getSize()); Rig r (100); const int n = loaded (r); check (n == 3 && r.p.slot (0).name == "Streicher" && r.p.slot (2).name.startsWith ("Original") && r.p.params.get (2, pOn) < 0.5f && r.p.params.get (0, pOn) > 0.5f, "zwei Stems und das stumme Original: " + juce::String (n));
    r.p.params.limiter->store (0); const auto a = r.run (200000, {}); r.p.params.set (0, pOn, 0); r.p.params.set (1, pOn, 0); r.p.params.set (2, pOn, 1); r.h.ppq = 0; r.p.reset(); const auto b = r.run (200000, {}); check (against (b, a) < -40, "zusammen klingen die Stems wie das Original: " + juce::String (against (b, a), 1));
    dir.getChildFile ("stems.json").replaceWithText (dir.getChildFile ("stems.json").loadFileAsString().replace ("\"pad\"", "\"guitar\"")); r.p.copySlot (0, 7); check (loaded (r, true) == 3 && r.p.meta.name.isNotEmpty(), "Ersetzen räumt vorher auf"); check (r.p.slot (0).role == Role::guitar && r.p.params.get (0, pKeepForm) == r.p.params.get (2, pKeepForm), "Stems und Original verhalten sich beim Transponieren gleich");
}

// beat script.txt: builds a song the way the plug-in does and writes it to files. One command per line:
// bpm 86 | key Cm | load 1 file.wav | cell 2 Hochhaus Kick | layer 1 kick Hochhaus Kick | beat 2 Kick: Trap | set 1 drive 0.3 | split 1 | copy 1 2 | swap | clear 1 | vary 3 0.7 seed | render out.wav bars
static int beat (const juce::File& f)
{
    juce::ScopedJuceInitialiser_GUI gui; Rig r (120, 512); juce::StringArray l; f.readLines (l); juce::SharedResourcePointer<ef::PresetLibrary> lib;
    auto cell = [&] (const juce::String& n) -> const ef::PresetInfo* { for (auto& p : lib->all()) if (p.name == n) return &p; std::cout << "fehlt: " << n << "\n"; return nullptr; };
    auto song = [&] (const char* id, float v) { auto* p = r.p.params.state.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
    for (auto& line : l)
    {
        juce::StringArray w; w.addTokens (line.trim(), " ", "\""); w.removeEmptyStrings(); if (w.isEmpty() || w[0].startsWithChar ('#')) continue; const int s = w[1].getIntValue() - 1; const auto rest = w.joinIntoString (" ", 2).unquoted(); auto& p = r.p;
        if (w[0] == "bpm") { r.h.bpm = w[1].getDoubleValue(); r.run (64, {}); } else if (w[0] == "key") { const auto k = Key::fromText (w[1]); song ("keyroot", (float) k.root + 1); song ("keymode", k.mode == Mode::minor ? 1.0f : 0.0f); } else if (w[0] == "master") song ("master", w[1].getFloatValue());
        else if (w[0] == "load") { juce::String e; if (! p.loadFile (s, juce::File (rest), e)) std::cout << e << "\n"; } else if (w[0] == "cell") { if (auto* q = cell (rest)) p.setSource (s, p.cellSound (*q), q->name); }
        else if (w[0] == "layer") { const auto lane = w[2] == "kick" ? Lane::kick : w[2] == "snare" ? Lane::snare : w[2] == "hat" ? Lane::hat : Lane::all; if (auto* q = cell (w.joinIntoString (" ", 3))) std::cout << "Layer in Slot " << p.addLayer (s, lane, p.cellSound (*q), q->name) + 1 << "\n"; }
        else if (w[0] == "beat") { for (auto& b : beats()) if (T (b.name) == rest) p.setPattern (s, patternOf (b)); } else if (w[0] == "split") std::cout << "split " << p.splitDrums (s) << "\n"; else if (w[0] == "copy") p.copySlot (s, w[2].getIntValue() - 1); else if (w[0] == "clear") p.clearSlot (s);
        else if (w[0] == "vary") { juce::Random d (w[3].getIntValue()); vary (p, s, w[2].getFloatValue(), d); for (int k = 0; k < kSlotParams; ++k) if (p.params.get (s, k) != def (k).def) std::cout << def (k).id << "=" << p.params.get (s, k) << " "; std::cout << "\n"; }
        else if (w[0] == "groove") { p.groove[s].seed = w[2].getLargeIntValue(); p.groove[s].density = w[3].getFloatValue(); p.groove[s].lanes = w.size() > 4 ? w[4].getIntValue() : 7; std::cout << "groove " << playGroove (p, s) << ": "; for (auto& q : p.slot (s).pattern.steps) std::cout << juce::String (q.beat, 2) << (q.over ? "+" : "") << ":" << q.slice << " "; std::cout << "\n"; }
        else if (w[0] == "rhythm") { juce::Random d (w[4].getIntValue()); varyRhythm (p, s, w[2].getIntValue(), w[3].getFloatValue(), d); for (auto& q : p.slot (s).pattern.steps) std::cout << juce::String (q.beat, 2) << (q.over ? "+" : "") << ":" << q.slice << " "; std::cout << "\n"; }
        else if (w[0] == "set") { bool ok = false; for (int k = 0; k < kSlotParams; ++k) if (w[2] == def (k).id) { p.params.set (s, k, w[3].getFloatValue()); ok = true; } if (! ok) std::cout << "kein Parameter " << w[2] << "\n"; }
        else if (w[0] == "solo") { for (int k = 0; k < kSlots; ++k) p.params.set (k, pSolo, k == s ? 1.0f : 0.0f); }
        else if (w[0] == "clone") { juce::String e; bool done = false; if (! p.cloner.start (s, 2, e, [&] (juce::String x, int q) { done = true; std::cout << p.slot (s).name << ": " << (x.isEmpty() ? "geklont, " + juce::String (q) : x) << "\n"; })) std::cout << e << "\n"; else waitFor ([&] { return done; }, 2400); }
        else if (w[0] == "shot")      // shot out.png page slot [parts group]: a picture of the window
        {
            p.update(); p.renderer.wait (60000); if (auto q = p.slot (w[3].getIntValue() - 1).source) q->notes(); std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor()); auto& ed = dynamic_cast<Editor&> (*e); auto& v = ed.window(); v.ctx.lib->stopWaiting(); v.ctx.select (w[3].getIntValue() - 1); v.detail.show (w[2].getIntValue()); if (w.size() > 4) { v.browser.showParts(); v.browser.pick (w[5].getIntValue()); }
            juce::MessageManager::getInstance()->runDispatchLoopUntil (500); juce::Image img = ed.createComponentSnapshot (ed.getLocalBounds(), true, 2.0f); juce::File o (w[1]); o.deleteFile(); juce::FileOutputStream f2 (o); juce::PNGImageFormat().writeImageToStream (img, f2); std::cout << w[1] << "\n";
        }
        else if (w[0] == "render") { const int n = (int) std::lround (w[2].getDoubleValue() * 4 * 60 / r.h.bpm * 48000); const auto t = juce::Time::getMillisecondCounterHiRes(); r.h.ppq = 0; p.reset(); const auto b = r.run (n, {}); writeWav (juce::File (w[1]), b, 48000); std::cout << w[1] << " " << juce::String (db (b.getMagnitude (0, n)), 1) << " dBFS, RMS " << juce::String (db (b.getRMSLevel (0, 0, n)), 1) << ", " << juce::String ((juce::Time::getMillisecondCounterHiRes() - t) / 1000, 1) << " s\n"; }
    }
    return 0;
}

int main (int argc, char** argv)
{
    juce::StringArray a; for (int i = 1; i < argc; ++i) a.add (juce::String::fromUTF8 (argv[i]));
    if (a.size() > 0 && a[0] == "run") return tool (a);
    if (a.size() > 1 && a[0] == "notes") { for (int i = 1; i < a.size(); ++i) { const juce::File f (a[i]); auto s = makeSource (new Clip (load (f.getFullPathName())), f.getFileName()); const auto& n = s->notes(); std::cout << f.getFileName() << " " << roleId (s->info.role) << " " << s->info.bpm << ": " << n.size() << " Noten"; for (auto& q : n) std::cout << "  " << juce::String (q.start, 2) << "-" << juce::String (q.end, 2) << ":" << q.pitch; std::cout << "\n"; } return 0; }
    if (a.size() > 1 && a[0] == "beat") return beat (juce::File (a[1]));
    if (a.size() > 1 && a[0] == "names") { juce::StringArray l; juce::File (a[1]).readLines (l); std::map<juce::String, int> n, g; int noKey = 0, noBpm = 0; for (auto& x : l) if (x.isNotEmpty()) { const auto i = Library::describe (juce::File (x)); ++n[(i.song ? "* " : "") + roleName (i.role)]; if (i.genres.isEmpty()) ++g["-"]; for (auto& q : i.genres) ++g[q]; noBpm += i.bpm == 0; noKey += ! i.key.known() && ! isDrum (i.role); if (a.size() > 2 && roleName (i.role) == a[2]) std::cout << juce::File (x).getFileName() << "  | " << i.pack << "\n"; } for (auto& q : n) std::cout << q.first << " " << q.second << "\n"; for (auto& q : g) std::cout << "   " << q.first << " " << q.second << "\n"; std::cout << "ohne Tempo " << noBpm << ", melodisch ohne Tonart " << noKey << "\n"; return 0; }
    juce::ScopedJuceInitialiser_GUI gui; auto all = groups(); for (auto& g : procGroups()) all.push_back (g); all.push_back ({ "ui", testUi }); all.push_back ({ "clone", testClone }); all.push_back ({ "separator", testSeparator }); all.push_back ({ "glide", testGlide }); all.push_back ({ "rhythm", testRhythm }); all.push_back ({ "stems", testStems }); all.push_back ({ "ring", testRing });
    for (auto& g : all) if (a.isEmpty() || a.contains (g.first)) { const auto t = juce::Time::getMillisecondCounterHiRes(); const int f = failed; g.second(); std::cout << (failed == f ? "ok      " : "FEHLER  ") << g.first << "  " << juce::String ((juce::Time::getMillisecondCounterHiRes() - t) / 1000, 2) << " s\n"; }
    std::cout << passed << " bestanden, " << failed << " fehlgeschlagen\n"; return failed > 0;
}
