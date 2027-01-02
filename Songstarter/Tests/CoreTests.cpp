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

int main (int argc, char** argv)
{
    juce::StringArray a; for (int i = 1; i < argc; ++i) a.add (juce::String::fromUTF8 (argv[i]));
    if (a.size() > 0 && a[0] == "run") return tool (a);
    juce::ScopedJuceInitialiser_GUI gui; auto all = groups(); for (auto& g : procGroups()) all.push_back (g);
    for (auto& g : all) if (a.isEmpty() || a.contains (g.first)) { const auto t = juce::Time::getMillisecondCounterHiRes(); const int f = failed; g.second(); std::cout << (failed == f ? "ok      " : "FEHLER  ") << g.first << "  " << juce::String ((juce::Time::getMillisecondCounterHiRes() - t) / 1000, 2) << " s\n"; }
    std::cout << passed << " bestanden, " << failed << " fehlgeschlagen\n"; return failed > 0;
}
