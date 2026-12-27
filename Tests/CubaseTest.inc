// How CELL behaves as a guest in a DAW: automation, transport, export, idle load, state, extra outputs.
// Every check stands for something that was audible or visible in Cubase.
#if JUCE_LINUX
 #include <malloc.h>
extern "C" void* __libc_malloc (size_t); extern "C" void* __libc_realloc (void*, size_t); extern "C" void* __libc_calloc (size_t, size_t);
namespace cubase { thread_local bool countAllocs = false; std::atomic<int> allocs { 0 }; }
extern "C" void* malloc (size_t n) { if (cubase::countAllocs) ++cubase::allocs; return __libc_malloc (n); }
extern "C" void* realloc (void* p, size_t n) { if (cubase::countAllocs) ++cubase::allocs; return __libc_realloc (p, n); }
extern "C" void* calloc (size_t a, size_t b) { if (cubase::countAllocs) ++cubase::allocs; return __libc_calloc (a, b); }
#endif

namespace cubase
{
struct Head : juce::AudioPlayHead
{
    double bpm = 140, sr = 48000; juce::int64 pos = 0; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i; i.setBpm (bpm); i.setIsPlaying (playing); i.setTimeInSamples (pos);
        i.setPpqPosition ((double) pos / sr * bpm / 60.0); i.setTimeInSeconds ((double) pos / sr);
        return i;
    }
};
struct Ev { juce::int64 at; juce::MidiMessage m; };
struct Auto { juce::String id; std::function<float (double)> norm; };        // value 0..1 over seconds

// plays the song like a host: fixed blocks, automation written before each block with its value at the block end
static juce::AudioBuffer<float> play (EchoformProcessor& p, int bs, double seconds, std::vector<Ev> ev, std::vector<Auto> autos = {}, juce::int64 songStart = 0, double sr = 48000)
{
    Head h; h.sr = sr; h.pos = songStart; p.setPlayHead (&h);
    const int total = (int) (seconds * sr);
    juce::AudioBuffer<float> out (2, total); out.clear();
    juce::AudioBuffer<float> b (juce::jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), bs);
    for (int at = 0; at < total; at += bs)
    {
        const int n = std::min (bs, total - at);
        juce::AudioBuffer<float> part (b.getArrayOfWritePointers(), b.getNumChannels(), n); part.clear();
        juce::MidiBuffer m; for (auto& e : ev) if (e.at >= at && e.at < at + n) m.addEvent (e.m, (int) (e.at - at));
        for (auto& a : autos) p.apvts.getParameter (a.id)->setValueNotifyingHost (a.norm ((at + n) / sr));
        h.pos = songStart + at;
        p.processBlock (part, m);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, at, part, c, 0, n);
    }
    p.setPlayHead (nullptr);
    return out;
}
static std::unique_ptr<EchoformProcessor> make (std::map<juce::String, float> v, int bs = 512, double sr = 48000)
{
    auto p = std::make_unique<EchoformProcessor>();
    for (auto& [k, x] : v) p->setParamValue (k, x);
    p->setPlayConfigDetails (0, 2, sr, bs); p->prepareToPlay (sr, bs);
    return p;
}
static double rmsDb (const juce::AudioBuffer<float>& b, int from, int n) { return juce::Decibels::gainToDecibels (b.getRMSLevel (0, from, n), -200.0f); }
static double diffDb (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    double d = 0, s = 0; const int n = std::min (a.getNumSamples(), b.getNumSamples());
    for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) { const double x = a.getSample (c, i), y = b.getSample (c, i); d += (x - y) * (x - y); s += x * x; }
    return 10 * std::log10 ((d + 1e-20) / (s + 1e-20));
}
static const std::map<juce::String, float> plain { { "reverbMix", 0 }, { "drift", 0 }, { "ampS", 1 }, { "oscMix", 0 }, { "fltEnv", 0 } };
static std::map<juce::String, float> with (std::map<juce::String, float> m, const std::map<juce::String, float>& base = plain) { for (auto& [k, v] : base) m.insert ({ k, v }); return m; }

static void run()
{
    std::cout << "[Cubase] Automation, Transport, Export, Leerlauf, Zustand\n";
    juce::ScopedJuceInitialiser_GUI init;
    const Ev on { 0, juce::MidiMessage::noteOn (1, 48, 0.8f) };

    {   // turning the reverb knob up from zero must not change the level of the dry sound
        auto p = make (with ({}));
        auto x = play (*p, 256, 2.0, { on }, { { "reverbMix", [] (double t) { return t < 1.0 ? 0.0f : 0.01f; } } });
        const double jump = rmsDb (x, 60000, 30000) - rmsDb (x, 14000, 30000);
        CHECK (std::abs (jump) < 0.5, "Hall-Regler von 0 auf 1 %: Pegelsprung " + juce::String (jump, 2) + " dB");
    }
    {   // delay on, off for four beats, on again: nothing old may come back
        auto p = make (with ({ { "ampS", 0 }, { "ampD", 0.05f }, { "delaySync", 0 }, { "delayTime", 1000 }, { "delayFb", 0 } }));
        auto x = play (*p, 256, 4.0, { on }, { { "delayMix", [] (double t) { return t < 0.3 || t > 2.5 ? 0.8f : 0.0f; } } });
        const double ghost = rmsDb (x, 2 * 48000 + 24000, 70000);
        CHECK (ghost < -90, "Delay wieder an: kein altes Echo (" + juce::String (ghost, 1) + " dB)");
    }
    {   // the same automation has to sound the same at every buffer size
        const std::vector<Auto> sweep { { "cutoff", [] (double t) { return (float) juce::jlimit (0.0, 1.0, 0.25 + 0.6 * t); } } };
        auto fine = play (*make (with ({ { "reso", 0.5f } }), 32), 32, 1.0, { on }, sweep);
        for (int bs : { 512, 2048 })
        {
            const double d = diffDb (fine, play (*make (with ({ { "reso", 0.5f } }), bs), bs, 1.0, { on }, sweep));
            CHECK (d < -25, "Cutoff-Fahrt mit Puffer " + juce::String (bs) + " wie mit 32: Abweichung " + juce::String (d, 1) + " dB");
        }
    }
    const std::map<juce::String, float> wob { { "synthOn", 0 }, { "bassOn", 1 }, { "bassMode", 2 }, { "bassS", 1 }, { "bLfoAmt", 1 }, { "bLfoDiv", 4 }, { "kickOn", 0 }, { "reverbMix", 0 }, { "bassCutoff", 4000 } };
    {   // wobble: playback from bar 1 twice, once after an odd pause, has to give the same bass line
        auto p = make (wob);
        const Ev b { 0, juce::MidiMessage::noteOn (1, 36, 0.9f) };
        auto env = [] (const juce::AudioBuffer<float>& x) { std::vector<double> e; for (int i = 0; i + 1024 <= x.getNumSamples(); i += 1024) e.push_back (rmsDb (x, i, 1024)); return e; };
        auto dist = [&] (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& c) { auto x = env (a), y = env (c); double m = 0; for (size_t i = 4; i < x.size(); ++i) m = std::max (m, std::abs (x[i] - y[i])); return m; };
        auto a = play (*p, 512, 1.5, { b, { 70000, juce::MidiMessage::noteOff (1, 36) } });
        play (*p, 512, 0.777, {});
        auto c = play (*p, 512, 1.5, { b, { 70000, juce::MidiMessage::noteOff (1, 36) } });
        CHECK (dist (a, c) < 3.0, "Wobble startet bei jeder Wiedergabe gleich (groesste Abweichung " + juce::String (dist (a, c), 1) + " dB)");
        auto q = make (wob); q->setNonRealtime (true);
        auto d = play (*q, 2048, 1.5, { b, { 70000, juce::MidiMessage::noteOff (1, 36) } });
        CHECK (dist (a, d) < 3.0, "Export klingt wie die Wiedergabe (" + juce::String (dist (a, d), 1) + " dB)");
    }
    {   // random phases and noise: exporting twice gives the same file
        auto v = with ({ { "uniVoices", 7 }, { "oscANoise", 0.2f }, { "drift", 0.5f } });
        auto p = make (v); const std::vector<Ev> e { on, { 30000, juce::MidiMessage::noteOff (1, 48) } };
        auto a = play (*p, 512, 1.5, e); play (*p, 512, 3.0, {}, {}, 480000); auto b = play (*p, 512, 1.5, e);
        CHECK (diffDb (a, b) < -60, "zweimal exportiert, zweimal dieselbe Datei (" + juce::String (diffDb (a, b), 1) + " dB)");
    }
    {   // values typed into Cubase's info line or a quick control
        EchoformProcessor p; juce::StringArray bad;
        auto type = [&] (const char* id, const char* text, float want)
        {
            auto* q = p.apvts.getParameter (id); const float got = q->convertFrom0to1 (q->getValueForText (juce::String::fromUTF8 (text)));
            if (std::abs (got - want) > 0.011f * std::max (1.0f, std::abs (want))) bad.add (juce::String (id) + " '" + juce::String::fromUTF8 (text) + "' -> " + juce::String (got, 3));
        };
        type ("cutoff", "2.5 kHz", 2500); type ("cutoff", "2,5 kHz", 2500); type ("cutoff", "440", 440); type ("reso", "50 %", 0.5f); type ("reso", "50", 0.5f);
        type ("fltEnv", "-25 %", -0.25f); type ("ampR", "300 ms", 0.3f); type ("ampR", "1.2 s", 1.2f); type ("master", "-3,5 dB", -3.5f); type ("smpRoot", "C3", 60); type ("smpRoot", "F#2", 54);
        type ("bassKeyLow", "C1", 36); type ("bsmpRoot", "C1", 36); type ("synthOn", "Aus", 0); type ("synthOn", "An", 1);
        CHECK (bad.isEmpty(), "Werte eintippen" + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ")));
        juce::StringArray loops, units;
        for (auto& d : paramDefs())
        {
            auto* q = p.apvts.getParameter (d.id);
            if (q->getLabel().isNotEmpty() && q->getText (0.5f, 64).endsWithIgnoreCase (q->getLabel())) units.add (d.id);
            for (float x : { 0.0f, 0.3f, 0.8f, 1.0f })
            {
                const float r = q->getValueForText (q->getText (x, 64)); const auto t = q->getText (x, 64);
                if (q->getText (r, 64) != t && std::abs (r - q->convertTo0to1 (q->convertFrom0to1 (x))) > 0.02f) { loops.add (juce::String (d.id) + " " + t + " -> " + q->getText (r, 64)); break; }
            }
        }
        CHECK (loops.isEmpty(), "Anzeige und Eingabe passen bei allen Parametern zusammen" + (loops.isEmpty() ? juce::String() : ": " + juce::String (loops.size()) + " Fehler, z. B. " + loops[0]));
        CHECK (units.isEmpty(), "keine doppelten Einheiten (" + juce::String (units.size()) + " betroffen)");
        CHECK (p.apvts.getParameter ("bassKeyLow")->getText (p.apvts.getParameter ("bassKeyLow")->convertTo0to1 (36), 32) == "C1", "Bass-Tastatur zeigt Notennamen");
    }
   #if JUCE_LINUX
    {   // memory may not be requested on the audio thread
        auto p = make ({ { "bassOn", 1 }, { "delayMix", 0.3f }, { "chorusMix", 0.3f }, { "fxWidth", 0.3f } }, 2048);
        juce::AudioBuffer<float> b (2, 2048); juce::MidiBuffer m; m.addEvent (on.m, 0); m.addEvent (juce::MidiMessage::noteOn (1, 60, 0.7f), 333);
        juce::MidiBuffer m2; m2.ensureSize (4096); m2 = m;
        allocs = 0; countAllocs = true;
        for (int i = 0; i < 20; ++i) p->processBlock (b, m2);
        countAllocs = false;
        CHECK (allocs == 0, "kein Speicher im Audio-Thread angefordert (" + juce::String (allocs.load()) + " Aufrufe)");
    }
   #endif
    {   // load of a silent instance: a beat easily has ten of them
        auto us = [] (EchoformProcessor& p, int bs, int blocks, bool note)
        {
            juce::AudioBuffer<float> b (2, bs); juce::MidiBuffer m; if (note) for (int k : { 48, 55, 60, 63 }) m.addEvent (juce::MidiMessage::noteOn (1, k, 0.8f), 0);
            const auto t0 = juce::Time::getHighResolutionTicks();
            for (int i = 0; i < blocks; ++i) { b.clear(); p.processBlock (b, m); m.clear(); }
            return 1.0e6 * juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) / blocks;
        };
        for (int bs : { 64, 512 })
        {
            auto p = make ({ { "bassOn", 1 }, { "delayMix", 0.3f }, { "reverbMix", 0.3f }, { "chorusMix", 0.3f }, { "fxWidth", 0.3f } }, bs);
            us (*p, bs, 48000 * 12 / bs, false);
            const double idle = us (*p, bs, 4000, false);
            std::cout << "  info: Leerlauf mit Puffer " << bs << ": " << juce::String (idle, 2) << " us je Block = " << juce::String (100.0 * idle / (1.0e6 * bs / 48000), 3) << " % Last\n";
            auto q = make ({}, bs); us (*q, bs, 100, true); const double busy = us (*q, bs, 4000, false);
            std::cout << "  info: Akkord (4 Stimmen) mit Puffer " << bs << ": " << juce::String (100.0 * busy / (1.0e6 * bs / 48000), 2) << " % Last\n";
            if (bs == 64) CHECK (100.0 * idle / (1.0e6 * bs / 48000) < 0.15, "stille Instanz kostet fast nichts");
        }
    }
    {   // Cubase saves the state on every (auto-)save: a long sample must not freeze the project window
        EchoformProcessor p; juce::AudioBuffer<float> s (2, 48000 * 50); juce::Random r (3);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < s.getNumSamples(); ++i) s.setSample (c, i, 0.3f * std::sin (i * 0.02f) + 0.05f * r.nextFloat());
        p.loadSamplerBuffer (s, 48000, "lang", {});
        juce::MemoryBlock a, b; p.getStateInformation (a);
        const auto t0 = juce::Time::getMillisecondCounterHiRes(); p.getStateInformation (b); const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        CHECK (ms < 1500 && a == b, "erneutes Speichern mit 50-s-Sample: " + juce::String (ms, 0) + " ms");
    }
    {   // single outputs: each module on a channel of its own, as loud as it was in the main mix
        const std::map<juce::String, float> all { { "synthOn", 1 }, { "bassOn", 1 }, { "kickOn", 1 }, { "reverbMix", 0 }, { "ampS", 1 }, { "bassS", 1 } };
        const Ev n1 { 0, juce::MidiMessage::noteOn (1, 40, 0.8f) };
        auto mixed = play (*make (all), 512, 1.0, { n1 });
        auto p = make (all);
        auto layout = p->getBusesLayout();
        for (int i = 1; i < layout.outputBuses.size(); ++i) layout.outputBuses.getReference (i) = juce::AudioChannelSet::stereo();
        CHECK (p->setBusesLayout (layout) && p->getTotalNumOutputChannels() == 10, "vier Einzelausgaenge lassen sich einschalten");
        p->prepareToPlay (48000, 512);
        juce::AudioBuffer<float> b (10, 512), sum (2, 48000); sum.clear(); juce::MidiBuffer m; m.addEvent (n1.m, 0); float level[5] {};
        for (int at = 0; at + 512 <= 48000; at += 512)
        {
            b.clear(); p->processBlock (b, m); m.clear();
            for (int o = 0; o < 5; ++o) { level[o] = std::max (level[o], b.getMagnitude (o * 2, 0, 512)); for (int c = 0; c < 2; ++c) sum.addFrom (c, at, b, o * 2 + c, 0, 512); }
        }
        CHECK (level[0] < 1e-6f && level[1] > 0.01f && level[2] < 1e-6f && level[3] > 0.01f && level[4] > 0.01f, "Synth, Bass und Kick getrennt, Hauptausgang leer");
        const double d = rmsDb (sum, 4096, 40000) - rmsDb (mixed, 4096, 40000);
        CHECK (std::abs (d) < 1.0, "Summe der Einzelausgaenge so laut wie der Mix (" + juce::String (d, 2) + " dB)");
    }
    {   // the host's sidechain button is enough, but a source switched off on purpose stays off
        EchoformProcessor p; p.setPlayConfigDetails (0, 2, 48000, 512); p.getBus (true, 1)->enable (true); p.prepareToPlay (48000, 512);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (600);
        CHECK (p.getParamValue ("scSource") == 1.0f, "Sidechain-Taste in Cubase stellt die Quelle ein");
        p.setParamValue ("scSource", 0); juce::MemoryBlock mb; p.getStateInformation (mb);
        EchoformProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize()); q.getBus (true, 1)->enable (true);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (600);
        CHECK (q.getParamValue ("scSource") == 0.0f, "bewusst ausgeschaltet bleibt aus, auch nach dem Laden");
    }
    {   // the same across the library: a song exported twice, with the host resetting in between or simply waiting, is one and the same file
        juce::SharedResourcePointer<PresetLibrary> lib; int tried = 0, bad[3] = {}; juce::String names;
        std::vector<PresetInfo> some; for (size_t i = 0; i < lib->all().size(); i += 41) if (lib->all()[i].isFactory()) some.push_back (lib->all()[i]);
        for (auto& pr : lib->all()) if (pr.name == "Schallmauer Trancepad") some.push_back (pr);
        for (auto& pr : some)
        {
            EchoformProcessor p; p.setPlayConfigDetails (0, 2, 48000, 512); p.loadLibraryPreset (pr); p.prepareToPlay (48000, 512); p.setNonRealtime (true);
            const std::vector<Ev> e { { 0, juce::MidiMessage::noteOn (1, 53, 0.8f) }, { 0, juce::MidiMessage::noteOn (1, 56, 0.8f) }, { 0, juce::MidiMessage::noteOn (1, 60, 0.8f) },
                { 60000, juce::MidiMessage::noteOff (1, 53) }, { 60000, juce::MidiMessage::noteOff (1, 56) }, { 60000, juce::MidiMessage::noteOff (1, 60) } };
            auto a = play (p, 512, 2.0, e);
            p.reset(); auto b = play (p, 512, 2.0, e);                                    // host switches processing off and on
            p.releaseResources(); p.prepareToPlay (48000, 512); auto c = play (p, 512, 2.0, e);  // host deactivates the plug-in
            play (p, 512, 25.0, {}, {}, 960000); auto d = play (p, 512, 2.0, e);          // only silence in between
            const double x[3] { diffDb (a, b), diffDb (a, c), diffDb (a, d) }; ++tried;
            for (int k = 0; k < 3; ++k) if (x[k] > -60) { ++bad[k]; }
            if (std::max ({ x[0], x[1], x[2] }) > -60) names << "\n        " << pr.name << " (" << pr.category << "): " << juce::String (x[0], 0) << " / " << juce::String (x[1], 0) << " / " << juce::String (x[2], 0) << " dB";
        }
        {
            EchoformProcessor p; p.setPlayConfigDetails (0, 2, 48000, 512); p.setParamValue ("reverbMix", 0.6f); p.setParamValue ("reverbSize", 1.0f); p.prepareToPlay (48000, 512);
            play (p, 512, 1.0, { { 0, juce::MidiMessage::noteOn (1, 60, 1.0f) }, { 24000, juce::MidiMessage::noteOff (1, 60) } });
            double t = 0; while (t < 60 && ! p.fxIdle()) { play (p, 512, 1.0, {}, {}, 480000); ++t; }
            CHECK (t < 40, "groesster Hall ausgeklungen, Effekte schlafen nach " + juce::String (t, 0) + " s");
        }
        CHECK (bad[0] + bad[1] + bad[2] == 0, juce::String (tried) + " Sounds zweimal exportiert: verschieden nach Reset " + juce::String (bad[0]) + ", nach Neustart " + juce::String (bad[1]) + ", nach Pause " + juce::String (bad[2]) + names);
    }
    {   // audio sidechain: the release dial means what it says, as with MIDI triggers, and a bass-heavy source does not make the level flutter
        const int sr = 48000, beat = sr / 2; std::vector<float> kick ((size_t) beat * 4), g (kick.size());
        for (size_t i = 0; i < kick.size(); ++i) { const double t = (double) (i % (size_t) beat) / sr; kick[i] = (float) (0.5 * std::sin (6.2831853 * 50 * t) * std::exp (-t / 0.03)); }
        SidechainParams sp; sp.source = 1; sp.amount = 0.85f; sp.threshold = -34; sp.attackMs = 2; sp.releaseMs = 230;
        Ducker d; d.prepare (sr); const float* c[2] = { kick.data(), kick.data() }; d.fromAudio (c, 2, (int) kick.size(), sp, g.data());
        const float low = *std::min_element (g.begin() + 3 * beat, g.begin() + 3 * beat + sr / 20), back = g[(size_t) (3 * beat + (int) (0.40 * sr))], end = g.back();
        CHECK (low < 0.2f, "Audio-Sidechain duckt auf " + juce::String (low, 2));
        CHECK (back > 0.9f && end > 0.95f, "Release 230 ms: nach der Kick wieder da (0.40 s: " + juce::String (back, 2) + ", vor dem naechsten Schlag: " + juce::String (end, 2) + ")");
        for (size_t i = 0; i < kick.size(); ++i) kick[i] = 0.0398f * (float) std::sin (6.2831853 * 40 * (double) i / sr);        // -28 dB: middle of the knee
        d.reset(); d.fromAudio (c, 2, (int) kick.size(), sp, g.data());
        const auto mm = std::minmax_element (g.begin() + 2 * beat, g.end());
        CHECK (juce::Decibels::gainToDecibels (*mm.second / *mm.first) < 0.5f, "tiefer Dauerton (40 Hz) als Quelle: Pegel zittert " + juce::String (juce::Decibels::gainToDecibels (*mm.second / *mm.first), 2) + " dB");
    }
    {   // a sound chosen in the host while the window is open: the window hears about it
        EchoformProcessor a, b; a.applyFactorySound (3); juce::MemoryBlock mb; a.getStateInformation (mb);
        int told = 0; b.onPresetLoaded = [&told] { ++told; }; b.setStateInformation (mb.getData(), (int) mb.getSize());
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100); b.onPresetLoaded = nullptr;
        CHECK (told >= 1, "Preset aus dem Cubase-Browser: das offene Fenster zeigt den neuen Namen");
    }
    {   // host presets: written like Cubase writes them, and they load as the same sound
        juce::SharedResourcePointer<PresetLibrary> lib;
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("cellpresets", {});
        std::vector<PresetInfo> some; for (size_t i = 0; i < lib->all().size(); i += 97) if (lib->all()[i].isFactory()) some.push_back (lib->all()[i]);
        const auto old = HostPresets::classics(); CHECK (old.size() == factoryPresets().size() - 1, "die alten Programme liegen als Presets bei"); for (auto& c : old) { for (auto& q : lib->all()) if (q.name == c.name) std::cout << "  doppelt: " << c.name << "\n"; }
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        const int n = HostPresets::write (EchoformProcessor::defaultState(), some, dir);
        const double ms = (juce::Time::getMillisecondCounterHiRes() - t0) / std::max (1, n);
        CHECK (n == (int) some.size(), juce::String (n) + " Presets geschrieben, " + juce::String (ms, 1) + " ms je Preset");
        int same = 0; juce::String odd;
        for (auto& pr : some)
        {
            juce::MemoryBlock f; dir.getChildFile (PresetLibrary::groupOf (pr.category)).getChildFile (juce::File::createLegalFileName (pr.category)).getChildFile (juce::File::createLegalFileName (pr.name) + ".vstpreset").loadFileAsData (f);
            juce::MemoryInputStream in (f, false); in.setPosition (40); const auto list = in.readInt64(); in.setPosition (list + 8); in.skipNextBytes (4); const auto off = in.readInt64(), len = in.readInt64();
            EchoformProcessor a, c; a.loadLibraryPreset (pr); c.setStateInformation ((const char*) f.getData() + off, (int) len);
            bool ok = c.currentPresetName() == pr.name; for (auto& d : paramDefs()) if (std::abs (a.getParamValue (d.id) - c.getParamValue (d.id)) > 1e-3f * std::max (1.0f, std::abs (a.getParamValue (d.id)))) { ok = false; odd = pr.name + ": " + d.id; }
            same += ok ? 1 : 0;
        }
        CHECK (same == n, "als Cubase-Preset geladen: derselbe Klang (" + juce::String (same) + "/" + juce::String (n) + ") " + odd);
        if (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_KEEP", {}).isEmpty()) dir.deleteRecursively(); else std::cout << "  " << dir.getFullPathName() << "\n";
    }
}
} // namespace cubase
