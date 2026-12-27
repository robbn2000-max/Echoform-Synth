// Renders every preset of a factory library file through the whole plug-in and prints measurements.
// ECHOFORM_LIBCHECK=<factory.json | folder with .efpreset files>  [ECHOFORM_LIBSHARD=i/n]  [ECHOFORM_LIBWAV=<dir>]
// Output (TSV): index, name, category, peak dB (vel 1.0), loudness dB (loudest 50 ms, high-passed), rms dB of a 4 s hold,
//               peak dB of a 4 s hold, length s (-40 dB), centroid Hz, side/mid, pitch error ct, tail peak after release, features
#include <thread>
#include <CellLibrary.h>
#include "../Source/LibraryPage.h"
#include "../Source/WorldArt.h"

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
    auto a = play (p, note, 0.8f, hold, std::max (hold + 0.5, std::min (8.0, hold + 3.0)), sr);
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
    EchoformProcessor p; p.setNonRealtime (true); p.setPlayConfigDetails (0, 2, sr, 512);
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

// Every sound has to be findable in every order of the browser, and no entry of the browser may be empty.
static void testPresetLibrary()
{
    std::cout << "[Presets] every sound filed in all orders, loading, undo, own presets, favourites\n";
    juce::ScopedJuceInitialiser_GUI init;
    using PL = PresetLibrary;
    PL lib;
    std::map<juce::String, int> world, classic, genre, category; std::set<juce::String> ids; int factory = 0, homeless = 0;
    juce::StringArray unknownParams;
    for (auto& p : lib.all())
    {
        bool ok = PL::groupOf (p.category).isNotEmpty() || p.category == PL::unsorted();
        for (auto [list, known] : { std::pair (&p.worlds, &PL::worlds()), std::pair (&p.classics, &PL::classics()), std::pair (&p.genres, &PL::genres()) })
        {
            if (list->isEmpty()) ok = false;
            for (auto& x : *list) if (! known->contains (x) && (p.isFactory() || x != PL::unsorted())) ok = false;
        }
        if (p.isFactory())
        {
            ++factory; if (p.category == PL::unsorted()) ok = false;
            for (auto& [id, v] : p.values) if (findDef (id) == nullptr || v < findDef (id)->min - 1e-3f || v > findDef (id)->max + 1e-3f) unknownParams.addIfNotAlreadyThere (id);
            ++category[p.category]; for (auto& x : p.worlds) ++world[x]; for (auto& x : p.classics) ++classic[x]; for (auto& x : p.genres) ++genre[x];
        }
        if (! ok) { ++homeless; std::cout << "    not filed everywhere: " << p.id << "\n"; }
        ids.insert (p.id);
    }
    CHECK (factory >= 1500, "factory sounds: " + juce::String (factory));
    CHECK (homeless == 0, "sounds missing in one of the orders: " + juce::String (homeless));
    CHECK (ids.size() == lib.all().size(), "preset ids are unique");
    CHECK (unknownParams.isEmpty(), "all stored values name a parameter and lie in its range " + unknownParams.joinIntoString (" "));
    int thin = 0;
    for (auto [names, count] : { std::pair (&PL::worlds(), &world), std::pair (&PL::classics(), &classic), std::pair (&PL::genres(), &genre), std::pair (&PL::categories(), &category) })
        for (auto& n : *names) if ((*count)[n] < 20) { ++thin; std::cout << "    only " << (*count)[n] << " sounds in " << n << "\n"; }
    CHECK (thin == 0, "every world, classic category, genre and sound type holds at least 20 sounds");

    EchoformProcessor p; p.setPlayConfigDetails (0, 2, 44100, 512); p.prepareToPlay (44100, 512);
    p.setParamValue ("bassOn", 1); p.setParamValue ("cutoff", 1234.0f);
    const auto& a = lib.all()[10];
    CHECK (p.loadLibraryPreset (a) && p.currentPresetId() == a.id && p.getParamValue ("bassOn") < 0.5f && p.getParamValue ("synthOn") > 0.5f, "factory sound loads and plays the synth only");
    bool same = true; for (auto& [id, v] : a.values) if (std::abs (p.getParamValue (id) - v) > 0.02f * std::max (1.0f, std::abs (v))) { same = false; std::cout << "    " << id << " " << p.getParamValue (id) << " != " << v << "\n"; }
    CHECK (same, "all values of the sound arrive");
    CHECK (p.undo() && std::abs (p.getParamValue ("cutoff") - 1234.0f) < 5 && p.getParamValue ("bassOn") > 0.5f, "undo brings the former sound back");

    auto dir = juce::File::createTempFile ("celllib"); dir.createDirectory(); const auto f = dir.getChildFile ("Mein Klang.efpreset");
    p.loadLibraryPreset (a);
    PresetInfo m (a); m.name = "Mein Klang"; m.genres = { "Trap", "Drill" };
    PresetInfo r;
    CHECK (p.saveUserPreset (f, &m) && PL::readHeader (f, r) && r.name == m.name && r.category == a.category && r.genres == m.genres && r.worlds == a.worlds && r.classics == a.classics && r.note == a.note, "own sound keeps name and orders");
    p.loadLibraryPreset (lib.all()[900]);
    CHECK (p.loadUserPreset (f), "own sound loads"); same = true; for (auto& [id, v] : a.values) if (std::abs (p.getParamValue (id) - v) > 0.02f * std::max (1.0f, std::abs (v))) same = false;
    CHECK (same, "own sound equals the saved one");
    CHECK (p.saveUserPreset (f), "saving without metadata"); PresetInfo bare; PL::readHeader (f, bare); PL::fileInEveryOrder (bare);
    CHECK (bare.category == PL::unsorted() && bare.worlds.size() == 1 && bare.classics.size() == 1 && bare.genres.size() == 1, "a sound without metadata still appears in every order");
    dir.deleteRecursively();

    const bool was = lib.isFavourite (a.id); lib.setFavourite (a.id, ! was);
    { PL other; CHECK (other.isFavourite (a.id) == ! was, "favourites are stored"); }
    lib.setFavourite (a.id, was);
}

// The host may cut the audio into blocks of any size, and every MIDI event cuts it again: the sound must not change.
static void testBlockBoundaries()
{
    std::cout << "[Voice] the sound does not depend on block boundaries\n";
    const auto all = PresetLibrary::parseFactory (juce::String::fromUTF8 (CellLibrary::factory_json, CellLibrary::factory_jsonSize));
    juce::ScopedJuceInitialiser_GUI init; EchoformProcessor p; p.setPlayConfigDetails (0, 2, 44100, 512); p.prepareToPlay (44100, 512);
    float worst = 0; juce::String who;
    for (size_t i = 0; i < all.size(); i += 9)
    {
        p.loadLibraryPreset (all[i]);
        const auto sp = makeSynthParams ([&p] (const char* id) { return p.getParamValue (id); }); const int n = 12000;
        auto render = [&] (std::initializer_list<int> sizes)
        {
            SynthVoice v; v.prepare (44100); v.start (all[i].note, 0.8f, -1, true, 77u); ModState m; std::vector<float> l ((size_t) n), r ((size_t) n); int pos = 0; auto it = sizes.begin(); bool off = false;
            while (pos < n) { int len = std::min (*it, n - pos); if (pos < 5000) len = std::min (len, 5000 - pos); v.render (l.data() + pos, r.data() + pos, len, sp, m); pos += len; if (pos >= 5000 && ! off) { v.release(); off = true; } if (++it == sizes.end()) it = sizes.begin(); }
            return l;
        };
        const auto a = render ({ 512 }), b = render ({ 37, 5, 128, 1, 61 });
        float d = 0; for (int q = 0; q < n; ++q) d = std::max (d, std::abs (a[(size_t) q] - b[(size_t) q]));
        if (d > worst) { worst = d; who = all[i].name; }
    }
    CHECK (worst < 1e-5f, "largest difference between block sizes: " + juce::String (worst, 7) + " " + who);
}

// Changing the sound while the old one rings: the output has to fade, not jump.
static void testSoundChange()
{
    std::cout << "[Presets] changing sounds while playing\n";
    juce::ScopedJuceInitialiser_GUI init; EchoformProcessor p; p.setPlayConfigDetails (0, 2, 44100, 256); p.prepareToPlay (44100, 256);
    const auto all = PresetLibrary::parseFactory (juce::String::fromUTF8 (CellLibrary::factory_json, CellLibrary::factory_jsonSize));
    std::vector<const PresetInfo*> pads; for (auto& a : all) if (a.category == "Pad" || a.category == "808" || a.category == "Orgel") pads.push_back (&a);
    p.loadLibraryPreset (*pads[0]);
    std::atomic<bool> stop { false }; std::vector<float> out; out.reserve (44100 * 60); std::atomic<int> notes { 0 };
    std::thread audio ([&]
    {
        juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer m; int seen = -1;
        while (! stop) { b.clear(); m.clear(); if (const int k = notes.load(); k != seen) { seen = k; m.addEvent (juce::MidiMessage::allNotesOff (1), 0); m.addEvent (juce::MidiMessage::noteOn (1, 48, 0.8f), 1); } p.processBlock (b, m); out.insert (out.end(), b.getReadPointer (0), b.getReadPointer (0) + 256); std::this_thread::sleep_for (std::chrono::microseconds (700)); }
    });
    juce::Thread::sleep (100);
    for (int i = 1; i <= 24; ++i) { p.loadLibraryPreset (*pads[(size_t) (i * 7) % pads.size()]); ++notes; juce::Thread::sleep (60); }
    stop = true; audio.join();
    bool finite = true; float peak = 0; for (auto v : out) { if (! std::isfinite (v)) finite = false; peak = std::max (peak, std::abs (v)); }
    // the swap must reach real silence between two sounds
    int silences = 0; size_t run = 0; bool in = false; for (auto v : out) { if (v == 0.0f) { if (++run > 40 && ! in) { ++silences; in = true; } } else { run = 0; in = false; } }
    CHECK (finite && peak < 1.0f && peak > 0.01f, "finite and never above full scale (peak " + juce::String (peak, 2) + ")");
    CHECK (silences >= 20, "clean gaps between the sounds: " + juce::String (silences) + " of 24");
}

// Pictures of the library page in several states: ECHOFORM_LIBSNAP=<dir>
static LibraryPage* findPage (juce::Component& c)
{
    if (auto* p = dynamic_cast<LibraryPage*> (&c)) return p;
    for (auto* ch : c.getChildren()) if (auto* r = findPage (*ch)) return r;
    return nullptr;
}

static void snapshotsOfPage (const juce::File& dir)
{
    juce::ScopedJuceInitialiser_GUI init; dir.createDirectory();
    EchoformProcessor p; p.setPlayConfigDetails (0, 2, 44100, 512); p.prepareToPlay (44100, 512);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); ed->setSize (1200, 900);
    if (auto* b = findButton (*ed, "Library")) b->onClick();
    auto* page = findPage (*ed); auto* crt = dynamic_cast<EchoformEditor*> (ed.get())->getCrtScreen();
    auto shot = [&] (const juce::String& name)
    {
        crt->showAnimationFrame (0, 1.0f);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::FileOutputStream os (dir.getChildFile (name + ".png")); os.setPosition (0); os.truncate(); juce::PNGImageFormat().writeImageToStream (img, os);
    };
    juce::SharedResourcePointer<PresetLibrary> lib;
    page->showAnimationFrame (2); shot ("1-alle");
    LibraryPage::Filter f; f.world = "Stimmlabor"; page->setFilter (f); page->step (1); page->step (1); page->showAnimationFrame (2); shot ("2-welt");
    f = {}; f.world = "Neonleinwand"; f.genre = "Cinematic"; page->setFilter (f); page->showOrder (LibraryPage::byClassic); page->step (1); page->showAnimationFrame (0.20f); shot ("3-uebergang");
    page->showAnimationFrame (2); shot ("4-klassisch");
    f = {}; f.genre = "Trap"; f.category = "808"; f.world = "Studio A"; page->setFilter (f); page->showOrder (LibraryPage::byGenre); page->step (1); page->showAnimationFrame (2); shot ("5-genre");
    page->openSavePanel(); shot ("6-speichern");
    // all miniatures, still and at full energy
    juce::Image sheet (juce::Image::RGB, 5 * 232, 4 * 130, true); { juce::Graphics g (sheet); for (int i = 0; i < 19; ++i) WorldArt::paint (g, juce::Rectangle<float> (224, 122).withPosition ((i % 5) * 232.0f, (i / 5) * 130.0f), i - 1, 3.1f + i * 1.37f, 0.3f); }
    { juce::FileOutputStream os (dir.getChildFile ("welten.png")); os.setPosition (0); os.truncate(); juce::PNGImageFormat().writeImageToStream (sheet, os); }
    // cost of one animation frame on this machine
    const auto t0 = juce::Time::getMillisecondCounterHiRes(); juce::Image one (juce::Image::RGB, 336, 183, true);
    for (int i = 0; i < 19; ++i) { double w0 = juce::Time::getMillisecondCounterHiRes(); juce::Graphics g (one); g.addTransform (juce::AffineTransform::scale (1.5f)); for (int k = 0; k < 10; ++k) WorldArt::paint (g, { 0, 0, 224, 122 }, i - 1, 1.0f + k * 0.03f, 0.3f); std::cout << i << ": " << (juce::Time::getMillisecondCounterHiRes() - w0) / 10 << " ms\n"; }
    juce::ignoreUnused (t0);
}
} // namespace libcheck
