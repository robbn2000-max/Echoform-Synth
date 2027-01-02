// Headless tests of the Songstarter core.  CoreTests [group ...]
//   CoreTests run <command> ...   tools for listening and comparing, see below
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
    if (a.size() > 1 && a[0] == "beat") return beat (juce::File (a[1]));
    if (a.size() > 1 && a[0] == "names") { juce::StringArray l; juce::File (a[1]).readLines (l); std::map<juce::String, int> n, g; int noKey = 0, noBpm = 0; for (auto& x : l) if (x.isNotEmpty()) { const auto i = Library::describe (juce::File (x)); ++n[(i.song ? "* " : "") + roleName (i.role)]; if (i.genres.isEmpty()) ++g["-"]; for (auto& q : i.genres) ++g[q]; noBpm += i.bpm == 0; noKey += ! i.key.known() && ! isDrum (i.role); if (a.size() > 2 && roleName (i.role) == a[2]) std::cout << juce::File (x).getFileName() << "  | " << i.pack << "\n"; } for (auto& q : n) std::cout << q.first << " " << q.second << "\n"; for (auto& q : g) std::cout << "   " << q.first << " " << q.second << "\n"; std::cout << "ohne Tempo " << noBpm << ", melodisch ohne Tonart " << noKey << "\n"; return 0; }
    juce::ScopedJuceInitialiser_GUI gui; auto all = groups(); for (auto& g : procGroups()) all.push_back (g); all.push_back ({ "ui", testUi }); all.push_back ({ "clone", testClone }); all.push_back ({ "separator", testSeparator });
    for (auto& g : all) if (a.isEmpty() || a.contains (g.first)) { const auto t = juce::Time::getMillisecondCounterHiRes(); const int f = failed; g.second(); std::cout << (failed == f ? "ok      " : "FEHLER  ") << g.first << "  " << juce::String ((juce::Time::getMillisecondCounterHiRes() - t) / 1000, 2) << " s\n"; }
    std::cout << passed << " bestanden, " << failed << " fehlgeschlagen\n"; return failed > 0;
}
